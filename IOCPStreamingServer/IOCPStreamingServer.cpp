#include "IOCPStreamingServer.h"

#include "../Common/StreamingProtocol.h"

#include "ClientSession.h"
#include "PacketResult.h"
#include "ServiceCallbacks.h"

#include <algorithm> // for std::find_if
#include <cstddef>   // for std::size_t
#include <cstdint>   // for std::uint32_t, std::uint64_t
#include <exception> // for std::terminate
#include <mutex>     // for std::lock_guard, std::mutex
#include <new>       // for std::bad_alloc
#include <span>      // for std::span
#include <stdexcept> // for std::runtime_error
#include <utility>   // for std::move
#include <vector>    // for std::vector, std::erase_if

namespace IOCPStreaming
{
	IOCPStreamingServer::IOCPStreamingServer()
	{
		IOCPNetwork::ConnectionEvents events;

		events.connected =
			[this](IOCPNetwork::ClientSession& session)
			{
				OnConnected(session);
			};

		events.disconnected =
			[this](IOCPNetwork::ClientSession& session, IOCPNetwork::DisconnectInfo info)
			{
				OnDisconnected(session, info);
			};

		if (!m_server.SetConnectionEvents(std::move(events)))
		{
			throw std::runtime_error(
				"Failed to register streaming server connection events.");
		}

		const auto registration = m_server.RegisterPacketHandler(
			Protocol::StreamReadyId,
			[this](IOCPNetwork::ClientSession& session, IOCPNetwork::Packet packet)
			{
				OnStreamReady(session, std::move(packet));
			});

		if (registration != IOCPNetwork::HandlerRegistrationResult::Registered)
		{
			throw std::runtime_error(
				"Failed to register StreamReady handler.");
		}
	}

	IOCPStreamingServer::~IOCPStreamingServer()
	{
		const auto result = Stop();

		if (result == IOCPNetwork::StopResult::InvalidCallContext)
		{
			std::terminate();
		}
	}

	VideoFileStatus IOCPStreamingServer::OpenVideo(
		const std::filesystem::path& path,
		std::uint64_t epoch,
		const FrameLimits& limits)
	{
		if (m_started)
		{
			return VideoFileStatus::Busy;
		}

		const auto result = m_video.Open(path, epoch, limits);

		if (result == VideoFileStatus::Success)
		{
			m_frameLimits = limits;
		}

		return result;
	}

	IOCPNetwork::StartResult IOCPStreamingServer::Start(const IOCPNetwork::ServerOptions& options)
	{
		if (m_started)
		{
			return { IOCPNetwork::StartError::AlreadyRunning };
		}

		if (m_video.GetDescriptor().epoch == 0)
		{
			return { IOCPNetwork::StartError::InvalidOptions };
		}

		std::size_t payloadSize = 0;

		if (!Protocol::TryGetStreamInfoPayloadSize(
			m_video.GetDescriptor(),
			m_frameLimits,
			payloadSize))
		{
			return { IOCPNetwork::StartError::InvalidOptions };
		}

		// 서버 시작 전에 디스크립터 정보를 저장해둔다.
		m_streamDescriptor = m_video.GetDescriptor();

		const auto result = m_server.Start(options);

		if (!result)
		{
			return result;
		}

		m_started = true;

		return result;
	}

	IOCPNetwork::StopResult IOCPStreamingServer::Stop()
	{
		const auto result = m_server.Stop();

		if (result == IOCPNetwork::StopResult::InvalidCallContext)
		{
			return result;
		}

		{
			std::lock_guard<std::mutex> lock{ m_clientsMutex };

			m_clients.clear();
		}

		m_started = false;

		return result;
	}

	FrameBroadcastResult IOCPStreamingServer::BroadcastNextFrame()
	{
		FrameBroadcastResult result;

		if (!m_started)
		{
			return result;
		}

		auto targets = SelectFrameTargets(true);

		if (targets.empty())
		{
			result.status = FrameBroadcastStatus::NoReadyClients;

			return result;
		}

		auto readResult = m_video.ReadNext();
		result.fileStatus = readResult.status;

		if (readResult.status == VideoFileStatus::EndOfFile)
		{
			result.status = FrameBroadcastStatus::EndOfFile;

			return result;
		}

		if (readResult.status != VideoFileStatus::Success)
		{
			result.status = FrameBroadcastStatus::ReadFailed;

			return result;
		}

		const EncodedFrame& frame = readResult.frame;

		std::vector<IOCPNetwork::Packet> packets;

		for (const auto id : targets)
		{
			{
				std::lock_guard<std::mutex> lock(m_clientsMutex);

				const auto found = std::find_if(
					m_clients.begin(),
					m_clients.end(),
					[id](const Client& client)
					{
						return client.id == id;
					});

				if (found == m_clients.end())
				{
					continue;
				}

				if (found->state != ClientState::Streaming &&
					!(found->state == ClientState::AwaitingIdr &&
						frame.isIdr))
				{
					continue;
				}
			}

			if (packets.empty())
			{
				if (!BuildFramePackets(frame, packets))
				{
					result.status = FrameBroadcastStatus::PacketBuildFailed;

					return result;
				}
			}

			if (!SendFrame(id, std::span<const IOCPNetwork::Packet>(packets)))
			{
				++result.failedClients;

				{
					std::lock_guard<std::mutex> lock(m_clientsMutex);

					// 다음 송신 대상에서 제외
					std::erase_if(
						m_clients,
						[id](const Client& client)
						{
							return client.id == id;
						});
				}

				static_cast<void>(m_server.Disconnect(id));

				continue;
			}

			++result.queuedClients;

			{
				std::lock_guard<std::mutex> lock(m_clientsMutex);

				const auto found = std::find_if(
					m_clients.begin(),
					m_clients.end(),
					[id](const Client& client)
					{
						return client.id == id;
					});

				// IDR 대기 상태라면 Streaming 으로 변경한다.
				if (found != m_clients.end() &&
					found->state == ClientState::AwaitingIdr &&
					frame.isIdr)
				{
					found->state = ClientState::Streaming;
				}
			}
		}

		result.status = FrameBroadcastStatus::FrameProcessed;

		return result;
	}

	void IOCPStreamingServer::OnConnected(IOCPNetwork::ClientSession& session)
	{
		const auto id = session.GetConnectionId();

		{
			std::lock_guard<std::mutex> lock{ m_clientsMutex };

			const auto found = std::find_if(
				m_clients.begin(),
				m_clients.end(),
				[id](const Client& client)
				{
					return client.id == id;
				});

			if (found != m_clients.end())
			{
				return;
			}

			m_clients.push_back(Client{ id, ClientState::AwaitingReady });
		}

		if (!SendStreamInfo(id))
		{
			static_cast<void>(m_server.Disconnect(id));
		}
	}

	void IOCPStreamingServer::OnDisconnected(IOCPNetwork::ClientSession& session, IOCPNetwork::DisconnectInfo)
	{
		const auto id = session.GetConnectionId();

		std::lock_guard<std::mutex> lock{ m_clientsMutex };

		std::erase_if(
			m_clients,
			[id](const Client& client)
			{
				return client.id == id;
			});
	}

	void IOCPStreamingServer::OnStreamReady(IOCPNetwork::ClientSession& session, IOCPNetwork::Packet packet)
	{
		const auto id = session.GetConnectionId();

		std::uint64_t epoch = 0;

		if (!Protocol::ReadStreamReady(packet.View().payload, epoch) ||
			epoch != m_streamDescriptor.epoch)
		{
			static_cast<void>(m_server.Disconnect(id));

			return;
		}

		{
			std::lock_guard<std::mutex> lock{ m_clientsMutex };

			const auto found = std::find_if(
				m_clients.begin(),
				m_clients.end(),
				[id](const Client& client)
				{
					return client.id == id;
				});

			if (found != m_clients.end() && found->state == ClientState::AwaitingReady)
			{
				found->state = ClientState::AwaitingIdr;

				return;
			}
		}

		static_cast<void>(m_server.Disconnect(id));
	}

	bool IOCPStreamingServer::SendStreamInfo(IOCPNetwork::ConnectionId id)
	{
		std::size_t payloadSize = 0;

		if (!Protocol::TryGetStreamInfoPayloadSize(
			m_streamDescriptor,
			m_frameLimits,
			payloadSize))
		{
			return false;
		}

		auto writerResult = m_server.CreatePacketWriter(Protocol::StreamInfoId, payloadSize);

		if (!writerResult)
		{
			return false;
		}

		if (!Protocol::WriteStreamInfo(
			writerResult.writer.GetWritablePayload(),
			m_streamDescriptor,
			m_frameLimits))
		{
			return false;
		}

		auto packetResult = writerResult.writer.Finish(payloadSize);

		if (!packetResult)
		{
			return false;
		}

		return m_server.Send(id, std::move(packetResult.packet)) == IOCPNetwork::SendResult::Queued;
	}

	std::vector<IOCPNetwork::ConnectionId> IOCPStreamingServer::SelectFrameTargets(bool isIdr)
	{
		std::vector<IOCPNetwork::ConnectionId> targets;

		{
			std::lock_guard<std::mutex> lock(m_clientsMutex);

			targets.reserve(m_clients.size());

			for (const Client& client : m_clients)
			{
				// 송신 중인 연결과 현재 IDR 프레임부터 참여할 연결을 선택한다.
				if (client.state == ClientState::Streaming ||
					(client.state == ClientState::AwaitingIdr && isIdr))
				{
					targets.push_back(client.id);
				}
			}
		}

		return targets;
	}

	bool IOCPStreamingServer::BuildFramePackets(const EncodedFrame& frame, std::vector<IOCPNetwork::Packet>& packets)
	{
		// 모든 청크를 생성한 뒤 출력 목록으로 소유권을 넘긴다.

		if (!IsValidEncodedFrame(frame, m_streamDescriptor, m_frameLimits))
		{
			return false;
		}

		Protocol::FrameChunkLayout layout;

		if (!Protocol::TryGetFrameChunkLayout(
			frame.data.size(),
			0,
			m_frameLimits,
			layout))
		{
			return false;
		}

		const auto chunkCount = layout.chunkCount;

		try
		{
			std::vector<IOCPNetwork::Packet> created;
			created.reserve(chunkCount);

			for (std::uint32_t chunkIndex = 0; chunkIndex < chunkCount; ++chunkIndex)
			{
				if (!Protocol::TryGetFrameChunkLayout(
					frame.data.size(),
					chunkIndex,
					m_frameLimits,
					layout))
				{
					return false;
				}

				const std::size_t payloadSize = Protocol::FrameChunkHeaderBytes + layout.dataBytes;

				auto writerResult = m_server.CreatePacketWriter(Protocol::FrameChunkId, payloadSize);

				if (!writerResult)
				{
					return false;
				}

				if (!Protocol::WriteFrameChunk(
					writerResult.writer.GetWritablePayload(),
					frame,
					chunkIndex,
					m_frameLimits))
				{
					return false;
				}

				auto packetResult = writerResult.writer.Finish(payloadSize);

				if (!packetResult)
				{
					return false;
				}

				created.push_back(std::move(packetResult.packet));
			}

			packets = std::move(created);

			return true;
		}
		catch (const std::bad_alloc&)
		{
			return false;
		}
	}

	bool IOCPStreamingServer::SendFrame(IOCPNetwork::ConnectionId id, std::span<const IOCPNetwork::Packet> packets)
	{
		if (packets.empty())
		{
			return false;
		}

		for (const IOCPNetwork::Packet& packet : packets)
		{
			if (!packet)
			{
				return false;
			}

			// 본문 복사 없이 동일 Packet 에 대한 참조 확보
			IOCPNetwork::Packet sendingPacket = packet;

			const auto result = m_server.Send(id, std::move(sendingPacket));

			if (result != IOCPNetwork::SendResult::Queued)
			{
				return false;
			}
		}

		return true;
	}
}

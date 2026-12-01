#include "IOCPStreamingClient.h"

#include "../Common/StreamingProtocol.h"

#include "ClientSession.h"
#include "PacketResult.h"
#include "ServiceCallbacks.h"

#include <cstdint>   // for std::uint64_t
#include <exception> // for std::terminate
#include <mutex>     // for std::lock_guard, std::mutex
#include <stdexcept> // for std::runtime_error
#include <utility>   // for std::move

namespace IOCPStreaming
{
	IOCPStreamingClient::IOCPStreamingClient()
	{
		IOCPNetwork::ConnectionEvents events;

		events.connected =
			[this](IOCPNetwork::ClientSession& session)
			{
				OnConnected(session);
			};

		events.disconnected =
			[this](
				IOCPNetwork::ClientSession& session,
				IOCPNetwork::DisconnectInfo info)
			{
				OnDisconnected(session, info);
			};

		events.connectFailed =
			[this](IOCPNetwork::DisconnectInfo info)
			{
				OnConnectFailed(info);
			};

		if (!m_client.SetConnectionEvents(std::move(events)))
		{
			throw std::runtime_error(
				"Failed to register streaming client connection events.");
		}

		const auto registration = m_client.RegisterPacketHandler(
			Protocol::StreamInfoId,
			[this](IOCPNetwork::ClientSession& session, IOCPNetwork::Packet packet)
			{
				OnStreamInfo(session, std::move(packet));
			});

		if (registration != IOCPNetwork::HandlerRegistrationResult::Registered)
		{
			throw std::runtime_error(
				"Failed to register StreamInfo handler.");
		}

		const auto chunkRegistration = m_client.RegisterPacketHandler(
			Protocol::FrameChunkId,
			[this](IOCPNetwork::ClientSession& session, IOCPNetwork::Packet packet)
			{
				OnFrameChunk(session, std::move(packet));
			});

		if (chunkRegistration != IOCPNetwork::HandlerRegistrationResult::Registered)
		{
			throw std::runtime_error(
				"Failed to register FrameChunk handler.");
		}
	}

	IOCPStreamingClient::~IOCPStreamingClient()
	{
		const auto result = Stop();

		if (result == IOCPNetwork::StopResult::InvalidCallContext)
		{
			std::terminate();
		}
	}

	IOCPNetwork::StartResult IOCPStreamingClient::Start(const IOCPNetwork::ClientOptions& options, const FrameLimits& limits)
	{
		if (m_started)
		{
			return { IOCPNetwork::StartError::AlreadyRunning };
		}

		if (limits.maxWidth == 0 ||
			limits.maxHeight == 0 ||
			limits.maxCodecConfigBytes == 0 ||
			limits.maxEncodedFrameBytes == 0)
		{
			return { IOCPNetwork::StartError::InvalidOptions };
		}

		m_frameLimits = limits;
		m_assembler.Reset();

		{
			std::lock_guard<std::mutex> lock{ m_snapshotMutex };

			m_snapshot = StreamingClientSnapshot{};
			m_snapshot.state = StreamingClientState::Connecting;
		}

		const auto result = m_client.Start(options);

		if (!result)
		{
			std::lock_guard<std::mutex> lock(m_snapshotMutex);

			m_snapshot = StreamingClientSnapshot{};

			return result;
		}

		m_started = true;

		return result;
	}

	IOCPNetwork::StopResult IOCPStreamingClient::Stop()
	{
		const auto result = m_client.Stop();

		if (result == IOCPNetwork::StopResult::InvalidCallContext)
		{
			return result;
		}

		m_assembler.Reset();

		{
			std::lock_guard<std::mutex> lock(m_snapshotMutex);

			m_snapshot.state = StreamingClientState::Stopped;
		}

		m_started = false;

		return result;
	}

	StreamingClientSnapshot IOCPStreamingClient::GetSnapshot() const
	{
		std::lock_guard<std::mutex> lock(m_snapshotMutex);

		return m_snapshot;
	}

	void IOCPStreamingClient::OnConnected(IOCPNetwork::ClientSession&)
	{
		std::lock_guard<std::mutex> lock(m_snapshotMutex);

		m_snapshot.state = StreamingClientState::AwaitingStreamInfo;
	}

	void IOCPStreamingClient::OnDisconnected(IOCPNetwork::ClientSession&, IOCPNetwork::DisconnectInfo info)
	{
		std::lock_guard<std::mutex> lock(m_snapshotMutex);

		m_snapshot.disconnectInfo = info;
		m_snapshot.state = StreamingClientState::Disconnected;
	}

	void IOCPStreamingClient::OnConnectFailed(IOCPNetwork::DisconnectInfo info)
	{
		std::lock_guard<std::mutex> lock(m_snapshotMutex);

		m_snapshot.disconnectInfo = info;
		m_snapshot.state = StreamingClientState::ConnectFailed;
	}

	void IOCPStreamingClient::OnStreamInfo(IOCPNetwork::ClientSession& session, IOCPNetwork::Packet packet)
	{
		const auto id = session.GetConnectionId();

		const auto snapshot = GetSnapshot();

		if (snapshot.state != StreamingClientState::AwaitingStreamInfo)
		{
			static_cast<void>(m_client.Disconnect(id));

			return;
		}

		StreamDescriptor descriptor;

		if (!Protocol::ReadStreamInfo(packet.View().payload, m_frameLimits, descriptor))
		{
			static_cast<void>(m_client.Disconnect(id));

			return;
		}

		if (!m_assembler.Configure(descriptor, m_frameLimits))
		{
			static_cast<void>(m_client.Disconnect(id));

			return;
		}

		if (!SendStreamReady(session, descriptor.epoch))
		{
			static_cast<void>(m_client.Disconnect(id));

			return;
		}

		{
			std::lock_guard<std::mutex> lock(m_snapshotMutex);

			m_snapshot.state = StreamingClientState::Receiving;
		}
	}

	void IOCPStreamingClient::OnFrameChunk(IOCPNetwork::ClientSession& session, IOCPNetwork::Packet packet)
	{
		const auto id = session.GetConnectionId();

		if (GetSnapshot().state != StreamingClientState::Receiving)
		{
			static_cast<void>(m_client.Disconnect(id));

			return;
		}

		Protocol::FrameChunkView chunk;

		if (!Protocol::ReadFrameChunk(packet.View().payload, m_frameLimits, chunk))
		{
			static_cast<void>(m_client.Disconnect(id));

			return;
		}

		auto result = m_assembler.Push(chunk);

		switch (result.status)
		{
		case FrameAssemblyStatus::NeedMore:
			return;

		case FrameAssemblyStatus::Complete:
			ProcessFrame(std::move(result.frame));
			return;

		default:
			static_cast<void>(m_client.Disconnect(id));

			return;
		}
	}

	bool IOCPStreamingClient::SendStreamReady(IOCPNetwork::ClientSession& session, std::uint64_t epoch)
	{
		auto writerResult = m_client.CreatePacketWriter(Protocol::StreamReadyId, Protocol::StreamReadyPayloadBytes);

		if (!writerResult)
		{
			return false;
		}

		if (!Protocol::WriteStreamReady(writerResult.writer.GetWritablePayload(), epoch))
		{
			return false;
		}

		auto packetResult = writerResult.writer.Finish(Protocol::StreamReadyPayloadBytes);

		if (!packetResult)
		{
			return false;
		}

		return session.Send(std::move(packetResult.packet)) == IOCPNetwork::SendResult::Queued;
	}

	void IOCPStreamingClient::ProcessFrame(EncodedFrame frame)
	{
		std::lock_guard<std::mutex> lock(m_snapshotMutex);

		++m_snapshot.completedFrames;

		m_snapshot.receivedFrameBytes += static_cast<std::uint64_t>(frame.data.size());
	}
}
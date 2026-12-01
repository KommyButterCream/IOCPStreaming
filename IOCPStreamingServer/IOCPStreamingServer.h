#pragma once

#include "../Support/VideoFileReader.h"

#include "ConnectionId.h"
#include "IOCPServer.h"
#include "NetworkOptions.h"
#include "NetworkTypes.h"
#include "Packet.h"

#include <cstddef>    // for std::size_t
#include <cstdint>    // for std::uint64_t
#include <filesystem> // for std::filesystem::path
#include <mutex>      // for std::mutex
#include <span>      // for std::span
#include <vector>     // for std::vector

namespace IOCPStreaming
{
    enum class FrameBroadcastStatus
    {
        NotRunning,     // 서버가 시작되지 않음
        NoReadyClients, // 준비된 연결이 없어 파일을 읽지 않음
        FrameProcessed, // 프레임 하나를 읽고 대상별 처리 완료
        EndOfFile,      // 파일의 모든 프레임 처리 완료
        ReadFailed,      // 파일 읽기 실패. 구체적인 원인은 fileStatus
        PacketBuildFailed   // 프레임의 청크 패킷 목록 생성 실패
    };

    struct FrameBroadcastResult
    {
        FrameBroadcastStatus status = FrameBroadcastStatus::NotRunning;

        VideoFileStatus fileStatus = VideoFileStatus::Success;

        std::size_t queuedClients = 0;
        std::size_t failedClients = 0;
    };

    class IOCPStreamingServer
    {
    public:
        IOCPStreamingServer();
        ~IOCPStreamingServer();

        IOCPStreamingServer(const IOCPStreamingServer&) = delete;
        IOCPStreamingServer& operator=(const IOCPStreamingServer&) = delete;

        IOCPStreamingServer(IOCPStreamingServer&&) = delete;
        IOCPStreamingServer& operator=(IOCPStreamingServer&&) = delete;

    public:
        [[nodiscard]] VideoFileStatus OpenVideo(
            const std::filesystem::path& path,
            std::uint64_t epoch,
            const FrameLimits& limits);

        [[nodiscard]] IOCPNetwork::StartResult Start(const IOCPNetwork::ServerOptions& options);

        [[nodiscard]] IOCPNetwork::StopResult Stop();

        [[nodiscard]] FrameBroadcastResult BroadcastNextFrame();

    private:
        enum class ClientState
        {
            AwaitingReady,
            AwaitingIdr,
            Streaming
        };

        struct Client
        {
            IOCPNetwork::ConnectionId id;
            ClientState state = ClientState::AwaitingReady;
        };

    private:
        void OnConnected(IOCPNetwork::ClientSession& session);
        void OnDisconnected(IOCPNetwork::ClientSession& session, IOCPNetwork::DisconnectInfo info);

        void OnStreamReady(IOCPNetwork::ClientSession& session, IOCPNetwork::Packet packet);
        [[nodiscard]] bool SendStreamInfo(IOCPNetwork::ConnectionId id);
        [[nodiscard]] std::vector<IOCPNetwork::ConnectionId> SelectFrameTargets(bool isIdr);
        [[nodiscard]] bool BuildFramePackets(const EncodedFrame& frame, std::vector<IOCPNetwork::Packet>& packets);
        [[nodiscard]] bool SendFrame(IOCPNetwork::ConnectionId id, std::span<const IOCPNetwork::Packet> packets);

    private:
        VideoFileReader m_video;

        // 서버 시작 전에 정보를 복사해두고 실행 중에는 변경하지 않도록 한다.
        StreamDescriptor m_streamDescriptor;
        FrameLimits m_frameLimits;

        std::mutex m_clientsMutex;
        std::vector<Client> m_clients;

        bool m_started = false;

        IOCPNetwork::IOCPServer m_server;
    };
}



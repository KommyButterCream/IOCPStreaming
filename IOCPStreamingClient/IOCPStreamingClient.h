#pragma once

#include "../Common/FrameAssembler.h"
#include "../Common/FrameTypes.h"

#include "IOCPClient.h"
#include "NetworkOptions.h"
#include "NetworkTypes.h"
#include "Packet.h"

#include <cstdint> // for std::uint64_t
#include <mutex>   // for std::mutex

namespace IOCPStreaming
{
    enum class StreamingClientState
    {
        Stopped,            // 엔진이 정지된 상태
        Connecting,         // TCP 연결·엔진 핸드셰이크 진행 중
        AwaitingStreamInfo, // 엔진 연결 통지 완료, 영상 정보 대기
        Receiving,          // 영상 정보 설정·Ready 송신 접수 완료
        Disconnected,       // 연결된 이후 종료 통지를 받음
        ConnectFailed       // 엔진의 연결 준비가 완료되기 전에 실패
    };

    struct StreamingClientSnapshot
    {
        StreamingClientState state = StreamingClientState::Stopped;

        std::uint64_t completedFrames = 0;
        std::uint64_t receivedFrameBytes = 0;

        IOCPNetwork::DisconnectInfo disconnectInfo{};
    };

    class IOCPStreamingClient
    {
    public:
        IOCPStreamingClient();
        ~IOCPStreamingClient();

        IOCPStreamingClient(const IOCPStreamingClient&) = delete;
        IOCPStreamingClient& operator=(const IOCPStreamingClient&) = delete;

        IOCPStreamingClient(IOCPStreamingClient&&) = delete;
        IOCPStreamingClient& operator=(IOCPStreamingClient&&) = delete;

    public:
        [[nodiscard]] IOCPNetwork::StartResult Start(const IOCPNetwork::ClientOptions& options, const FrameLimits& limits);

        [[nodiscard]] IOCPNetwork::StopResult Stop();

        [[nodiscard]] StreamingClientSnapshot GetSnapshot() const;

    private:
        void OnConnected(IOCPNetwork::ClientSession& session);
        void OnDisconnected(IOCPNetwork::ClientSession& session, IOCPNetwork::DisconnectInfo info);
        void OnConnectFailed(IOCPNetwork::DisconnectInfo info);

        void OnStreamInfo(IOCPNetwork::ClientSession& session, IOCPNetwork::Packet packet);
        void OnFrameChunk(IOCPNetwork::ClientSession& session, IOCPNetwork::Packet packet);
        
        [[nodiscard]] bool SendStreamReady(IOCPNetwork::ClientSession& session, std::uint64_t epoch);

        void ProcessFrame(EncodedFrame frame);

    private:
        FrameLimits m_frameLimits;
        FrameAssembler m_assembler;

        mutable std::mutex m_snapshotMutex;
        StreamingClientSnapshot m_snapshot;

        bool m_started = false;

        IOCPNetwork::IOCPClient m_client;
    };
}
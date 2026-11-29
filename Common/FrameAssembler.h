#pragma once

#include "FrameTypes.h"
#include "StreamingProtocol.h"

#include <cstdint>  // for std::uint32_t, std::uint64_t
#include <optional> // for std::optional

namespace IOCPStreaming
{
    enum class FrameAssemblyStatus
    {
        NeedMore,       // 청크는 정상 접수했고 다음 청크가 필요함
        Complete,       // 프레임 완성
        StreamMismatch, // 설정된 스트림과 청크의 epoch가 다름
        InvalidChunk,   // 잘못된 청크 순서·정보
        NotConfigured,  // 영상 정보를 설정하기 전에 호출됨
        NoMemory        // 프레임 저장소 확보 실패
    };

    struct FrameAssemblyResult
    {
        FrameAssemblyStatus status = FrameAssemblyStatus::NotConfigured;

        EncodedFrame frame;
    };

    class FrameAssembler
    {
    public:
        FrameAssembler() = default;

        FrameAssembler(const FrameAssembler&) = delete;
        FrameAssembler& operator=(const FrameAssembler&) = delete;

        FrameAssembler(FrameAssembler&&) = delete;
        FrameAssembler& operator=(FrameAssembler&&) = delete;

    public:
        // 설정 실패 시 기존 스트림과 조립 상태 유지
        [[nodiscard]] bool Configure(const StreamDescriptor& descriptor, const FrameLimits& limits) noexcept;

        // 청크 데이터를 내부 저장소에 복사하고 완성 프레임 반환
        [[nodiscard]] FrameAssemblyResult Push(const Protocol::FrameChunkView& chunk) noexcept;

        // 미완성 프레임 해제, 스트림 설정 제거
        void Reset() noexcept;

    private:
        // 새 프레임의 첫 청크를 검사하고 저장소에 복사
        [[nodiscard]] FrameAssemblyStatus BeginFrame(const Protocol::FrameChunkView& chunk) noexcept;

        // 조립 중인 프레임의 다음 청크만 받아 해당 위치에 복사
        [[nodiscard]] FrameAssemblyStatus AppendChunk(const Protocol::FrameChunkView& chunk) noexcept;
    private:
        FrameLimits m_limits;

        std::uint64_t m_epoch = 0;

        EncodedFrame m_pendingFrame;
        std::uint32_t m_nextChunkIndex = 0;

        std::optional<std::uint64_t> m_lastCompletedFrameId;
    };
}
#include "FrameAssembler.h"

#include <cstring> // for std::memcpy
#include <new>     // for std::bad_alloc
#include <utility> // for std::move

namespace IOCPStreaming
{
    bool FrameAssembler::Configure(const StreamDescriptor& descriptor, const FrameLimits& limits) noexcept
    {
        if (!IsValidStreamDescriptor(descriptor, limits))
        {
            return false;
        }

        if (limits.maxEncodedFrameBytes == 0)
        {
            return false;
        }

        Reset();

        m_limits = limits;
        m_epoch = descriptor.epoch;

        return true;
    }

    FrameAssemblyResult FrameAssembler::Push(const Protocol::FrameChunkView& chunk) noexcept
    {
        FrameAssemblyResult result;

        if (m_pendingFrame.data.empty())
        {
            // PendingFrame 이 없으면 새 프레임 받기 시작
            result.status = BeginFrame(chunk);
        }
        else
        {
            // PendingFrame 이 있으면 청크 복사
            result.status = AppendChunk(chunk);
        }

        if (result.status != FrameAssemblyStatus::Complete)
        {
            return result;
        }

        // 여기까지 오면 Complete 상태이므로 PendingFrame 을 넘겨준다.
        m_lastCompletedFrameId = m_pendingFrame.frameId;

        result.frame = std::move(m_pendingFrame);

        m_pendingFrame = EncodedFrame{};
        m_nextChunkIndex = 0;

        return result;
    }

    void FrameAssembler::Reset() noexcept
    {
        m_pendingFrame = EncodedFrame{};

        m_nextChunkIndex = 0;
        m_lastCompletedFrameId.reset();

        m_epoch = 0;
        m_limits = FrameLimits{};
    }

    FrameAssemblyStatus FrameAssembler::BeginFrame(const Protocol::FrameChunkView& chunk) noexcept
    {
        if (m_epoch == 0)
        {
            return FrameAssemblyStatus::NotConfigured;
        }

        if (chunk.epoch != m_epoch)
        {
            return FrameAssemblyStatus::StreamMismatch;
        }

        if (!m_pendingFrame.data.empty() || chunk.chunkIndex != 0)
        {
            return FrameAssemblyStatus::InvalidChunk;
        }

        Protocol::FrameChunkLayout layout;

        if (!Protocol::TryGetFrameChunkLayout(chunk.frameBytes, chunk.chunkIndex, m_limits, layout))
        {
            return FrameAssemblyStatus::InvalidChunk;
        }

        if (chunk.chunkCount != layout.chunkCount || chunk.data.size() != layout.dataBytes)
        {
            return FrameAssemblyStatus::InvalidChunk;
        }

        // 첫 프레임은 m_lastCompletedFrameId 가 nullopt 상태이다.
        if (!m_lastCompletedFrameId.has_value())
        {
            // 첫 프레임인데 IDR 이 아니라면 오류
            if (!chunk.isIdr)
            {
                return FrameAssemblyStatus::InvalidChunk;
            }
        }
        else
        {
            // 두번째 프레임 이상
            const std::uint64_t lastFrameId = *m_lastCompletedFrameId;

            // Old Frame 을 받았다면 InvalidChunk 처리
            if (chunk.frameId <= lastFrameId)
            {
                return FrameAssemblyStatus::InvalidChunk;
            }

            // IDR 프레임도 아닌데 current = last + 1 이 아니라면 InvalidChunk 처리
            if (!chunk.isIdr && chunk.frameId != lastFrameId + 1)
            {
                return FrameAssemblyStatus::InvalidChunk;
            }
        }

        EncodedFrame frame;

        frame.epoch = chunk.epoch;
        frame.frameId = chunk.frameId;
        frame.pts = chunk.pts;
        frame.isIdr = chunk.isIdr;

        try
        {
            // 전체 프레임을 받을 메모리를 확보한다.
            frame.data.resize(chunk.frameBytes);
        }
        catch (const std::bad_alloc&)
        {
            return FrameAssemblyStatus::NoMemory;
        }

        // 엔코딩 데이터를 확보한 메모리로 복사한다.
        std::memcpy(frame.data.data(), chunk.data.data(), layout.dataBytes);

        m_pendingFrame = std::move(frame);
        m_nextChunkIndex = 1;

        return layout.chunkCount == 1 ? FrameAssemblyStatus::Complete : FrameAssemblyStatus::NeedMore;
    }

    FrameAssemblyStatus FrameAssembler::AppendChunk(const Protocol::FrameChunkView& chunk) noexcept
    {
        if (m_epoch == 0)
        {
            return FrameAssemblyStatus::NotConfigured;
        }

        if (chunk.epoch != m_epoch)
        {
            return FrameAssemblyStatus::StreamMismatch;
        }

        if (m_pendingFrame.data.empty() || m_nextChunkIndex == 0)
        {
            return FrameAssemblyStatus::InvalidChunk;
        }

        if (chunk.chunkIndex != m_nextChunkIndex)
        {
            return FrameAssemblyStatus::InvalidChunk;
        }

        if (chunk.frameId != m_pendingFrame.frameId ||
            chunk.pts != m_pendingFrame.pts ||
            chunk.frameBytes != m_pendingFrame.data.size() ||
            chunk.isIdr != m_pendingFrame.isIdr)
        {
            return FrameAssemblyStatus::InvalidChunk;
        }

        Protocol::FrameChunkLayout layout;

        if (!Protocol::TryGetFrameChunkLayout(chunk.frameBytes, chunk.chunkIndex, m_limits, layout))
        {
            return FrameAssemblyStatus::InvalidChunk;
        }

        if (chunk.chunkCount != layout.chunkCount || chunk.data.size() != layout.dataBytes)
        {
            return FrameAssemblyStatus::InvalidChunk;
        }

        // 엔코딩 데이터 복사 후 진행 위치 갱신
        std::memcpy(m_pendingFrame.data.data() + layout.dataOffset, chunk.data.data(), layout.dataBytes);

        ++m_nextChunkIndex;

        return m_nextChunkIndex == layout.chunkCount ? FrameAssemblyStatus::Complete : FrameAssemblyStatus::NeedMore;
    }
}
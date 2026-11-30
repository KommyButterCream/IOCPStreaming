#pragma once

#include "../Common/FrameTypes.h"
#include "VideoFileFormat.h"

#include <cstdint>    // for std::uint64_t
#include <filesystem> // for std::filesystem::path
#include <fstream>    // for std::ifstream

namespace IOCPStreaming
{
    enum class VideoFileStatus
    {
        Success,            // 열기 또는 프레임 읽기 성공
        EndOfFile,          // 파일에 기록된 프레임을 모두 정상적으로 읽음
        NotOpen,            // 파일을 열지 않은 상태
        Busy,               // 실행 중이어서 파일을 변경할 수 없음
        InvalidArgument,    // epoch가 0이거나 크기 제한 설정이 잘못됨
        OpenFailed,         // 경로·권한 등의 이유로 파일을 열지 못함
        InvalidFormat,      // 파일 식별자·버전·필드 값 등이 규격에 맞지 않음
        Truncated,          // 헤더나 프레임을 읽던 중 파일이 끊김
        ReadFailed,         // EOF 외의 파일 읽기 오류
        NoMemory            // 프레임 등의 저장소 확보 실패
    };

    struct VideoFrameReadResult
    {
        VideoFileStatus status = VideoFileStatus::NotOpen;

        EncodedFrame frame;
        VideoFileFormat::FrameHash expectedHash{};
    };

    class VideoFileReader
    {
    public:
        VideoFileReader() = default;
        ~VideoFileReader() = default;

        VideoFileReader(const VideoFileReader&) = delete;
        VideoFileReader& operator=(const VideoFileReader&) = delete;

        VideoFileReader(VideoFileReader&&) = delete;
        VideoFileReader& operator=(VideoFileReader&&) = delete;

    public:
        [[nodiscard]] VideoFileStatus Open(
            const std::filesystem::path& path, 
            std::uint64_t epoch, 
            const FrameLimits& limits) noexcept;

        [[nodiscard]] VideoFrameReadResult ReadNext() noexcept;

        void Close() noexcept;

        [[nodiscard]] const StreamDescriptor& GetDescriptor() const noexcept;

        [[nodiscard]] std::uint64_t GetFrameCount() const noexcept;

    private:
        std::ifstream m_file;

        StreamDescriptor m_descriptor; // 영상 정보 + codecConfig 
        FrameLimits m_limits;

        std::uint64_t m_frameCount = 0;
        std::uint64_t m_readFrameCount = 0;
        std::uint64_t m_lastFrameId = 0;
    };
}
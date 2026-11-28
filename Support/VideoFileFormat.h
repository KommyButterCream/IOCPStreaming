#pragma once

#include <array>   // for std::array
#include <cstddef> // for std::byte, std::size_t
#include <cstdint> // for std::uint16_t, std::uint32_t, std::uint64_t

namespace IOCPStreaming::VideoFileFormat
{
    inline constexpr std::array<char, 8> Magic
    {
        'I', 'O', 'C', 'P', 'V', 'I', 'D', '\0'
    };

    inline constexpr std::uint16_t Version = 1;

    inline constexpr std::size_t FileHeaderBytes = 48;
    inline constexpr std::size_t FrameRecordBytes = 56;
    inline constexpr std::size_t FrameHashBytes = 32;

    inline constexpr std::uint32_t IdrFlag = 1U;
    inline constexpr std::uint32_t KnownFrameFlags = IdrFlag;

    using FrameHash = std::array<std::byte, FrameHashBytes>;

    struct FrameRecord
    {
        std::uint64_t frameId = 0;
        std::uint64_t pts = 0;

        std::uint32_t flags = 0;
        std::uint32_t dataBytes = 0;

        FrameHash hash{};
    };
}
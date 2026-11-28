#pragma once

#include <array>   // for std::array
#include <cstddef> // for std::byte, std::size_t
#include <cstdint> // for std::uint16_t, std::uint32_t, std::uint64_t

namespace IOCPStreaming::VideoFileFormat
{
    inline constexpr std::array<char, 8> k_Magic
    {
        'I', 'O', 'C', 'P', 'V', 'I', 'D', '\0'
    };

    inline constexpr std::uint16_t k_Version = 1;

    inline constexpr std::size_t k_FileHeaderBytes = 48;
    inline constexpr std::size_t k_FrameRecordBytes = 56;
    inline constexpr std::size_t k_FrameHashBytes = 32;

    inline constexpr std::uint32_t k_IdrFlag = 1U;
    inline constexpr std::uint32_t k_KnownFrameFlags = k_IdrFlag;

    using FrameHash = std::array<std::byte, k_FrameHashBytes>;

    struct FrameRecord
    {
        std::uint64_t frameId = 0;
        std::uint64_t pts = 0;

        std::uint32_t flags = 0;
        std::uint32_t dataBytes = 0;

        FrameHash hash{};
    };
}
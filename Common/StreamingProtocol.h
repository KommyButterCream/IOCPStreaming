#pragma once

#include "FrameTypes.h"
#include "PacketTypes.h"

#include <cstddef> // for std::byte, std::size_t
#include <cstdint> // for std::uint16_t, std::uint32_t, std::uint64_t
#include <span>    // for std::span

namespace IOCPStreaming::Protocol
{
	inline constexpr std::uint16_t Version = 1;

	inline constexpr IOCPNetwork::PacketId StreamInfoId = 1000;
	inline constexpr IOCPNetwork::PacketId StreamReadyId = 1001;
	inline constexpr IOCPNetwork::PacketId FrameChunkId = 1002;

	inline constexpr std::size_t StreamInfoHeaderBytes = 40;
	inline constexpr std::size_t StreamReadyPayloadBytes = 8;

	inline constexpr std::size_t MaxWirePacketBytes = 32 * 1024;
	inline constexpr std::size_t MaxPayloadBytes = MaxWirePacketBytes - IOCPNetwork::PacketHeaderSize;

	inline constexpr std::size_t FrameChunkHeaderBytes = 40;
	inline constexpr std::size_t FrameChunkDataBytes = MaxPayloadBytes - FrameChunkHeaderBytes;

	inline constexpr std::uint32_t FrameIdrFlag = 1U;
	inline constexpr std::uint32_t KnownFrameFlags = FrameIdrFlag;

	// 컴파일 타임 검증
	static_assert(StreamInfoHeaderBytes < MaxPayloadBytes);
	static_assert(StreamReadyPayloadBytes <= MaxPayloadBytes);
	static_assert(IOCPNetwork::IsServicePacketId(StreamInfoId));
	static_assert(IOCPNetwork::IsServicePacketId(StreamReadyId));
	static_assert(IOCPNetwork::IsServicePacketId(FrameChunkId));
	static_assert(MaxWirePacketBytes <= IOCPNetwork::MaxPacketSize);
	static_assert(MaxPayloadBytes > FrameChunkHeaderBytes);

	// 전체 프레임 크기와 청크 번호로 계산한 위치, 길이 정보
	struct FrameChunkLayout
	{
		std::uint32_t chunkCount = 0;

		std::size_t dataOffset = 0;
		std::size_t dataBytes = 0;
	};

	// 수신한 청크의 메타데이터와 빌린 영상 바이트 범위
	struct FrameChunkView
	{
		std::uint64_t epoch = 0;
		std::uint64_t frameId = 0;
		std::uint64_t pts = 0;

		std::uint32_t frameBytes = 0;
		std::uint32_t chunkIndex = 0;
		std::uint32_t chunkCount = 0;

		bool isIdr = false;

		std::span<const std::byte> data;
	};

	// 정수를 리틀엔디언으로 읽고 쓰기 위한 함수 정의
	[[nodiscard]] bool WriteUInt16(std::span<std::byte>& destination, std::uint16_t value) noexcept;
	[[nodiscard]] bool WriteUInt32(std::span<std::byte>& destination, std::uint32_t value) noexcept;
	[[nodiscard]] bool WriteUInt64(std::span<std::byte>& destination, std::uint64_t value) noexcept;

	[[nodiscard]] bool ReadUInt16(std::span<const std::byte>& source, std::uint16_t& value) noexcept;
	[[nodiscard]] bool ReadUInt32(std::span<const std::byte>& source, std::uint32_t& value) noexcept;
	[[nodiscard]] bool ReadUInt64(std::span<const std::byte>& source, std::uint64_t& value) noexcept;

	// < --- Stream Info --- >
	[[nodiscard]] bool TryGetStreamInfoPayloadSize(
		const StreamDescriptor& descriptor,
		const FrameLimits& limits,
		std::size_t& payloadSize) noexcept;

	[[nodiscard]] bool WriteStreamInfo(
		std::span<std::byte> destination,
		const StreamDescriptor& descriptor,
		const FrameLimits& limits) noexcept;

	[[nodiscard]] bool ReadStreamInfo(
		std::span<const std::byte> source,
		const FrameLimits& limits,
		StreamDescriptor& descriptor) noexcept;

	// < --- Stream Ready --- >
	[[nodiscard]] bool WriteStreamReady(
		std::span<std::byte> destination,
		std::uint64_t epoch) noexcept;

	[[nodiscard]] bool ReadStreamReady(
		std::span<const std::byte> source,
		std::uint64_t& epoch) noexcept;

	// < --- Frame Chunk --- >
	[[nodiscard]] bool TryGetFrameChunkLayout(
		std::size_t frameBytes,
		std::uint32_t chunkIndex,
		const FrameLimits& limits,
		FrameChunkLayout& layout) noexcept;

	[[nodiscard]] bool WriteFrameChunk(
		std::span<std::byte> destination,
		const EncodedFrame& frame,
		std::uint32_t chunkIndex,
		const FrameLimits& limits) noexcept;

	[[nodiscard]] bool ReadFrameChunk(
		std::span<const std::byte> source,
		const FrameLimits& limits,
		FrameChunkView& chunk) noexcept;
}

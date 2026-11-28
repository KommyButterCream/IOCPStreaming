#include "StreamingProtocol.h"

#include <algorithm> // for std::min
#include <array>     // for std::array
#include <cstddef>   // for std::to_integer
#include <cstring>   // for std::memcpy
#include <limits>    // for std::numeric_limits
#include <new>       // for std::bad_alloc
#include <utility>   // for std::move

namespace IOCPStreaming::Protocol
{
	namespace
	{
		bool WriteUnsigned(std::span<std::byte>& destination, std::size_t byteCount, std::uint64_t value) noexcept
		{
			if (destination.size() < byteCount)
			{
				return false;
			}

			for (std::size_t index = 0; index < byteCount; ++index)
			{
				destination[index] = static_cast<std::byte>((value >> (index * 8)) & 0xFFu);
			}

			destination = destination.subspan(byteCount);

			return true;
		}

		bool ReadUnsigned(std::span<const std::byte>& source, std::size_t byteCount, std::uint64_t& value) noexcept
		{
			if (source.size() < byteCount)
			{
				return false;
			}

			std::uint64_t result = 0;

			for (std::size_t index = 0; index < byteCount; ++index)
			{
				result |= std::to_integer<std::uint64_t>(source[index]) << (index * 8);
			}

			value = result;
			source = source.subspan(byteCount);

			return true;
		}
	}

	bool WriteUInt16(std::span<std::byte>& destination, std::uint16_t value) noexcept
	{
		return WriteUnsigned(destination, 2, value);
	}

	bool WriteUInt32(std::span<std::byte>& destination, std::uint32_t value) noexcept
	{
		return WriteUnsigned(destination, 4, value);
	}

	bool WriteUInt64(std::span<std::byte>& destination, std::uint64_t value) noexcept
	{
		return WriteUnsigned(destination, 8, value);
	}

	bool ReadUInt16(std::span<const std::byte>& source, std::uint16_t& value) noexcept
	{
		std::uint64_t result = 0;

		if (!ReadUnsigned(source, 2, result))
		{
			return false;
		}

		value = static_cast<std::uint16_t>(result);

		return true;
	}

	bool ReadUInt32(std::span<const std::byte>& source, std::uint32_t& value) noexcept
	{
		std::uint64_t result = 0;

		if (!ReadUnsigned(source, 4, result))
		{
			return false;
		}

		value = static_cast<std::uint32_t>(result);

		return true;
	}

	bool ReadUInt64(std::span<const std::byte>& source, std::uint64_t& value) noexcept
	{
		return ReadUnsigned(source, 8, value);
	}

	bool TryGetStreamInfoPayloadSize(
		const StreamDescriptor& descriptor,
		const FrameLimits& limits,
		std::size_t& payloadSize) noexcept
	{
		if (!IsValidStreamDescriptor(descriptor, limits))
		{
			return false;
		}

		if (descriptor.codecConfig.size() > MaxPayloadBytes - StreamInfoHeaderBytes)
		{
			return false;
		}

		payloadSize = StreamInfoHeaderBytes + descriptor.codecConfig.size();

		return true;
	}

	bool WriteStreamInfo(
		std::span<std::byte> destination,
		const StreamDescriptor& descriptor,
		const FrameLimits& limits) noexcept
	{
		std::size_t payloadSize = 0;

		if (!TryGetStreamInfoPayloadSize(descriptor, limits, payloadSize))
		{
			return false;
		}

		if (destination.size() < payloadSize)
		{
			return false;
		}

		std::array<std::byte, StreamInfoHeaderBytes> header{};
		std::span<std::byte> headerDestination{ header };

		const bool headerWritten =
			WriteUInt16(headerDestination, Version) &&
			WriteUInt16(headerDestination, static_cast<std::uint16_t>(descriptor.codec)) &&
			WriteUInt64(headerDestination, descriptor.epoch) &&
			WriteUInt32(headerDestination, descriptor.width) &&
			WriteUInt32(headerDestination, descriptor.height) &&
			WriteUInt32(headerDestination, descriptor.frameRateNumerator) &&
			WriteUInt32(headerDestination, descriptor.frameRateDenominator) &&
			WriteUInt32(headerDestination, descriptor.timeBaseNumerator) &&
			WriteUInt32(headerDestination, descriptor.timeBaseDenominator) &&
			WriteUInt32(headerDestination, static_cast<std::uint32_t>(descriptor.codecConfig.size()));

		if (!headerWritten || !headerDestination.empty())
		{
			return false;
		}

		// 헤더 저장
		std::memcpy(destination.data(), header.data(), header.size());

		// codecConfig 저장
		std::memcpy(destination.data() + StreamInfoHeaderBytes, descriptor.codecConfig.data(), descriptor.codecConfig.size());

		return true;
	}

	bool ReadStreamInfo(
		std::span<const std::byte> source,
		const FrameLimits& limits,
		StreamDescriptor& descriptor) noexcept
	{
		if (source.size() < StreamInfoHeaderBytes ||
			source.size() > MaxPayloadBytes)
		{
			return false;
		}

		StreamDescriptor result;

		std::uint16_t version = 0;
		std::uint16_t codec = 0;
		std::uint32_t codecConfigBytes = 0;

		const bool headerRead =
			ReadUInt16(source, version) &&
			ReadUInt16(source, codec) &&
			ReadUInt64(source, result.epoch) &&
			ReadUInt32(source, result.width) &&
			ReadUInt32(source, result.height) &&
			ReadUInt32(source, result.frameRateNumerator) &&
			ReadUInt32(source, result.frameRateDenominator) &&
			ReadUInt32(source, result.timeBaseNumerator) &&
			ReadUInt32(source, result.timeBaseDenominator) &&
			ReadUInt32(source, codecConfigBytes);

		if (!headerRead)
		{
			return false;
		}

		if (version != Version)
		{
			return false;
		}

		if (codec != static_cast<std::uint16_t>(VideoCodec::H264))
		{
			return false;
		}

		if (codecConfigBytes == 0 ||
			codecConfigBytes > limits.maxCodecConfigBytes ||
			source.size() != codecConfigBytes)
		{
			return false;
		}

		result.codec = static_cast<VideoCodec>(codec);

		try
		{
			result.codecConfig.assign(source.begin(), source.end());
		}
		catch (const std::bad_alloc&)
		{
			return false;
		}

		if (!IsValidStreamDescriptor(result, limits))
		{
			return false;
		}

		descriptor = std::move(result);

		return true;
	}

	bool WriteStreamReady(
		std::span<std::byte> destination,
		std::uint64_t epoch) noexcept
	{
		if (epoch == 0)
		{
			return false;
		}

		return WriteUInt64(destination, epoch);
	}

	bool ReadStreamReady(
		std::span<const std::byte> source,
		std::uint64_t& epoch) noexcept
	{
		if (source.size() != StreamReadyPayloadBytes)
		{
			return false;
		}

		std::uint64_t result = 0;

		if (!ReadUInt64(source, result))
		{
			return false;
		}

		if (result == 0)
		{
			return false;
		}

		epoch = result;

		return true;
	}

	bool TryGetFrameChunkLayout(
		std::size_t frameBytes,
		std::uint32_t chunkIndex,
		const FrameLimits& limits,
		FrameChunkLayout& layout) noexcept
	{
		if (!IsValidEncodedFrameSize(frameBytes, limits))
		{
			return false;
		}

		if (frameBytes > std::numeric_limits<std::uint32_t>::max())
		{
			return false;
		}

		const std::size_t chunkCount = (frameBytes - 1) / FrameChunkDataBytes + 1;

		if (chunkIndex >= chunkCount)
		{
			return false;
		}

		FrameChunkLayout result;

		result.chunkCount = static_cast<std::uint32_t>(chunkCount);
		result.dataOffset = static_cast<std::size_t>(chunkIndex) * FrameChunkDataBytes;
		result.dataBytes = std::min(FrameChunkDataBytes, frameBytes - result.dataOffset);

		layout = result;

		return true;
	}

	bool WriteFrameChunk(
		std::span<std::byte> destination,
		const EncodedFrame& frame,
		std::uint32_t chunkIndex,
		const FrameLimits& limits) noexcept
	{
		if (frame.epoch == 0)
		{
			return false;
		}

		FrameChunkLayout layout;

		if (!TryGetFrameChunkLayout(
			frame.data.size(),
			chunkIndex,
			limits,
			layout))
		{
			return false;
		}

		const std::size_t payloadSize = FrameChunkHeaderBytes + layout.dataBytes;

		if (destination.size() < payloadSize)
		{
			return false;
		}

		const std::uint32_t flags = frame.isIdr ? FrameIdrFlag : 0U;

		std::array<std::byte, FrameChunkHeaderBytes> header{};
		std::span<std::byte> headerDestination{ header };

		const bool headerWritten =
			WriteUInt64(headerDestination, frame.epoch) &&
			WriteUInt64(headerDestination, frame.frameId) &&
			WriteUInt64(headerDestination, frame.pts) &&
			WriteUInt32(headerDestination, static_cast<std::uint32_t>(frame.data.size())) &&
			WriteUInt32(headerDestination, chunkIndex) &&
			WriteUInt32(headerDestination, layout.chunkCount) &&
			WriteUInt32(headerDestination, flags);

		if (!headerWritten || !headerDestination.empty())
		{
			return false;
		}

		std::memcpy(destination.data(), header.data(), header.size());

		std::memcpy(destination.data() + FrameChunkHeaderBytes,
			frame.data.data() + layout.dataOffset,
			layout.dataBytes);

		return true;
	}

	bool ReadFrameChunk(
		std::span<const std::byte> source,
		const FrameLimits& limits,
		FrameChunkView& chunk) noexcept
	{
		if (source.size() < FrameChunkHeaderBytes ||
			source.size() > MaxPayloadBytes)
		{
			return false;
		}

		FrameChunkView result;
		std::uint32_t flags = 0;

		const bool headerRead =
			ReadUInt64(source, result.epoch) &&
			ReadUInt64(source, result.frameId) &&
			ReadUInt64(source, result.pts) &&
			ReadUInt32(source, result.frameBytes) &&
			ReadUInt32(source, result.chunkIndex) &&
			ReadUInt32(source, result.chunkCount) &&
			ReadUInt32(source, flags);

		if (!headerRead)
		{
			return false;
		}

		if (result.epoch == 0)
		{
			return false;
		}

		if ((flags & ~KnownFrameFlags) != 0)
		{
			return false;
		}

		FrameChunkLayout layout;

		if (!TryGetFrameChunkLayout(
			result.frameBytes,
			result.chunkIndex,
			limits,
			layout))
		{
			return false;
		}

		if (result.chunkCount != layout.chunkCount)
		{
			return false;
		}

		if (source.size() != layout.dataBytes)
		{
			return false;
		}

		result.isIdr = (flags & FrameIdrFlag) != 0;
		result.data = source;

		chunk = result;

		return true;
	}
}

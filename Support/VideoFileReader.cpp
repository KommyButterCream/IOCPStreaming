#include "VideoFileReader.h"

#include "../Common/StreamingProtocol.h"

#include <array>     // for std::array
#include <cstddef>   // for std::byte
#include <cstdint>   // for std::uint16_t, std::uint32_t, std::uint64_t
#include <cstring>	 // for std::memcmp, std::memcpy
#include <ios>       // for std::ios, std::ios_base::failure, std::streamsize
#include <limits>    // for std::numeric_limits
#include <new>       // for std::bad_alloc
#include <span>      // for std::span
#include <stdexcept> // for std::length_error
#include <utility>   // for std::move

namespace IOCPStreaming
{
	namespace
	{
		[[nodiscard]] VideoFileStatus ReadExact(std::ifstream& file, std::span<std::byte> destination)
		{
			// 요청한 바이트를 파일로부터 전부 읽었는지 확인

			if (destination.empty())
			{
				return VideoFileStatus::Success;
			}

			if (destination.size() > static_cast<std::size_t>((std::numeric_limits<std::streamsize>::max)()))
			{
				return VideoFileStatus::InvalidFormat;
			}

			const auto count = static_cast<std::streamsize>(destination.size());

			file.read(reinterpret_cast<char*>(destination.data()), count);

			if (file.bad())
			{
				return VideoFileStatus::ReadFailed;
			}

			// gcount : 실제로 읽어 들인 데이터 수량
			if (file.gcount() != count)
			{
				// EOF 라면 Truncated 된 상태일 것이다.
				return file.eof() ? VideoFileStatus::Truncated : VideoFileStatus::ReadFailed;
			}

			// 요청한 양을 모두 읽으면 success
			return VideoFileStatus::Success;
		}
	}

	VideoFileStatus VideoFileReader::Open(
		const std::filesystem::path& path,
		std::uint64_t epoch,
		const FrameLimits& limits) noexcept
	{
		if (path.empty() ||
			epoch == 0 ||
			limits.maxWidth == 0 ||
			limits.maxHeight == 0 ||
			limits.maxCodecConfigBytes == 0 ||
			limits.maxEncodedFrameBytes == 0)
		{
			return VideoFileStatus::InvalidArgument;
		}

		try
		{
			std::ifstream file(path, std::ios::binary);

			if (!file.is_open())
			{
				return VideoFileStatus::OpenFailed;
			}

			std::array<std::byte, VideoFileFormat::FileHeaderBytes> header{};

			auto status = ReadExact(file, header);

			if (status != VideoFileStatus::Success)
			{
				return status;
			}

			if (std::memcmp(header.data(), VideoFileFormat::Magic.data(), VideoFileFormat::Magic.size()) != 0)
			{
				return VideoFileStatus::InvalidFormat;
			}

			std::span<const std::byte> source(header);
			source = source.subspan(VideoFileFormat::Magic.size());

			std::uint16_t version = 0;
			std::uint16_t codec = 0;
			std::uint32_t codecConfigBytes = 0;
			std::uint64_t frameCount = 0;

			StreamDescriptor descriptor;
			descriptor.epoch = epoch;

			if (!Protocol::ReadUInt16(source, version) ||
				!Protocol::ReadUInt16(source, codec) ||
				!Protocol::ReadUInt32(source, descriptor.width) ||
				!Protocol::ReadUInt32(source, descriptor.height) ||
				!Protocol::ReadUInt32(source, descriptor.frameRateNumerator) ||
				!Protocol::ReadUInt32(source, descriptor.frameRateDenominator) ||
				!Protocol::ReadUInt32(source, descriptor.timeBaseNumerator) ||
				!Protocol::ReadUInt32(source, descriptor.timeBaseDenominator) ||
				!Protocol::ReadUInt32(source, codecConfigBytes) ||
				!Protocol::ReadUInt64(source, frameCount) ||
				!source.empty())
			{
				return VideoFileStatus::InvalidFormat;
			}

			if (version != VideoFileFormat::Version || codec != static_cast<std::uint16_t>(VideoCodec::H264))
			{
				return VideoFileStatus::InvalidFormat;
			}

			descriptor.codec = static_cast<VideoCodec>(codec);

			if (codecConfigBytes == 0 || codecConfigBytes > limits.maxCodecConfigBytes)
			{
				return VideoFileStatus::InvalidFormat;
			}

			if (descriptor.width == 0 ||
				descriptor.width > limits.maxWidth ||
				descriptor.height == 0 ||
				descriptor.height > limits.maxHeight ||
				descriptor.frameRateNumerator == 0 ||
				descriptor.frameRateDenominator == 0 ||
				descriptor.timeBaseNumerator == 0 ||
				descriptor.timeBaseDenominator == 0)
			{
				return VideoFileStatus::InvalidFormat;
			}

			descriptor.codecConfig.resize(codecConfigBytes);

			status = ReadExact(file, std::span<std::byte>(descriptor.codecConfig));

			if (status != VideoFileStatus::Success)
			{
				return status;
			}

			if (!IsValidStreamDescriptor(descriptor, limits))
			{
				return VideoFileStatus::InvalidFormat;
			}

			m_file.swap(file);

			m_descriptor = std::move(descriptor);
			m_limits = limits;

			m_frameCount = frameCount;
			m_readFrameCount = 0;
			m_lastFrameId = 0;

			return VideoFileStatus::Success;
		}
		catch (const std::bad_alloc&)
		{
			return VideoFileStatus::NoMemory;
		}
		catch (const std::length_error&)
		{
			return VideoFileStatus::InvalidFormat;
		}
		catch (const std::ios_base::failure&)
		{
			return VideoFileStatus::ReadFailed;
		}
	}

	VideoFrameReadResult VideoFileReader::ReadNext() noexcept
	{
		if (!m_file.is_open())
		{
			return {};
		}

		const auto fail = [this](VideoFileStatus status)
		{
			Close();

			VideoFrameReadResult result;
			result.status = status;

			return result;
		};

		try
		{
			if (m_readFrameCount == m_frameCount)
			{
				// 모든 프레임을 다 읽은 경우
				const auto next = m_file.peek();

				if (m_file.bad())
				{
					return fail(VideoFileStatus::ReadFailed);
				}

				if (!m_file.eof())
				{
					if (next == std::ifstream::traits_type::eof())
					{
						return fail(VideoFileStatus::ReadFailed);
					}

					// 추가 데이터가 있는 경우
					return fail(VideoFileStatus::InvalidFormat);
				}

				// EOF 처리
				VideoFrameReadResult result;
				result.status = VideoFileStatus::EndOfFile;

				return result;
			}

			// 56 바이트 프레임 레코드 읽기
			std::array<std::byte, VideoFileFormat::FrameRecordBytes> bytes{};

			auto status = ReadExact(m_file, bytes);

			if (status != VideoFileStatus::Success)
			{
				return fail(status);
			}

			VideoFileFormat::FrameRecord record;
			std::span<const std::byte> source(bytes);

			if (!Protocol::ReadUInt64(source, record.frameId) ||
				!Protocol::ReadUInt64(source, record.pts) ||
				!Protocol::ReadUInt32(source, record.flags) ||
				!Protocol::ReadUInt32(source, record.dataBytes) ||
				source.size() != record.hash.size())
			{
				return fail(VideoFileStatus::InvalidFormat);
			}

			std::memcpy(record.hash.data(), source.data(), record.hash.size());

			if ((record.flags & ~VideoFileFormat::KnownFrameFlags) != 0 ||
				!IsValidEncodedFrameSize(record.dataBytes, m_limits))
			{
				return fail(VideoFileStatus::InvalidFormat);
			}

			const bool isIdr = (record.flags & VideoFileFormat::IdrFlag) != 0;

			if (m_readFrameCount == 0)
			{
				// 첫 프레임은 IDR 이 항상 true 여야 한다.
				if (!isIdr)
				{
					return fail(VideoFileStatus::InvalidFormat);
				}
			}
			else
			{
				// 두번째 프레임 이상에서 이상 조건 처리
				if (record.frameId <= m_lastFrameId)
				{
					return fail(VideoFileStatus::InvalidFormat);
				}

				// 일반 프레임은 lastFrameId + 1 이여야 한다.
				if (!isIdr && record.frameId != m_lastFrameId + 1)
				{
					return fail(VideoFileStatus::InvalidFormat);
				}
			}

			// 프레임 레코더 까지 읽었으므로 m_file 은 영상 데이터 위치에 있다.
			EncodedFrame frame;

			frame.epoch = m_descriptor.epoch;
			frame.frameId = record.frameId;
			frame.pts = record.pts;
			frame.isIdr = isIdr;

			frame.data.resize(record.dataBytes);

			status = ReadExact(m_file, std::span<std::byte>(frame.data));

			if (status != VideoFileStatus::Success)
			{
				return fail(status);
			}

			m_lastFrameId = record.frameId;
			++m_readFrameCount;

			VideoFrameReadResult result;
			result.status = VideoFileStatus::Success;
			result.frame = std::move(frame);
			result.expectedHash = record.hash;

			return result;
		}
		catch (const std::bad_alloc&)
		{
			return fail(VideoFileStatus::NoMemory);
		}
		catch (const std::length_error&)
		{
			return fail(VideoFileStatus::InvalidFormat);
		}
		catch (const std::ios_base::failure&)
		{
			return fail(VideoFileStatus::ReadFailed);
		}
	}

	void VideoFileReader::Close() noexcept
	{
		if (m_file.is_open())
		{
			m_file.close();
		}

		m_file.clear();

		m_descriptor = StreamDescriptor{};
		m_limits = FrameLimits{};

		m_frameCount = 0;
		m_readFrameCount = 0;
		m_lastFrameId = 0;
	}

	const StreamDescriptor& VideoFileReader::GetDescriptor() const noexcept
	{
		return m_descriptor;
	}

	std::uint64_t VideoFileReader::GetFrameCount() const noexcept
	{
		return m_frameCount;
	}
}
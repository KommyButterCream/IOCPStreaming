#include "FrameTypes.h"

namespace IOCPStreaming
{
	// 영상 정보와 코덱 설정이 지원 범위 안에 있는지 확인
	[[nodiscard]] bool IsValidStreamDescriptor(
		const StreamDescriptor& descriptor,
		const FrameLimits& limits) noexcept
	{
		if (descriptor.epoch == 0)
		{
			return false;
		}

		if (descriptor.codec != VideoCodec::H264)
		{
			return false;
		}

		if (descriptor.width == 0 || descriptor.width > limits.maxWidth ||
			descriptor.height == 0 || descriptor.height > limits.maxHeight)
		{
			return false;
		}

		if (descriptor.frameRateNumerator == 0 || descriptor.frameRateDenominator == 0)
		{
			return false;
		}

		if (descriptor.timeBaseNumerator == 0 || descriptor.timeBaseDenominator == 0)
		{
			return false;
		}

		if (descriptor.codecConfig.empty() || descriptor.codecConfig.size() > limits.maxCodecConfigBytes)
		{
			return false;
		}

		return true;
	}

	// 메모리 확보 전에 인코딩 프레임 크기가 허용 범위인지 확인
	[[nodiscard]] bool IsValidEncodedFrameSize(
		std::size_t size,
		const FrameLimits& limits) noexcept
	{
		return size != 0 && size <= limits.maxEncodedFrameBytes;
	}

	// 완성 프레임의 크기와 스트림 세대가 유효한지 확인
	[[nodiscard]] bool IsValidEncodedFrame(
		const EncodedFrame& frame,
		const StreamDescriptor& descriptor,
		const FrameLimits& limits) noexcept
	{
		if (!IsValidStreamDescriptor(descriptor, limits))
		{
			return false;
		}

		if (frame.epoch != descriptor.epoch)
		{
			return false;
		}

		return IsValidEncodedFrameSize(frame.data.size(), limits);
	}
}
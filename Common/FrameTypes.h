#pragma once

#include <cstddef> // for std::byte, std::size_t
#include <cstdint> // for std::uint16_t, std::uint32_t, std::uint64_t
#include <vector>  // for std::vector

namespace IOCPStreaming
{
	// 인코딩 코덱 종류, 현재는 H264 만 지원
	enum class VideoCodec : std::uint16_t
	{
		H264 = 1
	};

	// 프레임의 과도한 메모리 사용, 크기 제한
	struct FrameLimits
	{
		std::uint32_t maxWidth = 8192;
		std::uint32_t maxHeight = 8192;

		std::size_t maxCodecConfigBytes = 16 * 1024; // 16K
		std::size_t maxEncodedFrameBytes = 8 * 1024 * 1024; // 8M
	};

	// 스트림을 해석하기 위한 정보
	struct StreamDescriptor
	{
		std::uint64_t epoch = 0;

		VideoCodec codec = VideoCodec::H264;

		std::uint32_t width = 0;
		std::uint32_t height = 0;

		std::uint32_t frameRateNumerator = 60;
		std::uint32_t frameRateDenominator = 1;

		std::uint32_t timeBaseNumerator = 1;
		std::uint32_t timeBaseDenominator = 1'000'000;

		std::vector<std::byte> codecConfig;
	};

	// 프레임 하나의 인코딩 데이터와 재생 정보 소유
	struct EncodedFrame
	{
		EncodedFrame() = default;

		EncodedFrame(const EncodedFrame&) = delete;
		EncodedFrame& operator=(const EncodedFrame&) = delete;

		EncodedFrame(EncodedFrame&&) noexcept = default;
		EncodedFrame& operator=(EncodedFrame&&) noexcept = default;

		std::uint64_t epoch = 0;
		std::uint64_t frameId = 0;
		std::uint64_t pts = 0;

		bool isIdr = false;

		std::vector<std::byte> data;
	};

	// 영상 정보와 코덱 설정이 지원 범위 안에 있는지 확인
	[[nodiscard]] bool IsValidStreamDescriptor(
		const StreamDescriptor& descriptor, 
		const FrameLimits& limits) noexcept;


	// 메모리 확보 전에 인코딩 프레임 크기가 허용 범위인지 확인
	[[nodiscard]] bool IsValidEncodedFrameSize(
		std::size_t size,
		const FrameLimits& limits) noexcept;

	// 완성 프레임의 크기와 스트림 세대가 유효한지 확인
	[[nodiscard]] bool IsValidEncodedFrame(
		const EncodedFrame& frame,
		const StreamDescriptor& descriptor,
		const FrameLimits& limits) noexcept;
}


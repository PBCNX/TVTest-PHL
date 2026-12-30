// TVTest-PHL
// Copyright (C) 2026 PBCNX
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef TVTEST_CHANNELSCANRULE_H
#define TVTEST_CHANNELSCANRULE_H

#include <cstdint>
#include <string_view>

namespace TVTest
{

namespace ChannelScanRule
{

	constexpr std::uint8_t ServiceTypeDigitalTV = 0x01;
	constexpr std::uint8_t ServiceTypeDigitalAudio = 0x02;
	constexpr std::uint8_t ServiceTypePromotionVideo = 0xA5;
	constexpr std::uint8_t ServiceType4KTV = 0xAD;
	constexpr std::uint8_t ServiceTypeData = 0xC0;

	inline bool IsDefaultServiceType(std::uint8_t ServiceType)
	{
		return ServiceType == ServiceTypeDigitalTV
			|| ServiceType == ServiceTypeDigitalAudio
			|| ServiceType == ServiceTypePromotionVideo
			|| ServiceType == ServiceType4KTV
#ifdef TVTEST_FOR_1SEG
			|| ServiceType == ServiceTypeData
#endif
			;
	}

	inline bool IsServiceDisabledByDefault(
		bool fPhilippineRegion,
		std::uint8_t ServiceType,
		std::uint16_t NetworkID,
		std::uint16_t TransportStreamID,
		std::uint16_t ServiceID,
		std::wstring_view Name,
		int ServiceCount,
		bool fBSNetwork,
		bool f1SegService)
	{
		return !IsDefaultServiceType(ServiceType)
			|| (fBSNetwork && ServiceID < 190 && ServiceCount > 0)
			|| (NetworkID == TransportStreamID && ServiceCount > 0
				&& (!fPhilippineRegion || f1SegService))
			|| Name == L"\uFF0D";
	}

}

}

#endif

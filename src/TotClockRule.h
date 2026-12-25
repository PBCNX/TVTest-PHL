// TVTest-PHL
// Copyright (C) 2026 PBCNX
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef TVTEST_TOTCLOCKRULE_H
#define TVTEST_TOTCLOCKRULE_H

namespace TVTest {

// Do not reorder: live PC-clock match in UTC or local time (+/-10 min) wins every time (no station memory);
// then built-in network 1 / TSID 1 key, descriptor magnitude, +8 h; Japan mode returns 0.
inline int DecidePhilippineTOTOffsetMinutes(long long TotMinusNowUtcSeconds,
	int DescriptorOffsetMinutes, unsigned int NetworkID, unsigned int TransportStreamID,
	bool PhilippineRegion)
{
	if (!PhilippineRegion)
		return 0;
	constexpr long long TOLERANCE = 10 * 60;
	constexpr long long LOCAL_OFFSET = 8 * 60 * 60;
	if (TotMinusNowUtcSeconds > -TOLERANCE && TotMinusNowUtcSeconds < TOLERANCE)
		return 8 * 60;
	if (TotMinusNowUtcSeconds > LOCAL_OFFSET - TOLERANCE && TotMinusNowUtcSeconds < LOCAL_OFFSET + TOLERANCE)
		return 0;
	if (NetworkID == 0x0001 && TransportStreamID == 0x0001)
		return 0;
	if (DescriptorOffsetMinutes != 0)
		return DescriptorOffsetMinutes < 0 ? -DescriptorOffsetMinutes : DescriptorOffsetMinutes;
	return 8 * 60;
}

}

#endif

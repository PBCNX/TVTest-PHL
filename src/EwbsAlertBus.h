/*
  TVTest
  Copyright(c) 2008-2020 DBCTRADO
  Copyright (C) 2026 PBCNX
  SPDX-License-Identifier: GPL-2.0-or-later

  This program is free software; you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation; either version 2 of the License, or
  (at your option) any later version.

  This program is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with this program; if not, write to the Free Software
  Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
*/


#ifndef TVTEST_EWBS_ALERT_BUS_H
#define TVTEST_EWBS_ALERT_BUS_H


#include <string>
#include <vector>
#include "StringUtility.h"


namespace TVTest
{

	// EWBS alert bus: one producer publishes the decoded 0xFC emergency information descriptor as
	// JSON files and an unauthenticated window message. Show only; acting needs the file.
	class CEwbsAlertBus
	{
	public:
		static constexpr int CONTRACT_VERSION = 1;
		static constexpr LPCTSTR CONTRACT_NAME = TEXT("tvtest-phl.ewbs.alert");

		// Wire constant: do not derive it from the executable's name; renaming the binary would break existing consumers.
		static constexpr LPCTSTR NOTIFY_MESSAGE_NAME = TEXT("TVTest-PHL.EWBS.Alert.v1");

		enum class State {
			Active,	// State follows start_end_flag: Active while it is set; Ended once withdrawn.
			Ended,
		};

		struct Area
		{
			uint16_t Code = 0;
			String Allocation;
			String Kind;
			String Name;
			String Zone;
			String Region;
		};

		struct Alert
		{
			State State = State::Active;
			bool fStartEndFlag = false;
			bool fSignalLevel = false;
			uint16_t NetworkID = 0;
			uint16_t TransportStreamID = 0;
			uint16_t ServiceID = 0;
			String ServiceName;
			String ProviderName;
			std::vector<Area> Areas;
			String AreaText;
			String BannerText;
			uint16_t LocationCode = 0;
			bool fCoversLocation = false;
			bool fRelevant = false;
		};

		static bool Publish(const Alert &Alert);

		// Listen for this message; a publish posts it to HWND_BROADCAST with wParam = sequence.
		static UINT GetNotifyMessage();

		static bool GetHistoryFilePath(String *pPath);
		static bool GetLatestFilePath(String *pPath);
	};

}


#endif

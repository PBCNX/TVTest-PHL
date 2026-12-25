/*
  TVTest-PHL
  Copyright (C) 2026 PBCNX
  SPDX-License-Identifier: GPL-2.0-or-later

  Receiver-info rows generated from the databroadcast plugin's regionList[]; names come
  from FindEwbsAreaName() in AppMain.cpp. Prefecture uses the receiver-info numbering
  (not JIS X 0401; Hokkaido is split); 255 means unset.

  This program is free software; you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation; either version 2 of the License, or
  (at your option) any later version.
*/


#ifndef TVTEST_JAPAN_REGION_AREAS_H
#define TVTEST_JAPAN_REGION_AREAS_H


#include <cstddef>


namespace TVTest
{

	// Prefecture is the receiver-info number, 1-50, or 255 for unset.
	struct JapanRegionArea {
		unsigned short Code;
		unsigned char Prefecture;
	};

	inline const JapanRegionArea *GetJapanRegionAreaTable(int *pCount = nullptr)
	{
		static const JapanRegionArea Table[] = {
			{ 0x16B, 1 },	// 東北海道
			{ 0x16B, 2 },	// 西北海道
			{ 0x467, 3 },	// 青森県
			{ 0x5D4, 4 },	// 岩手県
			{ 0x758, 5 },	// 宮城県
			{ 0xAC6, 6 },	// 秋田県
			{ 0xE4C, 7 },	// 山形県
			{ 0x1AE, 8 },	// 福島県
			{ 0xC69, 9 },	// 茨城県
			{ 0xE38, 10 },	// 栃木県
			{ 0x98B, 11 },	// 群馬県
			{ 0x64B, 12 },	// 埼玉県
			{ 0x1C7, 13 },	// 千葉県
			{ 0xAAC, 14 },	// 東京都(島部を除く)
			{ 0x56C, 15 },	// 神奈川県
			{ 0x4CE, 16 },	// 新潟県
			{ 0x539, 17 },	// 富山県
			{ 0x6A6, 18 },	// 石川県
			{ 0x92D, 19 },	// 福井県
			{ 0xD4A, 20 },	// 山梨県
			{ 0x9D2, 21 },	// 長野県
			{ 0xA65, 22 },	// 岐阜県
			{ 0xA5A, 23 },	// 静岡県
			{ 0x966, 24 },	// 愛知県
			{ 0x2DC, 25 },	// 三重県
			{ 0xCE4, 26 },	// 滋賀県
			{ 0x59A, 27 },	// 京都府
			{ 0xCB2, 28 },	// 大阪府
			{ 0x674, 29 },	// 兵庫県
			{ 0xA93, 30 },	// 奈良県 
			{ 0x396, 31 },	// 和歌山県
			{ 0xD23, 32 },	// 鳥取県 
			{ 0x31B, 33 },	// 島根県
			{ 0x2B5, 34 },	// 岡山県
			{ 0xB31, 35 },	// 広島県
			{ 0xB98, 36 },	// 山口県
			{ 0xE62, 37 },	// 徳島県
			{ 0x9B4, 38 },	// 香川県
			{ 0x19D, 39 },	// 愛媛県
			{ 0x2E3, 40 },	// 高知県 
			{ 0x62D, 41 },	// 福岡県
			{ 0x959, 42 },	// 佐賀県
			{ 0xA2B, 43 },	// 長崎県
			{ 0x8A7, 44 },	// 熊本県
			{ 0xC8D, 45 },	// 大分県
			{ 0xD1C, 46 },	// 宮崎県
			{ 0xD45, 47 },	// 鹿児島県(南西諸島を除く)
			{ 0x372, 48 },	// 沖縄県
			{ 0xAAC, 49 },	// 東京都島部(伊豆・小笠原諸島)
			{ 0xD45, 50 },	// 鹿児島県島部(南西諸島の鹿児島県域)
		};

		if (pCount != nullptr)
			*pCount = static_cast<int>(sizeof(Table) / sizeof(Table[0]));
		return Table;
	}

}


#endif

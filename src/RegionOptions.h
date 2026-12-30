/*
  TVTest-PHL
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


#ifndef TVTEST_REGION_OPTIONS_H
#define TVTEST_REGION_OPTIONS_H


#include "Options.h"


namespace TVTest
{

	class CRegionOptions
		: public COptions
	{
	public:
		enum class TextCoding {
			Auto,
			Arib,
			Unicode,
		};

		enum class Region {
			Philippines,
			Japan,
		};

		Region GetRegion() const { return m_Region; }

		void SetRegion(Region Region);

		void RefreshTextCodingCombo();

		void RefreshRegionState();

		CRegionOptions() = default;
		~CRegionOptions();

		bool ReadSettings(CSettings &Settings) override;
		bool WriteSettings(CSettings &Settings) override;

		bool Create(HWND hwndOwner) override;

		unsigned short GetLocationCode() const { return m_LocationCode; }
		bool SetLocationCode(unsigned short Code);

		bool GetKeepAlertVisible() const { return m_fKeepAlertVisible; }
		void SetKeepAlertVisible(bool fKeep)
		{
			if (m_fKeepAlertVisible == fKeep)
				return;
			m_fKeepAlertVisible = fKeep;
			SetChanged();
		}

		TextCoding GetTextCoding() const
		{
			return m_Region == Region::Japan ? TextCoding::Arib : m_TextCoding;
		}

	private:
		INT_PTR DlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam) override;
		void RealizeStyle() override;

		void BuildAreaTree(HWND hTree);
		void UpdateAreaLabel(HWND hDlg);

		HTREEITEM FindAreaItem(HWND hTree, HTREEITEM hItem, unsigned short Code) const;

		unsigned short m_LocationCode = 0;
		unsigned short m_SelectedCode = 0;
		bool m_fKeepAlertVisible = true;
		TextCoding m_TextCoding = TextCoding::Auto;
		Region m_Region = Region::Philippines;
	};


	// Japan: rows from the plugin's JapanRegionAreas.h; prefecture stored: Tokyo, Kagoshima, Hokkaido each repeat a code.
	class CJapanRegionOptions
		: public COptions
	{
	public:
		CJapanRegionOptions() = default;
		~CJapanRegionOptions();

		bool ReadSettings(CSettings &Settings) override;
		bool WriteSettings(CSettings &Settings) override;

		bool Create(HWND hwndOwner) override;

		unsigned short GetLocationCode() const { return m_LocationCode; }
		bool SetLocationCode(unsigned short Code);

		unsigned char GetPrefectureCode() const { return m_PrefectureCode; }

		void RefreshRegionState();

		const String &GetPostalCode() const { return m_PostalCode; }

	private:
		INT_PTR DlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam) override;
		void RealizeStyle() override;

		void BuildAreaTree(HWND hTree);
		void UpdateAreaLabel(HWND hDlg);

		HTREEITEM FindAreaItem(HWND hTree, int Row) const;
		void SelectRow(int Row);

		void FillPostalBoxes(HWND hDlg);
		String GetPostalDigits(HWND hDlg) const;
		void OnPostalChanged(HWND hDlg, int Id);
		void UpdatePostalCity(HWND hDlg);
		void SelectPostalRow(HWND hDlg, unsigned short AreaCode);

		unsigned short m_LocationCode = 0;
		int m_SelectedRow = 0;
		unsigned char m_PrefectureCode = 255;
		String m_PostalCode;
		int m_PostalPreview = -1;
		bool m_fPostalInitialising = false;
		bool m_fKeepAlertAtOpen = false;
	};

}


#endif

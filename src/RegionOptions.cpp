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


#include "stdafx.h"
#include "TVTest.h"
#include "AppMain.h"
#include "Localization.h"
#include "RegionOptions.h"
#include "EwbsAreaTable.h"
#include "EwbsAreaNames.h"
#include "JapanRegionAreas.h"
#include "PostalPrefectureTable.h"
#include "DialogUtil.h"
#include "resource.h"
#include "Common/DebugDef.h"


namespace TVTest
{

namespace
{

constexpr unsigned short AREA_ZONE_MASK   = 0xE00;
constexpr unsigned short AREA_REGION_MASK = 0x1E0;
constexpr unsigned short AREA_CITY_MASK   = 0x01F;
constexpr unsigned short AREA_ZONE_REGION_MASK = 0xFE0;

int CountAreaCities(unsigned short Mask, unsigned short Value)
{
	int TableSize = 0;
	const EwbsAreaName *pTable = GetEwbsAreaNameTable(&TableSize);
	int Count = 0;

	for (int i = 0; i < TableSize; i++) {
		if ((pTable[i].Code & Mask) == Value && (pTable[i].Code & AREA_CITY_MASK) != 0)
			Count++;
	}
	return Count;
}

const wchar_t *AreaDisplayName(unsigned short Code)
{
	const bool fEnglish =
		GetAppClass().GeneralOptions.GetLanguage() == CGeneralOptions::LANGUAGE_ENGLISH;

	if (!fEnglish) {
		int TableSize = 0;
		const EwbsTranslatedName *pTranslated = GetEwbsAreaNameJaTable(&TableSize);

		for (int i = 0; i < TableSize; i++) {
			if (pTranslated[i].Code == Code)
				return pTranslated[i].pName;
		}
	}

	int TableSize = 0;
	const EwbsAreaName *pTable = GetEwbsAreaNameTable(&TableSize);

	for (int i = 0; i < TableSize; i++) {
		if (pTable[i].Code == Code)
			return pTable[i].pName;
	}
	return nullptr;
}

HFONT GetOptionValueFont(HWND hDlg)
{
	static HFONT hFont = nullptr;
	static LOGFONT lfCreated = {};
	LOGFONT lf = {};
	const HWND hControl = ::GetDlgItem(hDlg, IDC_OPTIONS_REGION_LOCATION);
	const HFONT hControlFont = GetWindowFont(hControl != nullptr ? hControl : hDlg);

	if (::GetObject(hControlFont, sizeof(lf), &lf) > 0) {
		lf.lfWeight = FW_BOLD;
		if (hFont == nullptr
				|| lf.lfHeight != lfCreated.lfHeight
				|| ::lstrcmp(lf.lfFaceName, lfCreated.lfFaceName) != 0) {
			if (hFont != nullptr)
				::DeleteObject(hFont);
			hFont = ::CreateFontIndirect(&lf);
			lfCreated = lf;
		}
	}

	return hFont;
}

String FormatAreaLabel(unsigned short Code, int Cities)
{
	const wchar_t *pName = AreaDisplayName(Code);

	if (pName == nullptr)
		pName = TEXT("");
	TCHAR szCode[16];
	String Text;

	::_sntprintf_s(szCode, lengthof(szCode), _TRUNCATE, TEXT("[%03X]"), Code);
	Text = szCode;
	Text += TEXT(" - ");
	Text += pName;
	if (Cities > 0) {
		Text += TEXT(" (");
		Text += FormatLocationCount(Cities);
		Text += TEXT(")");
	}
	return Text;
}

HTREEITEM InsertAreaItem(HWND hTree, HTREEITEM hParent, const String &Text, unsigned short Code)
{
	TVINSERTSTRUCT tvis = {};

	tvis.hParent = hParent;
	tvis.hInsertAfter = TVI_LAST;
	tvis.item.mask = TVIF_TEXT | TVIF_PARAM;
	tvis.item.pszText = const_cast<LPTSTR>(Text.c_str());
	tvis.item.lParam = Code;
	return TreeView_InsertItem(hTree, &tvis);
}



constexpr int POSTAL_DIGIT_COUNT = 7;

constexpr UINT WM_POSTAL_CHANGED = WM_APP;

bool IsPostalBox(int Id)
{
	return Id >= IDC_OPTIONS_REGION_POSTAL_1 && Id <= IDC_OPTIONS_REGION_POSTAL_7;
}

unsigned short FindPostalPrefectureArea(const TCHAR *pDigits, int Count)
{
	static constexpr int Lengths[] = { 7, 5, 2 };

	for (const int Length : Lengths) {
		if (Count < Length)
			continue;

		unsigned int Prefix = 0;

		for (int i = 0; i < Length; i++) {
			if (pDigits[i] < TEXT('0') || pDigits[i] > TEXT('9'))
				return 0;
			Prefix = Prefix * 10 + (pDigits[i] - TEXT('0'));
		}

		int TableSize = 0;
		const PostalPrefecturePrefix *pTable = GetPostalPrefectureTable(Length, &TableSize);
		int Low = 0;
		int High = TableSize - 1;

		while (Low <= High) {
			const int Middle = (Low + High) / 2;

			if (pTable[Middle].Prefix < Prefix)
				Low = Middle + 1;
			else if (pTable[Middle].Prefix > Prefix)
				High = Middle - 1;
			else
				return pTable[Middle].AreaCode;
		}
	}

	return 0;
}

int FindPostalCityIndex(const TCHAR *pDigits)
{
	unsigned int Code = 0;

	for (int i = 0; i < POSTAL_DIGIT_COUNT; i++) {
		if (pDigits[i] < TEXT('0') || pDigits[i] > TEXT('9'))
			return -1;
		Code = Code * 10 + (pDigits[i] - TEXT('0'));
	}

	int TableSize = 0;
	const PostalCityRange *pTable = GetPostalCityTable(&TableSize);
	int Low = 0;
	int High = TableSize - 1;

	while (Low <= High) {
		const int Middle = (Low + High) / 2;

		if (pTable[Middle].Last < Code)
			Low = Middle + 1;
		else if (pTable[Middle].First > Code)
			High = Middle - 1;
		else
			return pTable[Middle].City;
	}

	return -1;
}


const wchar_t *FindPostalCity(const TCHAR *pDigits)
{
	const int Index = FindPostalCityIndex(pDigits);

	return Index < 0 ? nullptr : GetPostalCityName(static_cast<unsigned short>(Index));
}

LRESULT CALLBACK PostalBoxSubclassProc(
	HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData)
{
	if (uMsg == WM_KEYDOWN && wParam == VK_BACK) {
		const int Id = ::GetDlgCtrlID(hWnd);

		if (::GetWindowTextLength(hWnd) == 0 && Id > IDC_OPTIONS_REGION_POSTAL_1) {
			const HWND hPrevious = ::GetDlgItem(::GetParent(hWnd), Id - 1);

			if (hPrevious != nullptr) {
				::SetWindowText(hPrevious, TEXT(""));
				::SetFocus(hPrevious);
				::SendMessage(hPrevious, EM_SETSEL, 0, -1);
			}
			return 0;
		}
	}

	return ::DefSubclassProc(hWnd, uMsg, wParam, lParam);
}

}


CRegionOptions::~CRegionOptions()
{
	Destroy();
}


bool CRegionOptions::ReadSettings(CSettings &Settings)
{
	int Value;

	if (Settings.Read(TEXT("LocationCode"), &Value)) {
		if (Value >= 0 && Value <= 0xFFF)
			SetLocationCode(static_cast<unsigned short>(Value));
	}
	Settings.Read(TEXT("KeepAlertVisible"), &m_fKeepAlertVisible);

	if (Settings.Read(TEXT("TextCoding"), &Value)) {
		if (Value >= static_cast<int>(TextCoding::Auto)
				&& Value <= static_cast<int>(TextCoding::Unicode))
			m_TextCoding = static_cast<TextCoding>(Value);
	}

	if (Settings.Read(TEXT("Region"), &Value)) {
		if (Value >= static_cast<int>(Region::Philippines)
				&& Value <= static_cast<int>(Region::Japan))
			m_Region = static_cast<Region>(Value);
	}

	return true;
}


bool CRegionOptions::WriteSettings(CSettings &Settings)
{
	Settings.Write(TEXT("LocationCode"), static_cast<int>(m_LocationCode));
	Settings.Write(TEXT("KeepAlertVisible"), m_fKeepAlertVisible);
	Settings.Write(TEXT("TextCoding"), static_cast<int>(m_TextCoding));
	Settings.Write(TEXT("Region"), static_cast<int>(m_Region));

	return true;
}


void CRegionOptions::UpdateAreaLabel(HWND hDlg)
{
	const HFONT hValueFont = GetOptionValueFont(hDlg);
	String Name;
	String Code;

	::SendDlgItemMessage(
		hDlg, IDC_OPTIONS_REGION_LOCATION, WM_SETFONT,
		reinterpret_cast<WPARAM>(hValueFont), TRUE);
	::SendDlgItemMessage(
		hDlg, IDC_OPTIONS_REGION_AREA, WM_SETFONT,
		reinterpret_cast<WPARAM>(hValueFont), TRUE);

		if (m_SelectedCode != 0) {
		const wchar_t *pName = AreaDisplayName(m_SelectedCode);
		TCHAR szCode[16];

		::_sntprintf_s(szCode, lengthof(szCode), _TRUNCATE, TEXT("%03X"), m_SelectedCode);
		if (pName != nullptr && *pName != 0)
			Name = pName;
		Code = szCode;
	} else {
		Name = GetUIString(IDS_UI_REGION_SHOWALL, TEXT("すべての警報を表示"));
	}

	::SetDlgItemText(hDlg, IDC_OPTIONS_REGION_LOCATION, Name.c_str());
	::SetDlgItemText(hDlg, IDC_OPTIONS_REGION_AREA, Code.c_str());
}


bool CRegionOptions::SetLocationCode(unsigned short Code)
{
	if (Code > 0xFFF)
		return false;
	m_LocationCode = Code;
	return true;
}


void CRegionOptions::SetRegion(Region Region)
{
	if (m_Region == Region)
		return;

	m_Region = Region;
	SetChanged();

	RefreshTextCodingCombo();
	RefreshRegionState();
	GetAppClass().JapanRegionOptions.RefreshRegionState();
}


void CRegionOptions::RefreshTextCodingCombo()
{
	const HWND hDlg = GetHandle();

	if (hDlg == nullptr)
		return;

	const bool fForced = m_Region == Region::Japan;

	DlgComboBox_SetCurSel(
		hDlg, IDC_OPTIONS_REGION_TEXTCODING,
		fForced ? static_cast<int>(TextCoding::Arib) : static_cast<int>(m_TextCoding));
	EnableDlgItem(hDlg, IDC_OPTIONS_REGION_TEXTCODING, !fForced);
}


void CRegionOptions::RefreshRegionState()
{
	const HWND hDlg = GetHandle();

	if (hDlg == nullptr)
		return;

	const bool fActive = m_Region == Region::Philippines;

	::SetDlgItemText(
		hDlg, IDC_OPTIONS_REGION_ACTIVE,
		fActive
			? GetUIString(IDS_UI_REGION_ACTIVE, TEXT("この地域は有効です。")).c_str()
			: GetUIString(
				IDS_UI_REGION_INACTIVE,
				GetUIStringCached(60747, TEXT("この地域は現在有効ではありません。「一般」ページの「対象地域」で切り替えます。"))).c_str());
}


bool CRegionOptions::Create(HWND hwndOwner)
{
	return CreateDialogWindow(
		hwndOwner,
		GetAppClass().GetResourceInstance(), MAKEINTRESOURCE(IDD_OPTIONS_REGION));
}


void CRegionOptions::BuildAreaTree(HWND hTree)
{
	int TableSize = 0;
	const EwbsAreaName *pTable = GetEwbsAreaNameTable(&TableSize);

	TreeView_DeleteAllItems(hTree);

	const HTREEITEM hRoot = InsertAreaItem(
		hTree, TVI_ROOT,
		GetUIString(IDS_UI_REGION_SHOWALL, TEXT("すべての警報を表示")), 0);

	HTREEITEM hZone = nullptr;
	HTREEITEM hRegion = nullptr;

	for (int i = 0; i < TableSize; i++) {
		const unsigned short Code = pTable[i].Code;

		if ((Code & AREA_CITY_MASK) == 0) {
			if ((Code & AREA_REGION_MASK) == 0) {
				hZone = InsertAreaItem(
					hTree, hRoot,
					FormatAreaLabel(
						Code,
						CountAreaCities(AREA_ZONE_MASK, Code)),
					Code);
				hRegion = nullptr;
			} else if (hZone != nullptr) {
				hRegion = InsertAreaItem(
					hTree, hZone,
					FormatAreaLabel(
						Code,
						CountAreaCities(AREA_ZONE_REGION_MASK, Code)),
					Code);
			}
		} else if (hRegion != nullptr) {
			InsertAreaItem(
				hTree, hRegion, FormatAreaLabel(Code, 0), Code);
		}
	}

	for (HTREEITEM hItem = TreeView_GetChild(hTree, hRoot);
			hItem != nullptr;
			hItem = TreeView_GetNextSibling(hTree, hItem)) {
		TreeView_Expand(hTree, hItem, TVE_EXPAND);
	}
	TreeView_Expand(hTree, hRoot, TVE_EXPAND);
}


HTREEITEM CRegionOptions::FindAreaItem(HWND hTree, HTREEITEM hItem, unsigned short Code) const
{
	while (hItem != nullptr) {
		TVITEM tvi = {};

		tvi.mask = TVIF_PARAM;
		tvi.hItem = hItem;
		if (TreeView_GetItem(hTree, &tvi) && tvi.lParam == Code)
			return hItem;

		const HTREEITEM hChild = TreeView_GetChild(hTree, hItem);
		if (hChild != nullptr) {
			const HTREEITEM hFound = FindAreaItem(hTree, hChild, Code);
			if (hFound != nullptr)
				return hFound;
		}
		hItem = TreeView_GetNextSibling(hTree, hItem);
	}
	return nullptr;
}


INT_PTR CRegionOptions::DlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
	switch (uMsg) {
	case WM_INITDIALOG:
		{
			::SetDlgItemText(
				hDlg, IDC_OPTIONS_REGION_GROUP,
				GetUIString(IDS_UI_REGION_GROUP, TEXT("緊急警報放送(&E)")).c_str());
			::SetDlgItemText(
				hDlg, IDC_OPTIONS_REGION_KEEPALERT,
				GetUIString(
					IDS_UI_REGION_KEEPALERT,
					GetUIStringCached(60924, TEXT("警報が続いている間は表示を保持する(&K)"))).c_str());
			::SetDlgItemText(
				hDlg, IDC_OPTIONS_REGION_HINT,
				GetUIString(
					IDS_UI_REGION_HINT,
					TEXT("警報は通知バーに表示されます。地域を選択しない場合は、")
					TEXT("すべての警報が表示され、自分の地域として示されるものはありません。")).c_str());
			::SetDlgItemText(
				hDlg, IDC_OPTIONS_REGION_TEXTCODING_LABEL,
				GetUIString(IDS_UI_REGION_TEXTCODING, TEXT("テキストの符号化(&T):")).c_str());

			// The readings are added in TextCoding enum order: the combo's selection index is the setting's value.
			DlgComboBox_AddString(
				hDlg, IDC_OPTIONS_REGION_TEXTCODING,
				GetUIString(IDS_UI_TEXTCODING_AUTO, TEXT("自動 (推奨)")).c_str());
			DlgComboBox_AddString(
				hDlg, IDC_OPTIONS_REGION_TEXTCODING,
				GetUIString(IDS_UI_TEXTCODING_ARIB, TEXT("ARIB (規格どおり)")).c_str());
			DlgComboBox_AddString(
				hDlg, IDC_OPTIONS_REGION_TEXTCODING,
				GetUIString(IDS_UI_TEXTCODING_UNICODE, TEXT("Unicode (UTF-8)")).c_str());
			RefreshTextCodingCombo();
			RefreshRegionState();

			DlgCheckBox_Check(hDlg, IDC_OPTIONS_REGION_KEEPALERT, m_fKeepAlertVisible);

			const HWND hTree = ::GetDlgItem(hDlg, IDC_OPTIONS_REGION_TREE);

			if (hTree != nullptr) {
				TreeView_SetExtendedStyle(hTree, TVS_EX_DOUBLEBUFFER, TVS_EX_DOUBLEBUFFER);
				BuildAreaTree(hTree);

				m_SelectedCode = m_LocationCode;
				HTREEITEM hSelect = FindAreaItem(hTree, TreeView_GetRoot(hTree), m_SelectedCode);
				if (hSelect == nullptr) {
					hSelect = TreeView_GetRoot(hTree);
					m_SelectedCode = 0;
				}
				TreeView_SelectItem(hTree, hSelect);
				TreeView_EnsureVisible(hTree, hSelect);
				UpdateAreaLabel(hDlg);
			}
		}
		return TRUE;

	case WM_NOTIFY:
		switch (reinterpret_cast<LPNMHDR>(lParam)->code) {
		case TVN_SELCHANGED:
			{
				// Read the item back: itemNew is not guaranteed to carry TVIF_PARAM.
				const LPNMTREEVIEW pnmtv = reinterpret_cast<LPNMTREEVIEW>(lParam);
				TVITEM tvi = {};

				tvi.mask = TVIF_PARAM;
				tvi.hItem = pnmtv->itemNew.hItem;
				if (tvi.hItem != nullptr && TreeView_GetItem(pnmtv->hdr.hwndFrom, &tvi)) {
					m_SelectedCode = static_cast<unsigned short>(tvi.lParam);
					UpdateAreaLabel(hDlg);
				}
			}
			return TRUE;

		case PSN_APPLY:
			m_LocationCode = m_SelectedCode;
			m_fKeepAlertVisible =
				DlgCheckBox_IsChecked(hDlg, IDC_OPTIONS_REGION_KEEPALERT);
			if (m_Region != Region::Japan) {
				const LRESULT Coding =
					DlgComboBox_GetCurSel(hDlg, IDC_OPTIONS_REGION_TEXTCODING);

				if (Coding >= static_cast<LRESULT>(TextCoding::Auto)
						&& Coding <= static_cast<LRESULT>(TextCoding::Unicode))
					m_TextCoding = static_cast<TextCoding>(Coding);
			}
			m_fChanged = true;
			return TRUE;
		}
		return FALSE;
	}

	return FALSE;
}


void CRegionOptions::RealizeStyle()
{
	CResizableDialog::RealizeStyle();

	if (m_hDlg != nullptr)
		UpdateAreaLabel(m_hDlg);
}




CJapanRegionOptions::~CJapanRegionOptions()
{
	Destroy();
}


bool CJapanRegionOptions::ReadSettings(CSettings &Settings)
{
	// Separate Japan* keys: the two pages must not overwrite each other's location.
	int Value;

	if (Settings.Read(TEXT("JapanLocationCode"), &Value)) {
		if (Value >= 0 && Value <= 0xFFF)
			SetLocationCode(static_cast<unsigned short>(Value));
	}

	if (Settings.Read(TEXT("JapanPrefectureCode"), &Value)) {
		if ((Value >= 1 && Value <= 50) || Value == 255)
			m_PrefectureCode = static_cast<unsigned char>(Value);
	}

	Settings.Read(TEXT("JapanPostalCode"), &m_PostalCode);

	return true;
}


bool CJapanRegionOptions::WriteSettings(CSettings &Settings)
{
	Settings.Write(TEXT("JapanLocationCode"), static_cast<int>(m_LocationCode));
	Settings.Write(TEXT("JapanPrefectureCode"), static_cast<int>(m_PrefectureCode));
	Settings.Write(TEXT("JapanPostalCode"), m_PostalCode.c_str());

	return true;
}


static const wchar_t *GetJapanAreaRowQualifier(const JapanRegionArea &Area)
{
	if (GetAppClass().GeneralOptions.GetLanguage() != CGeneralOptions::LANGUAGE_ENGLISH)
		return L"";
	if (Area.Code == 0x16B)
		return Area.Prefecture == 1 ? L" (east)" : L" (west)";
	if (Area.Code == 0xAAC && Area.Prefecture == 49)
		return L" (islands)";
	if (Area.Code == 0xD45 && Area.Prefecture == 50)
		return L" (islands)";
	return L"";
}


bool CJapanRegionOptions::Create(HWND hwndOwner)
{
	return CreateDialogWindow(
		hwndOwner,
		GetAppClass().GetResourceInstance(), MAKEINTRESOURCE(IDD_OPTIONS_REGION_JAPAN));
}


bool CJapanRegionOptions::SetLocationCode(unsigned short Code)
{
	if (Code > 0xFFF)
		return false;

	m_LocationCode = Code;

	// Where possible, keep the stored prefecture, else the first: Tokyo, Kagoshima, Hokkaido each have two rows per code.
	int TableSize = 0;
	const JapanRegionArea *pTable = GetJapanRegionAreaTable(&TableSize);
	unsigned char First = 255;
	bool fStoredIsCandidate = false;

	for (int i = 0; i < TableSize; i++) {
		if (pTable[i].Code != Code)
			continue;
		if (First == 255)
			First = pTable[i].Prefecture;
		if (pTable[i].Prefecture == m_PrefectureCode)
			fStoredIsCandidate = true;
	}

	if (Code == 0) {
		m_PrefectureCode = 255;
	} else if (First != 255 && !fStoredIsCandidate) {
		m_PrefectureCode = First;
	}

	return true;
}


void CJapanRegionOptions::UpdateAreaLabel(HWND hDlg)
{
	const HFONT hValueFont = GetOptionValueFont(hDlg);
	String Name;
	String Code;
	TCHAR szCode[16] = TEXT("");

	::SendDlgItemMessage(
		hDlg, IDC_OPTIONS_REGION_LOCATION, WM_SETFONT,
		reinterpret_cast<WPARAM>(hValueFont), TRUE);
	::SendDlgItemMessage(
		hDlg, IDC_OPTIONS_REGION_AREA, WM_SETFONT,
		reinterpret_cast<WPARAM>(hValueFont), TRUE);

	if (m_PostalPreview == 0) {
		Name = GetUIString(IDS_UI_REGION_UNKNOWN, TEXT("不明"));
	} else if (m_PostalPreview > 0) {
		const unsigned short AreaCode = static_cast<unsigned short>(m_PostalPreview);
		const wchar_t *pName = FindEwbsAreaName(AreaCode);

		if (pName != nullptr && *pName != 0)
			Name = pName;
		::_sntprintf_s(szCode, lengthof(szCode), _TRUNCATE, TEXT("%03X"), AreaCode);
		Code = szCode;
	} else if (m_SelectedRow != 0) {
		int TableSize = 0;
		const JapanRegionArea *pTable = GetJapanRegionAreaTable(&TableSize);
		const unsigned short AreaCode = (m_SelectedRow > 0 && m_SelectedRow <= TableSize)
			? pTable[m_SelectedRow - 1].Code : static_cast<unsigned short>(0);
		const wchar_t *pName = FindEwbsAreaName(AreaCode);

		::_sntprintf_s(szCode, lengthof(szCode), _TRUNCATE, TEXT("%03X"), AreaCode);
		if (pName != nullptr && *pName != 0) {
			Name = pName;
			Name += GetJapanAreaRowQualifier(pTable[m_SelectedRow - 1]);
		}
		Code = szCode;
	} else {
		Name = GetUIString(IDS_UI_REGION_SHOWALL, TEXT("すべての警報を表示"));
	}

	::SetDlgItemText(hDlg, IDC_OPTIONS_REGION_LOCATION, Name.c_str());
	::SetDlgItemText(hDlg, IDC_OPTIONS_REGION_AREA, Code.c_str());
}


void CJapanRegionOptions::UpdatePostalCity(HWND hDlg)
{
	const String Digits = GetPostalDigits(hDlg);
	String Text;

	if (static_cast<int>(Digits.size()) == POSTAL_DIGIT_COUNT) {
		const wchar_t *pCity = FindPostalCity(Digits.c_str());

		if (pCity != nullptr && *pCity != 0) {
			const bool fEnglish =
				GetAppClass().GeneralOptions.GetLanguage() == CGeneralOptions::LANGUAGE_ENGLISH;

			if (fEnglish) {
				const wchar_t *pEnglish = GetPostalCityNameEn(FindPostalCityIndex(Digits.c_str()));

				if (pEnglish != nullptr && *pEnglish != 0)
					pCity = pEnglish;
			}

			Text = TEXT("\u2192 ");
			Text += pCity;
		}
	}

	::SetDlgItemText(hDlg, IDC_OPTIONS_REGION_POSTAL_CITY, Text.c_str());
}

void CJapanRegionOptions::RefreshRegionState()
{
	const HWND hDlg = GetHandle();

	if (hDlg == nullptr)
		return;

	const bool fActive = GetAppClass().RegionOptions.GetRegion() == CRegionOptions::Region::Japan;

	::SetDlgItemText(
		hDlg, IDC_OPTIONS_REGION_ACTIVE,
		fActive
			? GetUIString(IDS_UI_REGION_ACTIVE, TEXT("この地域は有効です。")).c_str()
			: GetUIString(
				IDS_UI_REGION_INACTIVE,
				GetUIStringCached(60747, TEXT("この地域は現在有効ではありません。「一般」ページの「対象地域」で切り替えます。"))).c_str());
}

void CJapanRegionOptions::FillPostalBoxes(HWND hDlg)
{
	m_fPostalInitialising = true;

	for (int i = 0; i < POSTAL_DIGIT_COUNT; i++) {
		TCHAR szText[2] = { 0, 0 };

		if (i < static_cast<int>(m_PostalCode.size()))
			szText[0] = m_PostalCode[i];
		::SetDlgItemText(hDlg, IDC_OPTIONS_REGION_POSTAL_1 + i, szText);
	}

	m_fPostalInitialising = false;
}


String CJapanRegionOptions::GetPostalDigits(HWND hDlg) const
{
	String Digits;

	for (int i = 0; i < POSTAL_DIGIT_COUNT; i++) {
		TCHAR szText[4];

		if (::GetDlgItemText(hDlg, IDC_OPTIONS_REGION_POSTAL_1 + i, szText, lengthof(szText)) <= 0)
			break;
		Digits += szText[0];
	}

	return Digits;
}


void CJapanRegionOptions::OnPostalChanged(HWND hDlg, int Id)
{
	if (m_fPostalInitialising)
		return;

	if (IsPostalBox(Id) && Id < IDC_OPTIONS_REGION_POSTAL_7) {
		TCHAR szText[4];

		if (::GetDlgItemText(hDlg, Id, szText, lengthof(szText)) > 0) {
			const HWND hNext = ::GetDlgItem(hDlg, Id + 1);

			if (hNext != nullptr) {
				::SetFocus(hNext);
				::SendMessage(hNext, EM_SETSEL, 0, -1);
			}
		}
	}

	const String Digits = GetPostalDigits(hDlg);
	const int Count = static_cast<int>(Digits.size());

	UpdatePostalCity(hDlg);

	if (Count < 3) {
		m_PostalPreview = -1;
		UpdateAreaLabel(hDlg);
		return;
	}

	const unsigned short AreaCode = FindPostalPrefectureArea(Digits.c_str(), Count);

	if (Count < POSTAL_DIGIT_COUNT) {
		m_PostalPreview = AreaCode != 0 ? static_cast<int>(AreaCode) : -1;
		UpdateAreaLabel(hDlg);
		return;
	}

	if (AreaCode == 0) {
		m_PostalPreview = 0;
		UpdateAreaLabel(hDlg);
		return;
	}

	SelectPostalRow(hDlg, AreaCode);
}


void CJapanRegionOptions::SelectPostalRow(HWND hDlg, unsigned short AreaCode)
{
	int TableSize = 0;
	const JapanRegionArea *pTable = GetJapanRegionAreaTable(&TableSize);

	int Row = 0;

	for (int i = 0; i < TableSize; i++) {
		if (pTable[i].Code == AreaCode) {
			Row = i + 1;
			break;
		}
	}

	m_PostalPreview = -1;

	const unsigned short CurrentCode = (m_SelectedRow > 0 && m_SelectedRow <= TableSize)
		? pTable[m_SelectedRow - 1].Code : static_cast<unsigned short>(0);

	if (Row == 0 || CurrentCode == AreaCode) {
		UpdateAreaLabel(hDlg);
		return;
	}

	const HWND hTree = ::GetDlgItem(hDlg, IDC_OPTIONS_REGION_TREE);

	if (hTree != nullptr) {
		const HTREEITEM hItem = FindAreaItem(hTree, Row);

		if (hItem != nullptr) {
			TreeView_SelectItem(hTree, hItem);
			TreeView_EnsureVisible(hTree, hItem);
		}
	}

	UpdateAreaLabel(hDlg);
}


void CJapanRegionOptions::SelectRow(int Row)
{
	int TableSize = 0;
	const JapanRegionArea *pTable = GetJapanRegionAreaTable(&TableSize);

	if (Row <= 0 || Row > TableSize) {
		m_SelectedRow = 0;
		m_LocationCode = 0;
		m_PrefectureCode = 255;
		return;
	}

	m_SelectedRow = Row;
	m_LocationCode = pTable[Row - 1].Code;
	m_PrefectureCode = pTable[Row - 1].Prefecture;
}


void CJapanRegionOptions::BuildAreaTree(HWND hTree)
{
	int TableSize = 0;
	const JapanRegionArea *pTable = GetJapanRegionAreaTable(&TableSize);

	TreeView_DeleteAllItems(hTree);

	{
		const String Text = GetUIString(IDS_UI_REGION_SHOWALL, TEXT("すべての警報を表示"));
		TVINSERTSTRUCT tvis = {};

		tvis.hParent = TVI_ROOT;
		tvis.hInsertAfter = TVI_LAST;
		tvis.item.mask = TVIF_TEXT | TVIF_PARAM;
		tvis.item.pszText = const_cast<LPTSTR>(Text.c_str());
		tvis.item.lParam = 0;
		TreeView_InsertItem(hTree, &tvis);
	}

	for (int i = 0; i < TableSize; i++) {
		const wchar_t *pName = FindEwbsAreaName(pTable[i].Code);
		TCHAR szText[192];

		if (pName != nullptr && *pName != 0)
			swprintf_s(szText, TEXT("[%03X] - %s%s"), pTable[i].Code, pName,
			           GetJapanAreaRowQualifier(pTable[i]));
		else
			swprintf_s(szText, TEXT("[%03X]"), pTable[i].Code);

		TVINSERTSTRUCT tvis = {};

		tvis.hParent = TVI_ROOT;
		tvis.hInsertAfter = TVI_LAST;
		tvis.item.mask = TVIF_TEXT | TVIF_PARAM;
		tvis.item.pszText = szText;
		tvis.item.lParam = i + 1;
		TreeView_InsertItem(hTree, &tvis);
	}
}


HTREEITEM CJapanRegionOptions::FindAreaItem(HWND hTree, int Row) const
{
	HTREEITEM hItem = TreeView_GetRoot(hTree);

	while (hItem != nullptr) {
		TVITEM tvi = {};

		tvi.mask = TVIF_PARAM;
		tvi.hItem = hItem;
		if (TreeView_GetItem(hTree, &tvi) && static_cast<int>(tvi.lParam) == Row)
			return hItem;
		hItem = TreeView_GetNextSibling(hTree, hItem);
	}

	return nullptr;
}


INT_PTR CJapanRegionOptions::DlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
	switch (uMsg) {
	case WM_INITDIALOG:
		{
			::SetDlgItemText(
				hDlg, IDC_OPTIONS_REGION_GROUP,
				GetUIString(IDS_UI_REGION_GROUP, TEXT("緊急警報放送(&E)")).c_str());
			::SetDlgItemText(
				hDlg, IDC_OPTIONS_REGION_KEEPALERT,
				GetUIString(IDS_UI_REGION_KEEPALERT, TEXT("警報が続いている間は表示を保持する(&K)")).c_str());
			::SetDlgItemText(
				hDlg, IDC_OPTIONS_REGION_HINT,
				GetUIString(
					IDS_UI_REGION_HINT,
					TEXT("警報は通知バーに表示されます。")
					TEXT("地域を選択しない場合は、すべての警報が表示され、自分の地域として示されるものはありません。")).c_str());

			m_fKeepAlertAtOpen = GetAppClass().RegionOptions.GetKeepAlertVisible();
			DlgCheckBox_Check(
				hDlg, IDC_OPTIONS_REGION_KEEPALERT, m_fKeepAlertAtOpen);

			RefreshRegionState();

			// The postal boxes must stay consecutive: the code walks them by control id (Id + 1, Id - 1).
			for (int i = 0; i < POSTAL_DIGIT_COUNT; i++) {
				const HWND hBox = ::GetDlgItem(hDlg, IDC_OPTIONS_REGION_POSTAL_1 + i);

				if (hBox != nullptr) {
					::SendMessage(hBox, EM_SETLIMITTEXT, 1, 0);
					::SetWindowSubclass(
						hBox, PostalBoxSubclassProc,
						static_cast<UINT_PTR>(IDC_OPTIONS_REGION_POSTAL_1 + i), 0);
				}
			}
			m_PostalPreview = -1;
			FillPostalBoxes(hDlg);
			UpdatePostalCity(hDlg);

			const HWND hTree = ::GetDlgItem(hDlg, IDC_OPTIONS_REGION_TREE);

			if (hTree != nullptr) {
				TreeView_SetExtendedStyle(hTree, TVS_EX_DOUBLEBUFFER, TVS_EX_DOUBLEBUFFER);
				BuildAreaTree(hTree);

				int Row = 0;
				{
					int TableSize = 0;
					const JapanRegionArea *pTable = GetJapanRegionAreaTable(&TableSize);

					for (int i = 0; i < TableSize; i++) {
						if (pTable[i].Code == m_LocationCode
								&& pTable[i].Prefecture == m_PrefectureCode) {
							Row = i + 1;
							break;
						}
					}
				}

				HTREEITEM hSelect = FindAreaItem(hTree, Row);

				if (hSelect == nullptr) {
					hSelect = TreeView_GetRoot(hTree);
					Row = 0;
				}

				TreeView_SelectItem(hTree, hSelect);
				TreeView_EnsureVisible(hTree, hSelect);
				m_SelectedRow = Row;
				UpdateAreaLabel(hDlg);
			}
		}
		return TRUE;

	case WM_NOTIFY:
		switch (reinterpret_cast<LPNMHDR>(lParam)->code) {
		case TVN_SELCHANGED:
			{
				const LPNMTREEVIEW pnmtv = reinterpret_cast<LPNMTREEVIEW>(lParam);
				TVITEM tvi = {};

				tvi.mask = TVIF_PARAM;
				tvi.hItem = pnmtv->itemNew.hItem;
				if (tvi.hItem != nullptr && TreeView_GetItem(pnmtv->hdr.hwndFrom, &tvi)) {
					m_SelectedRow = static_cast<int>(tvi.lParam);
					m_PostalPreview = -1;
					UpdateAreaLabel(hDlg);
				}
			}
			return TRUE;

		case PSN_APPLY:
			SelectRow(m_SelectedRow);
			m_PostalCode = GetPostalDigits(hDlg);
			{
				const bool fKeepAlert =
					DlgCheckBox_IsChecked(hDlg, IDC_OPTIONS_REGION_KEEPALERT);

				if (fKeepAlert != m_fKeepAlertAtOpen)
					GetAppClass().RegionOptions.SetKeepAlertVisible(fKeepAlert);
			}
			m_fChanged = true;
			return TRUE;
		}
		return FALSE;

	case WM_COMMAND:
		if (HIWORD(wParam) == EN_CHANGE && !m_fPostalInitialising
				&& IsPostalBox(LOWORD(wParam))) {
			::PostMessageW(hDlg, WM_POSTAL_CHANGED, LOWORD(wParam), 0);
			return TRUE;
		}
		return FALSE;

	case WM_POSTAL_CHANGED:
		OnPostalChanged(hDlg, static_cast<int>(wParam));
		return TRUE;
	}

	return FALSE;
}


void CJapanRegionOptions::RealizeStyle()
{
	CResizableDialog::RealizeStyle();

	if (m_hDlg != nullptr)
		UpdateAreaLabel(m_hDlg);
}

}

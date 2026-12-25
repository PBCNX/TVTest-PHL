/*
  TVTest
  Copyright(c) 2008-2020 DBCTRADO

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
#include <htmlhelp.h>
#include <shlwapi.h>
#include "TVTest.h"
#include "Help.h"


namespace TVTest
{


CHtmlHelp::~CHtmlHelp()
{
	Finalize();
}


bool CHtmlHelp::Initialize()
{
	if (m_hLib != nullptr)
		return true;
	m_hLib = Util::LoadSystemLibrary(TEXT("hhctrl.ocx"));
	if (m_hLib == nullptr)
		return false;
	m_pHtmlHelp = reinterpret_cast<HtmlHelpFunc>(::GetProcAddress(
		m_hLib,
#ifndef UNICODE
		"HtmlHelpA"
#else
		"HtmlHelpW"
#endif
		));
	if (m_pHtmlHelp == nullptr) {
		::FreeLibrary(m_hLib);
		m_hLib = nullptr;
		return false;
	}
	(*m_pHtmlHelp)(nullptr, nullptr, HH_INITIALIZE, reinterpret_cast<DWORD_PTR>(&m_Cookie));
	::GetModuleFileName(nullptr, m_szFileName, lengthof(m_szFileName));
	::PathRenameExtension(m_szFileName, TEXT(".chm"));
	return true;
}


void CHtmlHelp::Finalize()
{
	if (m_hLib != nullptr) {
		(*m_pHtmlHelp)(nullptr, nullptr, HH_CLOSE_ALL, 0);
		(*m_pHtmlHelp)(nullptr, nullptr, HH_UNINITIALIZE, m_Cookie);
		::FreeLibrary(m_hLib);
		m_hLib = nullptr;
		m_pHtmlHelp = nullptr;
	}
}


bool CHtmlHelp::ShowIndex()
{
	if (!Initialize())
		return false;
	(*m_pHtmlHelp)(nullptr, m_szFileName, HH_DISPLAY_TOC, 0);
	return true;
}


bool CHtmlHelp::ShowContent(int ID)
{
	if (!Initialize())
		return false;
	(*m_pHtmlHelp)(nullptr, m_szFileName, HH_HELP_CONTEXT, ID);
	return true;
}


bool CHtmlHelp::PreTranslateMessage(MSG *pmsg)
{
	return m_pHtmlHelp != nullptr
		&& (*m_pHtmlHelp)(nullptr, nullptr, HH_PRETRANSLATEMESSAGE, reinterpret_cast<DWORD_PTR>(pmsg));
}



bool OpenURLInBrowser(LPCTSTR pszURL, HWND hwndOwner)
{
	SHELLEXECUTEINFO sei = {};
	sei.cbSize = sizeof(sei);
	sei.fMask = SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
	sei.hwnd = hwndOwner;
	sei.lpVerb = TEXT("open");
	sei.lpFile = pszURL;
	sei.nShow = SW_SHOWNORMAL;

	if (!::ShellExecuteEx(&sei))
		return false;
	return reinterpret_cast<INT_PTR>(sei.hInstApp) > 32;
}

static void CopyAddressToClipboard(HWND hwndOwner, LPCTSTR pszURL)
{
	if (!::OpenClipboard(hwndOwner))
		return;
	::EmptyClipboard();
	const size_t Length = ::_tcslen(pszURL) + 1;
	const HGLOBAL hMem = ::GlobalAlloc(GMEM_MOVEABLE, Length * sizeof(TCHAR));
	if (hMem != nullptr) {
		void *p = ::GlobalLock(hMem);
		if (p != nullptr) {
			::memcpy(p, pszURL, Length * sizeof(TCHAR));
			::GlobalUnlock(hMem);
			if (::SetClipboardData(CF_UNICODETEXT, hMem) != nullptr) {
				::CloseClipboard();
				return;
			}
		}
		::GlobalFree(hMem);
	}
	::CloseClipboard();
}

void ShowURLOpenError(HWND hwndOwner, LPCTSTR pszTitle, LPCTSTR pszURL)
{
	CopyAddressToClipboard(hwndOwner, pszURL);

	TCHAR szMessage[512];
	::_sntprintf_s(
		szMessage, lengthof(szMessage), _TRUNCATE,
		TEXT("Could not open the address in your browser.\n%s\n\nThe address is on the clipboard: paste it into your browser."),
		pszURL);
	::MessageBox(hwndOwner, szMessage, pszTitle, MB_OK | MB_ICONWARNING);
}


} // namespace TVTest

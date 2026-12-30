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
#include "TVTest.h"
#include "AppMain.h"
#include "AboutDialog.h"
#include "DialogUtil.h"
#include "Localization.h"
#include "TVTestVersion.h"
#include "LibISDB/LibISDB/LibISDBVersion.hpp"
#include "resource.h"
#include "Help.h"
#include "Common/DebugDef.h"


namespace TVTest
{


static constexpr size_t MAX_INFO_TEXT = 256;

static const TCHAR *const LINK_URL[] = {
	TEXT("https://github.com/DBCTRADO/TVTest"),
	TEXT("https://github.com/PBCNX/TVTest-PHL")
};

static String GetLinkText()
{
	String Text;

	for (const TCHAR *const pszURL : LINK_URL) {
		if (!Text.empty())
			Text += TEXT("\r\n");
		Text += pszURL;
	}

	return Text;
}

static constexpr WORD CMD_OPEN_LINK = 1;
static constexpr WORD CMD_COPY_LINK = 2;

static constexpr UINT_PTR TIMER_LINK_FEEDBACK = 1;
static constexpr UINT LINK_FEEDBACK_MS = 2500;

static void ShowLinkFeedback(HWND hDlg, const TCHAR *pszText)
{
	if (const HWND hwndLink = ::GetDlgItem(hDlg, IDC_ABOUT_LINK)) {
		::SetWindowText(hwndLink, pszText);
		::SetTimer(hDlg, TIMER_LINK_FEEDBACK, LINK_FEEDBACK_MS, nullptr);
	}
}

static int GetLinkIndex(HWND hwndLink, const DrawUtil::CFont &Font, const POINT &pt)
{
	int LineHeight = 0;

	if (const HDC hdc = ::GetDC(hwndLink)) {
		const HFONT hfontOld = DrawUtil::SelectObject(hdc, Font);
		SIZE size;
		if (::GetTextExtentPoint32(hdc, TEXT("Xg"), 2, &size))
			LineHeight = static_cast<int>(size.cy);
		::SelectObject(hdc, hfontOld);
		::ReleaseDC(hwndLink, hdc);
	}

	const int Count = static_cast<int>(lengthof(LINK_URL));

	if (pt.y < 0)
		return 0;
	if (LineHeight > 0) {
		const int Index = pt.y / LineHeight;
		if (Index < Count)
			return Index;
	}
	return Count - 1;
}

static HANDLE OpenLinkLog(TCHAR *pszPath, size_t PathLength)
{
	TCHAR szName[] = TEXT("TVTest-PHL.about-link.log");

	if (::GetModuleFileName(nullptr, pszPath, static_cast<DWORD>(PathLength)) != 0) {
		if (TCHAR *p = _tcsrchr(pszPath, _T('\\'))) {
			StringCopy(p + 1, szName, PathLength - static_cast<size_t>(p + 1 - pszPath));
			const HANDLE hFile = ::CreateFile(
				pszPath, FILE_APPEND_DATA, FILE_SHARE_READ, nullptr,
				OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (hFile != INVALID_HANDLE_VALUE)
				return hFile;
		}
	}

	if (::GetTempPath(static_cast<DWORD>(PathLength), pszPath) != 0) {
		const size_t Length = ::_tcslen(pszPath);
		if (Length + lengthof(szName) <= PathLength)
			StringCopy(pszPath + Length, szName, PathLength - Length);
		return ::CreateFile(
			pszPath, FILE_APPEND_DATA, FILE_SHARE_READ, nullptr,
			OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
	}

	return INVALID_HANDLE_VALUE;
}

static void LogLinkAttempt(
	HWND hDlg, int Index, LPCTSTR pszMethod, DWORD Result, bool fAccepted,
	bool fWasActive, bool fWasForeground)
{
	TCHAR szPath[MAX_PATH];
	const HANDLE hFile = OpenLinkLog(szPath, lengthof(szPath));
	if (hFile == INVALID_HANDLE_VALUE)
		return;

	SYSTEMTIME st;
	::GetLocalTime(&st);

	TCHAR szLine[1024];
	StringFormat(
		szLine,
		TEXT("{:04}-{:02}-{:02} {:02}:{:02}:{:02}  line {}  {}  {}={} {}"
			"  active={}  foreground={}\r\n"),
		st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond,
		Index, LINK_URL[Index], pszMethod, Result,
		fAccepted ? TEXT("accepted") : TEXT("REFUSED"),
		fWasActive ? TEXT("yes") : TEXT("no"),
		fWasForeground ? TEXT("yes") : TEXT("no"));

	char szUtf8[2048];
	const int Length = ::WideCharToMultiByte(
		CP_UTF8, 0, szLine, -1, szUtf8, static_cast<int>(lengthof(szUtf8)), nullptr, nullptr);
	if (Length > 1) {
		DWORD Written = 0;
		::WriteFile(hFile, szUtf8, static_cast<DWORD>(Length - 1), &Written, nullptr);
	}
	::CloseHandle(hFile);
}

// Shared opener in Help.cpp is plain ShellExecuteEx("open"): no PowerShell or cmd. A
// low-integrity-label folder makes Windows start the exe and browser with low rights, so no page loads.
static void OpenLink(HWND hDlg, int Index, bool fWasActive, bool fWasForeground)
{
	const bool fOpened = OpenURLInBrowser(LINK_URL[Index], hDlg);
	const DWORD Result = fOpened ? 0 : ::GetLastError();
	LogLinkAttempt(hDlg, Index, TEXT("ShellExecuteEx"), Result, fOpened, fWasActive, fWasForeground);

	if (!fOpened) {
		ShowLinkFeedback(
			hDlg, GetUIStringCached(IDS_UI_ABOUT_OPENFAILED, TEXT("アドレスを開けませんでした")));
		ShowURLOpenError(hDlg, TEXT("TVTest-PHL"), LINK_URL[Index]);
	}
}


CAboutDialog::~CAboutDialog()
{
	Destroy();
}


bool CAboutDialog::Show(HWND hwndOwner)
{
	return ShowDialog(
		hwndOwner, GetAppClass().GetResourceInstance(),
		MAKEINTRESOURCE(IDD_ABOUT)) == IDOK;
}


INT_PTR CAboutDialog::DlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
	static const struct {
		COLORREF Header1;
		COLORREF Header2;
		COLORREF HeaderText;
		COLORREF HeaderShadow;
		COLORREF Info1;
		COLORREF Info2;
		COLORREF InfoText;
		COLORREF LinkText;
	} Colors = {
		RGB(192, 213, 245), RGB(160, 192, 240),
		RGB(  0,   0,   0),
		RGB(200, 214, 255),
		RGB(224, 232, 255), RGB(240, 244, 255),
		RGB( 64,  64,  64),
		RGB(  0,   0, 255)
	};

	switch (uMsg) {
	case WM_INITDIALOG:
		{
			const HWND hwndHeader = ::GetDlgItem(hDlg, IDC_ABOUT_HEADER);
			const HWND hwndInfo = ::GetDlgItem(hDlg, IDC_ABOUT_INFO);
			const HWND hwndLogo = ::GetDlgItem(hDlg, IDC_ABOUT_LOGO);
			const HWND hwndLink = ::GetDlgItem(hDlg, IDC_ABOUT_LINK);

			const HDC hdc = ::GetDC(hDlg);
			const HFONT hfontOld = DrawUtil::SelectObject(hdc, m_Font);
			TCHAR szText[MAX_INFO_TEXT];

			StringCopy(
				szText,
				ABOUT_VERSION_TEXT
				TEXT(" (")
#ifdef _DEBUG
				TEXT("Debug")
#else
				TEXT("Release")
#endif
#ifdef VERSION_PLATFORM
				TEXT(" ") VERSION_PLATFORM
#endif
				TEXT(")"));
			::SetWindowText(hwndHeader, szText);
			RECT rcHeaderText = {0, 0, 0, 0};
			::DrawText(hdc, szText, -1, &rcHeaderText, DT_CALCRECT | DT_NOPREFIX);

			const size_t Length = StringFormat(
				szText,
				ABOUT_BASE_TEXT TEXT("\r\n")
				TEXT("LibISDB-PHL ") LIBISDB_PHL_VERSION_STRING TEXT(" (based on LibISDB ") LIBISDB_VERSION_STRING TEXT(")")
#ifdef LIBISDB_VERSION_HASH
				TEXT(" ") LIBISDB_VERSION_HASH
#endif
				TEXT("\r\n")
#ifdef _MSC_FULL_VER
				TEXT("Compiled with MSVC {}.{}.{}.{}\r\n"),
				_MSC_FULL_VER / 10000000, (_MSC_FULL_VER / 100000) % 100, _MSC_FULL_VER % 100000, _MSC_BUILD
#endif
				);
			::GetWindowText(hwndInfo, szText + Length, static_cast<int>(lengthof(szText) - Length));
			::SetWindowText(hwndInfo, szText);
			RECT rcText = {0, 0, 0, 0};
			::DrawText(hdc, szText, -1, &rcText, DT_CALCRECT | DT_NOPREFIX);
			DrawUtil::SelectObject(hdc, m_LinkFont);

			::SetWindowText(hwndLink, GetLinkText().c_str());
			::GetWindowText(hwndLink, szText, lengthof(szText));
			RECT rcLinkText = {0, 0, 0, 0};
			::DrawText(hdc, szText, -1, &rcLinkText, DT_CALCRECT | DT_NOPREFIX);

			::SelectObject(hdc, hfontOld);
			::ReleaseDC(hDlg, hdc);

			RECT rcHeader, rcInfo, rcLink, rcLogo;
			GetDlgItemRect(hDlg, IDC_ABOUT_HEADER, &rcHeader);
			GetDlgItemRect(hDlg, IDC_ABOUT_INFO, &rcInfo);
			GetDlgItemRect(hDlg, IDC_ABOUT_LINK, &rcLink);
			GetDlgItemRect(hDlg, IDC_ABOUT_LOGO, &rcLogo);

			const int Gap = rcInfo.top - rcHeader.bottom;
			const int HeaderHeight = rcHeader.bottom - rcHeader.top;
			const int TextPadding = m_StyleScaling.DipToPixels(12);
			const int Width = TextPadding + std::max(
				std::max(rcInfo.right - rcInfo.left, rcText.right),
				rcHeaderText.right);
			const int InfoTop = rcHeader.bottom + Gap;
			const int InfoHeight = std::max(rcText.bottom, rcInfo.bottom - rcInfo.top);
			const int LinkTop = InfoTop + InfoHeight + Gap;
			const int LinkHeight = std::max(rcLinkText.bottom, rcLink.bottom - rcLink.top);

			::SetWindowPos(
				hwndHeader, nullptr, rcHeader.left, rcHeader.top, Width, HeaderHeight,
				SWP_NOZORDER | SWP_NOACTIVATE);
			::SetWindowPos(
				hwndInfo, nullptr, rcInfo.left, InfoTop, Width, InfoHeight,
				SWP_NOZORDER | SWP_NOACTIVATE);
			::SetWindowPos(
				hwndLink, nullptr, rcLink.left, LinkTop, Width, LinkHeight,
				SWP_NOZORDER | SWP_NOACTIVATE);

			RECT rcClient;
			::GetClientRect(hDlg, &rcClient);
			const int XDiff = std::max(
				0, static_cast<int>(rcInfo.left + Width - rcClient.right));
			const int YDiff = std::max(
				0, static_cast<int>(LinkTop + LinkHeight + Gap - rcClient.bottom));
			if (XDiff != 0 || YDiff != 0) {
				RECT rcDialog;
				::GetWindowRect(hDlg, &rcDialog);
				::SetWindowPos(
					hDlg, nullptr, 0, 0,
					(rcDialog.right - rcDialog.left) + XDiff,
					(rcDialog.bottom - rcDialog.top) + YDiff,
					SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
				::GetClientRect(hDlg, &rcClient);
			}

			::SetWindowPos(
				hwndLogo, nullptr, 0, 0,
				rcLogo.right - rcLogo.left, rcClient.bottom,
				SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);

			::SetRect(&rcLogo, rcLogo.right - rcLogo.left, 0, 0, 0);
			if (!Util::OS::IsWindows8OrLater()
					&& m_AeroGlass.ApplyAeroGlass(hDlg, &rcLogo)) {
				m_fDrawLogo = true;
				m_LogoImage.LoadFromResource(
					GetAppClass().GetResourceInstance(),
					MAKEINTRESOURCE(IDB_LOGO32), TEXT("PNG"));
				::ShowWindow(hwndLogo, SW_HIDE);
			} else {
				const HBITMAP hbm = static_cast<HBITMAP>(
					::LoadImage(GetAppClass().GetResourceInstance(),
						MAKEINTRESOURCE(IDB_LOGO),
						IMAGE_BITMAP, 0, 0, LR_DEFAULTCOLOR));
				::SendMessage(
					hwndLogo, STM_SETIMAGE,
					IMAGE_BITMAP, reinterpret_cast<LPARAM>(hbm));
			}

			AdjustDialogPos(GetParent(hDlg), hDlg);
		}
		return TRUE;

	case WM_CTLCOLORSTATIC:
		if (reinterpret_cast<HWND>(lParam) == ::GetDlgItem(hDlg, IDC_ABOUT_LOGO))
			return reinterpret_cast<INT_PTR>(::GetStockObject(WHITE_BRUSH));
		if (reinterpret_cast<HWND>(lParam) == ::GetDlgItem(hDlg, IDC_ABOUT_HEADER)
				|| reinterpret_cast<HWND>(lParam) == ::GetDlgItem(hDlg, IDC_ABOUT_INFO)
				|| reinterpret_cast<HWND>(lParam) == ::GetDlgItem(hDlg, IDC_ABOUT_LINK))
			return reinterpret_cast<INT_PTR>(::GetStockObject(NULL_BRUSH));
		break;

	case WM_DRAWITEM:
		{
			LPDRAWITEMSTRUCT pdis = reinterpret_cast<LPDRAWITEMSTRUCT>(lParam);
			const int OldBkMode = ::SetBkMode(pdis->hDC, TRANSPARENT);
			const COLORREF OldTextColor = ::GetTextColor(pdis->hDC);;
			const HFONT hfontOld = static_cast<HFONT>(::GetCurrentObject(pdis->hDC, OBJ_FONT));
			TCHAR szText[MAX_INFO_TEXT];

			if (pdis->CtlID == IDC_ABOUT_HEADER) {
				DrawUtil::SelectObject(pdis->hDC, m_Font);
				::SetTextColor(pdis->hDC, Colors.HeaderText);
				::GetDlgItemText(hDlg, IDC_ABOUT_HEADER, szText, lengthof(szText));
				::DrawText(
					pdis->hDC, szText, -1, &pdis->rcItem,
					DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
			} else if (pdis->CtlID == IDC_ABOUT_INFO) {
				DrawUtil::SelectObject(pdis->hDC, m_Font);
				::SetTextColor(pdis->hDC, Colors.InfoText);
				::GetDlgItemText(hDlg, IDC_ABOUT_INFO, szText, lengthof(szText));
				::DrawText(pdis->hDC, szText, -1, &pdis->rcItem, DT_CENTER | DT_NOPREFIX);
			} else if (pdis->CtlID == IDC_ABOUT_LINK) {
				const HBRUSH hbrBack = ::CreateSolidBrush(Colors.Info2);
				if (hbrBack != nullptr) {
					::FillRect(pdis->hDC, &pdis->rcItem, hbrBack);
					::DeleteObject(hbrBack);
				}
				DrawUtil::SelectObject(pdis->hDC, m_LinkFont);
				::SetTextColor(pdis->hDC, Colors.LinkText);
				::GetDlgItemText(hDlg, IDC_ABOUT_LINK, szText, lengthof(szText));
				::DrawText(pdis->hDC, szText, -1, &pdis->rcItem, DT_CENTER | DT_NOPREFIX);
			}

			::SelectObject(pdis->hDC, hfontOld);
			::SetTextColor(pdis->hDC, OldTextColor);
			::SetBkMode(pdis->hDC, OldBkMode);
		}
		return TRUE;

	case WM_CONTEXTMENU:
		{
			const HWND hwndLink = ::GetDlgItem(hDlg, IDC_ABOUT_LINK);
			if (reinterpret_cast<HWND>(wParam) != hwndLink)
				break;

			POINT pt;
			if (lParam == -1) {
				RECT rc;
				::GetWindowRect(hwndLink, &rc);
				pt.x = (rc.left + rc.right) / 2;
				pt.y = (rc.top + rc.bottom) / 2;
			} else {
				pt.x = GET_X_LPARAM(lParam);
				pt.y = GET_Y_LPARAM(lParam);
			}

			POINT ptClient = pt;
			::ScreenToClient(hwndLink, &ptClient);
			RECT rcLink;
			::GetClientRect(hwndLink, &rcLink);
			::InflateRect(&rcLink, 8, 8);
			if (!::PtInRect(&rcLink, ptClient))
				break;

			const int Index = GetLinkIndex(hwndLink, m_LinkFont, ptClient);

			const HMENU hmenu = ::CreatePopupMenu();
			if (hmenu == nullptr)
				break;
			::AppendMenu(hmenu, MF_STRING | MF_GRAYED, 0, LINK_URL[Index]);
			::AppendMenu(hmenu, MF_SEPARATOR, 0, nullptr);
			::AppendMenu(
				hmenu, MF_STRING, CMD_OPEN_LINK,
				GetUIStringCached(IDS_UI_ABOUT_OPENLINK, TEXT("リンクを開く")));
			::AppendMenu(
				hmenu, MF_STRING, CMD_COPY_LINK,
				GetUIStringCached(IDS_UI_ABOUT_COPYLINK, TEXT("アドレスをコピー")));
			::SetMenuDefaultItem(hmenu, CMD_OPEN_LINK, FALSE);

			::SetForegroundWindow(hDlg);
			const int Cmd = static_cast<int>(::TrackPopupMenu(
				hmenu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY,
				pt.x, pt.y, 0, hDlg, nullptr));
			::DestroyMenu(hmenu);

			if (Cmd == CMD_OPEN_LINK) {
				OpenLink(hDlg, Index, true, true);
			} else if (Cmd == CMD_COPY_LINK) {
				CopyTextToClipboard(hDlg, LINK_URL[Index]);
			}
		}
		return TRUE;

	case WM_COMMAND:
		switch (LOWORD(wParam)) {
		case IDC_ABOUT_LINK:
			if (HIWORD(wParam) == STN_CLICKED) {
				const HWND hwndLink = ::GetDlgItem(hDlg, IDC_ABOUT_LINK);
				POINT pt;
				::GetCursorPos(&pt);
				::ScreenToClient(hwndLink, &pt);
				const int Index = GetLinkIndex(hwndLink, m_LinkFont, pt);

				const bool fWasActive = ::GetActiveWindow() == hDlg;
				const bool fWasForeground = ::GetForegroundWindow() == hDlg;
				OpenLink(hDlg, Index, fWasActive, fWasForeground);
			}
			return TRUE;

		case IDOK:
		case IDCANCEL:
			::EndDialog(hDlg, LOWORD(wParam));
			return TRUE;
		}
		break;

	case WM_TIMER:
		if (wParam == TIMER_LINK_FEEDBACK) {
			::KillTimer(hDlg, TIMER_LINK_FEEDBACK);
			if (const HWND hwndLink = ::GetDlgItem(hDlg, IDC_ABOUT_LINK))
				::SetWindowText(hwndLink, GetLinkText().c_str());
			return TRUE;
		}
		break;

	case WM_PAINT:
		{
			PAINTSTRUCT ps;
			RECT rcClient, rcLogo, rcHeader;

			::BeginPaint(hDlg, &ps);
			GetDlgItemRect(hDlg, IDC_ABOUT_LOGO, &rcLogo);
			GetDlgItemRect(hDlg, IDC_ABOUT_HEADER, &rcHeader);
			::GetClientRect(hDlg, &rcClient);
			rcClient.left = rcLogo.right;

			if (m_fDrawLogo) {
				Graphics::CCanvas Canvas(ps.hdc);

				Canvas.Clear(0, 0, 0, 0);
				Canvas.DrawImage(
					&m_LogoImage,
					(rcLogo.right - m_LogoImage.GetWidth()) / 2,
					(rcLogo.bottom - m_LogoImage.GetHeight()) / 2);
				RECT rc = rcClient;
				rc.bottom = rcHeader.bottom;
				Canvas.FillGradient(
					Colors.Header1, Colors.Header2, rc,
					Graphics::GradientDirection::Vert);
				rc.top = rc.bottom;
				rc.bottom = rc.top + 8;
				Canvas.FillGradient(
					Colors.HeaderShadow, Colors.Info1, rc,
					Graphics::GradientDirection::Vert);
				rc.top = rc.bottom;
				rc.bottom = rcClient.bottom;
				Canvas.FillGradient(
					Colors.Info1, Colors.Info2, rc,
					Graphics::GradientDirection::Vert);
			} else {
				RECT rc = rcClient;
				rc.bottom = rcHeader.bottom;
				DrawUtil::FillGradient(
					ps.hdc, &rc, Colors.Header1, Colors.Header2,
					DrawUtil::FillDirection::Vert);
				rc.top = rc.bottom;
				rc.bottom = rc.top + 8;
				DrawUtil::FillGradient(
					ps.hdc, &rc, Colors.HeaderShadow, Colors.Info1,
					DrawUtil::FillDirection::Vert);
				rc.top = rc.bottom;
				rc.bottom = rcClient.bottom;
				DrawUtil::FillGradient(
					ps.hdc, &rc, Colors.Info1, Colors.Info2,
					DrawUtil::FillDirection::Vert);
			}

			::EndPaint(hDlg, &ps);
		}
		return TRUE;

	case WM_SETCURSOR:
		if (reinterpret_cast<HWND>(wParam) == ::GetDlgItem(hDlg, IDC_ABOUT_LINK)) {
			::SetCursor(GetAppClass().UICore.GetLinkCursor());
			::SetWindowLongPtr(hDlg, DWLP_MSGRESULT, TRUE);
			return TRUE;
		}
		break;

	case WM_DESTROY:
		{
			const HBITMAP hbm = reinterpret_cast<HBITMAP>(
				::SendDlgItemMessage(
					hDlg, IDC_ABOUT_LOGO,
					STM_SETIMAGE, IMAGE_BITMAP, reinterpret_cast<LPARAM>(nullptr)));

			if (hbm != nullptr) {
				::DeleteObject(hbm);
			} else {
				m_LogoImage.Free();
			}

			m_Font.Destroy();
			m_LinkFont.Destroy();
		}
		return TRUE;
	}

	return FALSE;
}


void CAboutDialog::ApplyStyle()
{
	CBasicDialog::ApplyStyle();

	if (m_hDlg != nullptr) {
		Style::Font Font;
		GetSystemFont(DrawUtil::FontType::Message, &Font);
		CreateDrawFont(Font, &m_Font);
		LOGFONT lf;
		m_Font.GetLogFont(&lf);
		lf.lfUnderline = 1;
		m_LinkFont.Create(&lf);
	}
}


} // namespace TVTest

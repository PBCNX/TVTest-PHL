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
#include "NotificationBar.h"
#include "DrawUtil.h"
#include "Common/DebugDef.h"


namespace TVTest
{

namespace
{

const LPCTSTR NOTIFICATION_BAR_WINDOW_CLASS = APP_NAME TEXT(" Notification Bar");

}




HINSTANCE CNotificationBar::m_hinst = nullptr;


bool CNotificationBar::Initialize(HINSTANCE hinst)
{
	if (m_hinst == nullptr) {
		WNDCLASS wc;

		wc.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
		wc.lpfnWndProc = WndProc;
		wc.cbClsExtra = 0;
		wc.cbWndExtra = 0;
		wc.hInstance = hinst;
		wc.hIcon = nullptr;
		wc.hCursor = nullptr;
		wc.hbrBackground = nullptr;
		wc.lpszMenuName = nullptr;
		wc.lpszClassName = NOTIFICATION_BAR_WINDOW_CLASS;
		if (RegisterClass(&wc) == 0)
			return false;
		m_hinst = hinst;
	}
	return true;
}


CNotificationBar::CNotificationBar()
{
	GetSystemFont(DrawUtil::FontType::Message, &m_StyleFont);
	m_StyleFont.LogFont.lfHeight = ::MulDiv(m_StyleFont.LogFont.lfHeight, 12, 10);
	m_StyleFont.Size.Value = ::MulDiv(m_StyleFont.Size.Value, 12, 10);
}


bool CNotificationBar::Create(HWND hwndParent, DWORD Style, DWORD ExStyle, int ID)
{
	return CreateBasicWindow(
		hwndParent, Style, ExStyle, ID,
		NOTIFICATION_BAR_WINDOW_CLASS, nullptr, m_hinst);
}


void CNotificationBar::SetStyle(const Style::CStyleManager *pStyleManager)
{
	m_Style.SetStyle(pStyleManager);
}


void CNotificationBar::NormalizeStyle(
	const Style::CStyleManager *pStyleManager,
	const Style::CStyleScaling *pStyleScaling)
{
	m_Style.NormalizeStyle(pStyleManager, pStyleScaling);
}


void CNotificationBar::SetTheme(const Theme::CThemeManager *pThemeManager)
{
	pThemeManager->GetBackgroundStyle(Theme::CThemeManager::STYLE_NOTIFICATIONBAR, &m_BackStyle);

	m_TextColor[static_cast<int>(MessageType::Info)] =
		pThemeManager->GetColor(CColorScheme::COLOR_NOTIFICATIONBARTEXT);
	m_TextColor[static_cast<int>(MessageType::Warning)] =
		pThemeManager->GetColor(CColorScheme::COLOR_NOTIFICATIONBARWARNINGTEXT);
	m_TextColor[static_cast<int>(MessageType::Error)] =
		pThemeManager->GetColor(CColorScheme::COLOR_NOTIFICATIONBARERRORTEXT);

	if (m_hwnd != nullptr)
		Invalidate();
}


bool CNotificationBar::Show(LPCTSTR pszText, MessageType Type, DWORD Timeout, bool fSkippable, bool fLarge)
{
	if (m_hwnd == nullptr || pszText == nullptr)
		return false;

	MessageInfo Info;
	Info.Text = pszText;
	Info.Type = Type;
	Info.Timeout = Timeout;
	Info.fSkippable = fSkippable;
	Info.fLarge = fLarge;
	m_MessageQueue.push_back(Info);

	EndTimer(TIMER_ID_SHOWANIMATION);
	EndTimer(TIMER_ID_FADEANIMATION);

	if (!GetVisible()) {
		while (m_MessageQueue.size() > 1)
			m_MessageQueue.pop_front();
	}

	UpdateBarHeight();

	RECT rc;
	GetBarPosition(&rc);

	if (!GetVisible()) {
		::BringWindowToTop(m_hwnd);
		if (m_fAnimate)
			GetAnimatedBarPosition(&rc, 0, SHOW_ANIMATION_COUNT);
		SetPosition(&rc);
		SetVisible(true);
		Update();
		if (m_fAnimate) {
			m_TimerCount = 0;
			BeginTimer(TIMER_ID_SHOWANIMATION, SHOW_ANIMATION_INTERVAL);
		} else if (Timeout != 0) {
			BeginTimer(TIMER_ID_HIDE, Timeout);
		}
	} else {
		if (m_MessageQueue.size() > 1) {
			auto itr = m_MessageQueue.begin() + (m_MessageQueue.size() - 2);
			if (itr->fSkippable) {
				m_MessageQueue.erase(itr);
				if (m_MessageQueue.size() == 1)
					EndTimer(TIMER_ID_HIDE);
			}
		}
		// Timeout 0 (persistent) is a base, not a block: a newer transient takes the front; the hide timer's pop restores it.
		if (m_MessageQueue.size() > 1 && m_MessageQueue.front().Timeout == 0
				&& m_MessageQueue.back().Timeout != 0) {
			std::swap(m_MessageQueue.front(), m_MessageQueue.back());
			if (UpdateBarHeight())
				GetBarPosition(&rc);
		}
		SetPosition(&rc);
		Redraw();
		Timeout = m_MessageQueue.front().Timeout;
		if (Timeout != 0 && !IsTimerEnabled(TIMER_ID_HIDE))
			BeginTimer(TIMER_ID_HIDE, Timeout);
	}

	NotifyParentLayout();
	return true;
}


bool CNotificationBar::HideImmediately()
{
	if (m_hwnd == nullptr)
		return false;

	EndAllTimers();
	SetVisible(false);
	// Clear now: the hidden window cannot fade, and the next Show() must not queue behind a ghost.
	m_MessageQueue.clear();
	UpdateBarHeight();
	Redraw();

	NotifyParentLayout();
	return true;
}


bool CNotificationBar::Hide()
{
	if (m_hwnd == nullptr)
		return false;

	EndAllTimers();

	if (m_fAnimate) {
		RECT rc;

		GetAnimatedBarPosition(&rc, FADE_ANIMATION_COUNT - 1, FADE_ANIMATION_COUNT);
		SetPosition(&rc);
		Redraw();
		m_TimerCount = 0;
		if (BeginTimer(TIMER_ID_FADEANIMATION, FADE_ANIMATION_INTERVAL))
			return true;
	}

	SetVisible(false);
	m_MessageQueue.clear();
	UpdateBarHeight();
	NotifyParentLayout();

	return true;
}


void CNotificationBar::Relayout()
{
	if (m_hwnd == nullptr)
		return;

	RECT rc;
	GetBarPosition(&rc);
	SetPosition(&rc);
	NotifyParentLayout();
}


void CNotificationBar::NotifyParentLayout()
{
	if (m_hwnd != nullptr) {
		const HWND hwndParent = ::GetParent(m_hwnd);
		if (hwndParent != nullptr)
			::PostMessage(hwndParent, WM_APP_NOTIFICATIONBARCHANGED, 0, 0);
	}
}


bool CNotificationBar::SetFont(const Style::Font &Font)
{
	m_StyleFont = Font;
	if (m_hwnd != nullptr)
		ApplyStyle();
	return true;
}


void CNotificationBar::CalcBarHeight()
{
	const int FontHeight = Style::GetFontHeight(
		m_hwnd, GetCurrentFont().GetHandle(), m_Style.TextExtraHeight);
	const int IconHeight = m_Style.IconSize.Height + m_Style.IconMargin.Vert();
	const int TextHeight = FontHeight + m_Style.TextMargin.Vert();

	m_BarHeight = std::max(IconHeight, TextHeight) + m_Style.Padding.Vert();
}


bool CNotificationBar::UpdateBarHeight()
{
	const int OldHeight = m_BarHeight;

	CalcBarHeight();

	return m_BarHeight != OldHeight;
}


const DrawUtil::CFont &CNotificationBar::GetCurrentFont() const
{
	if (!m_MessageQueue.empty() && m_MessageQueue.front().fLarge && m_LargeFont.IsCreated())
		return m_LargeFont;

	return m_Font;
}


void CNotificationBar::GetBarPosition(RECT *pRect) const
{
	::GetClientRect(::GetParent(m_hwnd), pRect);
	pRect->bottom = m_BarHeight;
}


void CNotificationBar::GetAnimatedBarPosition(RECT *pRect, int Frame, int NumFrames) const
{
	GetBarPosition(pRect);
	pRect->bottom = (Frame + 1) * m_BarHeight / NumFrames;
}


void CNotificationBar::SetHideTimer()
{
	if (!m_MessageQueue.empty()) {
		const DWORD Timeout = m_MessageQueue.front().Timeout;
		if (Timeout != 0)
			BeginTimer(TIMER_ID_HIDE, Timeout);
		else
			EndTimer(TIMER_ID_HIDE);
	}
}


LRESULT CNotificationBar::OnMessage(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
	switch (uMsg) {
	case WM_CREATE:
		{
			InitializeUI();

			InitializeTimer(hwnd);
			m_TimerCount = 0;
		}
		return 0;

	case WM_PAINT:
		{
			PAINTSTRUCT ps;
			RECT rc;

			::BeginPaint(hwnd, &ps);

			::GetClientRect(hwnd, &rc);

			{
				Theme::CThemeDraw ThemeDraw(BeginThemeDraw(ps.hdc));
				ThemeDraw.Draw(m_BackStyle, rc);
			}

			if (!m_MessageQueue.empty()) {
				const MessageInfo &Info = m_MessageQueue.front();

				Style::Subtract(&rc, m_Style.Padding);
				if (rc.left < rc.right) {
					const int TypeIndex = static_cast<int>(Info.Type);
					const bool fDrawIcon =
						TypeIndex >= 0 && TypeIndex < lengthof(m_Icons) && m_Icons[TypeIndex] != nullptr;
					const bool fMirrorIcon = fDrawIcon && Info.fLarge;
					const int IconTop = rc.top + m_Style.IconMargin.Top
						+ ((rc.bottom - rc.top) - m_Style.IconMargin.Vert() - m_Style.IconSize.Height) / 2;
					const int IconSpace = m_Style.IconMargin.Left + m_Style.IconSize.Width
						+ m_Style.IconMargin.Right;
					int RightSpace = 0;

					if (fDrawIcon) {
						rc.left += m_Style.IconMargin.Left;
						::DrawIconEx(
							ps.hdc,
							rc.left, IconTop,
							m_Icons[TypeIndex],
							m_Style.IconSize.Width, m_Style.IconSize.Height,
							0, nullptr, DI_NORMAL);
						rc.left += m_Style.IconSize.Width + m_Style.IconMargin.Right;

						if (fMirrorIcon) {
							const int RightIconLeft =
								rc.right - m_Style.IconMargin.Right - m_Style.IconSize.Width;

							::DrawIconEx(
								ps.hdc,
								RightIconLeft, IconTop,
								m_Icons[TypeIndex],
								m_Style.IconSize.Width, m_Style.IconSize.Height,
								0, nullptr, DI_NORMAL);
							RightSpace = IconSpace;
						}
					}
					Style::Subtract(&rc, m_Style.TextMargin);

					UINT Format = DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS;
					if (Info.fLarge) {
						Format |= DT_CENTER;
						rc.right -= RightSpace;
						if (rc.right < rc.left)
							rc.right = rc.left;
					} else {
						Format |= DT_LEFT;
					}

					DrawUtil::DrawText(
						ps.hdc, Info.Text.c_str(), rc,
						Format,
						&GetCurrentFont(), m_TextColor[TypeIndex]);
				}
			}

			::EndPaint(hwnd, &ps);
		}
		return 0;

	case WM_TIMER:
		switch (wParam) {
		case TIMER_ID_SHOWANIMATION:
			{
				RECT rc;

				GetAnimatedBarPosition(&rc, m_TimerCount + 1, SHOW_ANIMATION_COUNT);
				SetPosition(&rc);
				Update();
				if (m_TimerCount < SHOW_ANIMATION_COUNT - 2) {
					m_TimerCount++;
				} else {
					EndTimer(TIMER_ID_SHOWANIMATION);
					m_TimerCount = 0;
					SetHideTimer();
				}
			}
			break;

		case TIMER_ID_FADEANIMATION:
			if (m_TimerCount < FADE_ANIMATION_COUNT - 1) {
				RECT rc;

				GetAnimatedBarPosition(
					&rc, FADE_ANIMATION_COUNT - 2 - m_TimerCount, FADE_ANIMATION_COUNT);
				SetPosition(&rc);
				Update();
				m_TimerCount++;
			} else {
				SetVisible(false);
				EndTimer(TIMER_ID_FADEANIMATION);
				m_TimerCount = 0;
				m_MessageQueue.clear();
				UpdateBarHeight();
				NotifyParentLayout();
			}
			break;

		case TIMER_ID_HIDE:
			if (!m_MessageQueue.empty())
				m_MessageQueue.pop_front();
			if (m_MessageQueue.empty()) {
				Hide();
			} else {
				if (UpdateBarHeight()) {
					RECT rc;

					GetBarPosition(&rc);
					SetPosition(&rc);
					NotifyParentLayout();
				}
				Redraw();
				SetHideTimer();
			}
			break;
		}
		return 0;

	case WM_LBUTTONDOWN:
	case WM_LBUTTONUP:
	case WM_LBUTTONDBLCLK:
	case WM_RBUTTONDOWN:
	case WM_RBUTTONUP:
	case WM_RBUTTONDBLCLK:
	case WM_MBUTTONDOWN:
	case WM_MBUTTONUP:
	case WM_MBUTTONDBLCLK:
	case WM_MOUSEMOVE:
		{
			POINT pt = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
			const HWND hwndParent = ::GetParent(hwnd);

			::MapWindowPoints(hwnd, hwndParent, &pt, 1);
			return ::SendMessage(hwndParent, uMsg, wParam, MAKELPARAM(pt.x, pt.y));
		}

	case WM_NCHITTEST:
		return HTTRANSPARENT;
	}

	return CCustomWindow::OnMessage(hwnd, uMsg, wParam, lParam);
}


void CNotificationBar::ApplyStyle()
{
	if (m_hwnd == nullptr)
		return;

	CreateDrawFont(m_StyleFont, &m_Font);

	{
		const int Scale = m_Style.EwbsFontScale.Value > 0 ? m_Style.EwbsFontScale.Value : 100;

		m_LargeStyleFont = m_StyleFont;
		m_LargeStyleFont.LogFont.lfHeight =
			::MulDiv(m_LargeStyleFont.LogFont.lfHeight, Scale, 100);
		m_LargeStyleFont.Size.Value = ::MulDiv(m_LargeStyleFont.Size.Value, Scale, 100);
		CreateDrawFont(m_LargeStyleFont, &m_LargeFont);
	}

	/*
	m_Icons[static_cast<int>(MessageType::Info)].Attach(
		LoadSystemIcon(IDI_INFORMATION, m_Style.IconSize.Width, m_Style.IconSize.Height));
	*/
	m_Icons[static_cast<int>(MessageType::Warning)].Attach(
		LoadSystemIcon(IDI_WARNING, m_Style.IconSize.Width, m_Style.IconSize.Height));
	m_Icons[static_cast<int>(MessageType::Error)].Attach(
		LoadSystemIcon(IDI_ERROR, m_Style.IconSize.Width, m_Style.IconSize.Height));

	CalcBarHeight();
}




void CNotificationBar::NotificationBarStyle::SetStyle(const Style::CStyleManager *pStyleManager)
{
	*this = NotificationBarStyle();
	pStyleManager->Get(TEXT("notification-bar.padding"), &Padding);
	pStyleManager->Get(TEXT("notification-bar.icon"), &IconSize);
	pStyleManager->Get(TEXT("notification-bar.icon.margin"), &IconMargin);
	pStyleManager->Get(TEXT("notification-bar.text.margin"), &TextMargin);
	pStyleManager->Get(TEXT("notification-bar.text.extra-height"), &TextExtraHeight);
	pStyleManager->Get(TEXT("notification-bar.ewbs.font-scale"), &EwbsFontScale);
}


void CNotificationBar::NotificationBarStyle::NormalizeStyle(
	const Style::CStyleManager *pStyleManager,
	const Style::CStyleScaling *pStyleScaling)
{
	pStyleScaling->ToPixels(&Padding);
	pStyleScaling->ToPixels(&IconSize);
	pStyleScaling->ToPixels(&IconMargin);
	pStyleScaling->ToPixels(&TextMargin);
	pStyleScaling->ToPixels(&TextExtraHeight);
}


} // namespace TVTest

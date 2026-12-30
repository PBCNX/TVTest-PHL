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
#include "Localization.h"
#include "GeneralOptions.h"
#include "DriverManager.h"
#include "DialogUtil.h"
#include "MessageDialog.h"
#include "resource.h"
#include "Common/DebugDef.h"


namespace TVTest
{


CGeneralOptions::~CGeneralOptions()
{
	Destroy();
}


bool CGeneralOptions::Apply(DWORD Flags)
{
	CAppMain &App = GetAppClass();

	if ((Flags & UPDATE_RESIDENT) != 0) {
		App.UICore.SetResident(m_fResident);
	}

	if ((Flags & UPDATE_1SEGFALLBACK) != 0) {
		LibISDB::TSPacketParserFilter *pPacketParser =
			App.CoreEngine.GetFilter<LibISDB::TSPacketParserFilter>();
		if (pPacketParser != nullptr)
			pPacketParser->SetGenerate1SegPAT(m_fEnable1SegFallback);
	}

	return true;
}


bool CGeneralOptions::ReadSettings(CSettings &Settings)
{
	int Value;

	TCHAR szDirectory[MAX_PATH];
	if (Settings.Read(TEXT("DriverDirectory"), szDirectory, lengthof(szDirectory))
			&& szDirectory[0] != '\0') {
		m_BonDriverDirectory = szDirectory;
		GetAppClass().CoreEngine.SetDriverDirectory(szDirectory);
	}

	if (Settings.Read(TEXT("DefaultDriverType"), &Value)
			&& CheckEnumRange(static_cast<DefaultDriverType>(Value)))
		m_DefaultDriverType = static_cast<DefaultDriverType>(Value);
	Settings.Read(TEXT("DefaultDriver"), &m_DefaultBonDriverName);
	Settings.Read(TEXT("Driver"), &m_LastBonDriverName);

	Settings.Read(TEXT("Resident"), &m_fResident);
	Settings.Read(TEXT("KeepSingleTask"), &m_fKeepSingleTask);

	int NewLanguage = m_Language;
	if (Settings.Read(TEXT("Language"), &NewLanguage)) {
		if (NewLanguage >= LANGUAGE_JAPANESE && NewLanguage <= LANGUAGE_ENGLISH)
			m_Language = static_cast<Language>(NewLanguage);
	}

	Settings.Read(TEXT("StandaloneProgramGuide"), &m_fStandaloneProgramGuide);
	Settings.Read(TEXT("Enable1SegFallback"), &m_fEnable1SegFallback);
	Settings.Read(TEXT("NoScreenSaver"), &m_fNoScreenSaver);
	Settings.Read(TEXT("NoMonitorLowPower"), &m_fNoMonitorLowPower);
	Settings.Read(TEXT("NoMonitorLowPowerActiveOnly"), &m_fNoMonitorLowPowerActiveOnly);

	return true;
}


bool CGeneralOptions::WriteSettings(CSettings &Settings)
{
	Settings.Write(TEXT("DriverDirectory"), m_BonDriverDirectory);
	Settings.Write(TEXT("DefaultDriverType"), static_cast<int>(m_DefaultDriverType));
	Settings.Write(TEXT("DefaultDriver"), m_DefaultBonDriverName);
	// Before a driver is opened in this run (first run after Initial Settings) the
	// chosen driver is already the last used one.
	const TCHAR *pszDriver = GetAppClass().CoreEngine.GetDriverFileName();
	if (IsStringEmpty(pszDriver))
		pszDriver = m_LastBonDriverName.c_str();
	Settings.Write(TEXT("Driver"), pszDriver);
	Settings.Write(TEXT("Resident"), m_fResident);
	Settings.Write(TEXT("KeepSingleTask"), m_fKeepSingleTask);
	Settings.Write(TEXT("Language"), static_cast<int>(m_Language));
	Settings.Write(TEXT("StandaloneProgramGuide"), m_fStandaloneProgramGuide);
	Settings.Write(TEXT("Enable1SegFallback"), m_fEnable1SegFallback);
	Settings.Write(TEXT("NoScreenSaver"), m_fNoScreenSaver);
	Settings.Write(TEXT("NoMonitorLowPower"), m_fNoMonitorLowPower);
	Settings.Write(TEXT("NoMonitorLowPowerActiveOnly"), m_fNoMonitorLowPowerActiveOnly);

	return true;
}


bool CGeneralOptions::Create(HWND hwndOwner)
{
	return CreateDialogWindow(
		hwndOwner,
		GetAppClass().GetResourceInstance(), MAKEINTRESOURCE(IDD_OPTIONS_GENERAL));
}


CGeneralOptions::DefaultDriverType CGeneralOptions::GetDefaultDriverType() const
{
	return m_DefaultDriverType;
}


void CGeneralOptions::SetDefaultDriverType(DefaultDriverType Type)
{
	m_DefaultDriverType = Type;
}


LPCTSTR CGeneralOptions::GetDefaultDriverName() const
{
	return m_DefaultBonDriverName.c_str();
}


bool CGeneralOptions::SetDefaultDriverName(LPCTSTR pszDriverName)
{
	if (pszDriverName == nullptr)
		m_DefaultBonDriverName.clear();
	else
		m_DefaultBonDriverName = pszDriverName;
	return true;
}


void CGeneralOptions::SetLastDriverName(LPCTSTR pszDriverName)
{
	if (pszDriverName == nullptr)
		m_LastBonDriverName.clear();
	else
		m_LastBonDriverName = pszDriverName;
}


bool CGeneralOptions::GetFirstDriverName(String *pDriverName) const
{
	switch (m_DefaultDriverType) {
	case DefaultDriverType::None:
		pDriverName->clear();
		break;
	case DefaultDriverType::Last:
		*pDriverName = m_LastBonDriverName;
		break;
	case DefaultDriverType::Custom:
		*pDriverName = m_DefaultBonDriverName;
		break;
	default:
		return false;
	}
	return true;
}


bool CGeneralOptions::GetResident() const
{
	return m_fResident;
}


bool CGeneralOptions::GetKeepSingleTask() const
{
	return m_fKeepSingleTask;
}


INT_PTR CGeneralOptions::DlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
	switch (uMsg) {
	case WM_INITDIALOG:
		{
			const CAppMain &App = GetAppClass();

			::SendDlgItemMessage(hDlg, IDC_OPTIONS_DRIVERDIRECTORY, EM_LIMITTEXT, MAX_PATH - 1, 0);
			::SetDlgItemText(hDlg, IDC_OPTIONS_DRIVERDIRECTORY, m_BonDriverDirectory.c_str());

			// BonDriver
			::CheckRadioButton(
				hDlg, IDC_OPTIONS_DEFAULTDRIVER_NONE,
				IDC_OPTIONS_DEFAULTDRIVER_CUSTOM,
				static_cast<int>(m_DefaultDriverType) + IDC_OPTIONS_DEFAULTDRIVER_NONE);
			EnableDlgItems(
				hDlg, IDC_OPTIONS_DEFAULTDRIVER,
				IDC_OPTIONS_DEFAULTDRIVER_BROWSE,
				m_DefaultDriverType == DefaultDriverType::Custom);

			const CDriverManager &DriverManager = App.DriverManager;
			DlgComboBox_LimitText(hDlg, IDC_OPTIONS_DEFAULTDRIVER, MAX_PATH - 1);
			for (int i = 0; i < DriverManager.NumDrivers(); i++) {
				DlgComboBox_AddString(
					hDlg, IDC_OPTIONS_DEFAULTDRIVER,
					DriverManager.GetDriverInfo(i)->GetFileName());
			}
			::SetDlgItemText(hDlg, IDC_OPTIONS_DEFAULTDRIVER, m_DefaultBonDriverName.c_str());

			DlgCheckBox_Check(hDlg, IDC_OPTIONS_RESIDENT, m_fResident);

			DlgComboBox_AddString(hDlg, IDC_OPTIONS_LANGUAGE, GetUIStringCached(60839, TEXT("日本語")));
			DlgComboBox_AddString(hDlg, IDC_OPTIONS_LANGUAGE, TEXT("English"));
			DlgComboBox_SetCurSel(hDlg, IDC_OPTIONS_LANGUAGE, m_Language);

			DlgComboBox_AddString(
				hDlg, IDC_OPTIONS_REGION_COUNTRY,
				GetUIString(IDS_UI_REGION_COUNTRY_PHL, TEXT("フィリピン")).c_str());
			DlgComboBox_AddString(
				hDlg, IDC_OPTIONS_REGION_COUNTRY,
				GetUIString(IDS_UI_REGION_COUNTRY_JAPAN, GetUIStringCached(60650, TEXT("日本"))).c_str());
			DlgComboBox_SetCurSel(
				hDlg, IDC_OPTIONS_REGION_COUNTRY,
				static_cast<int>(App.RegionOptions.GetRegion()));
			DlgCheckBox_Check(hDlg, IDC_OPTIONS_KEEPSINGLETASK, m_fKeepSingleTask);
			DlgCheckBox_Check(hDlg, IDC_OPTIONS_STANDALONEPROGRAMGUIDE, m_fStandaloneProgramGuide);
			DlgCheckBox_Check(hDlg, IDC_OPTIONS_ENABLE1SEGFALLBACK, m_fEnable1SegFallback);

			DlgCheckBox_Check(
				hDlg, IDC_OPTIONS_USEUNIQUEAPPID,
				App.TaskbarOptions.GetUseUniqueAppID());
			DlgCheckBox_Check(
				hDlg, IDC_OPTIONS_ENABLEJUMPLIST,
				App.TaskbarOptions.GetEnableJumpList());
			DlgCheckBox_Check(
				hDlg, IDC_OPTIONS_JUMPLISTKEEPSINGLETASK,
				App.TaskbarOptions.GetJumpListKeepSingleTask());
			EnableDlgItem(
				hDlg, IDC_OPTIONS_JUMPLISTKEEPSINGLETASK,
				App.TaskbarOptions.GetEnableJumpList());

			// 抑止設定
			DlgCheckBox_Check(hDlg, IDC_OPTIONS_NOSCREENSAVER, m_fNoScreenSaver);
			DlgCheckBox_Check(hDlg, IDC_OPTIONS_NOMONITORLOWPOWER, m_fNoMonitorLowPower);
			DlgCheckBox_Check(hDlg, IDC_OPTIONS_NOMONITORLOWPOWERACTIVEONLY, m_fNoMonitorLowPowerActiveOnly);
			EnableDlgItem(hDlg, IDC_OPTIONS_NOMONITORLOWPOWERACTIVEONLY, m_fNoMonitorLowPower);

			AddControls({
				{IDC_OPTIONS_DRIVERDIRECTORY,        AlignFlag::Horz},
				{IDC_OPTIONS_DRIVERDIRECTORY_BROWSE, AlignFlag::Right},
			});
		}
		return TRUE;

	case WM_COMMAND:
		switch (LOWORD(wParam)) {
		case IDC_OPTIONS_LANGUAGE:
			if (HIWORD(wParam) == CBN_SELCHANGE) {
				const int NewLanguage =
					static_cast<int>(DlgComboBox_GetCurSel(hDlg, IDC_OPTIONS_LANGUAGE));

				if (NewLanguage >= LANGUAGE_JAPANESE && NewLanguage <= LANGUAGE_ENGLISH) {
					const Language SelectedLanguage = static_cast<Language>(NewLanguage);

					if (SelectedLanguage != m_Language) {
						const Language PreviousLanguage = m_Language;

						m_Language = SelectedLanguage;
						if (!RestartForLanguage(SelectedLanguage)) {
							m_Language = PreviousLanguage;
							DlgComboBox_SetCurSel(hDlg, IDC_OPTIONS_LANGUAGE, m_Language);
						}
					}
				}
			}
			break;

		case IDC_OPTIONS_REGION_COUNTRY:
			if (HIWORD(wParam) == CBN_SELCHANGE) {
				const LRESULT Country =
					DlgComboBox_GetCurSel(hDlg, IDC_OPTIONS_REGION_COUNTRY);

				if (Country >= static_cast<LRESULT>(CRegionOptions::Region::Philippines)
						&& Country <= static_cast<LRESULT>(CRegionOptions::Region::Japan)) {
					const CRegionOptions::Region Selected =
						static_cast<CRegionOptions::Region>(Country);
					CAppMain &App = GetAppClass();

					if (Selected != App.RegionOptions.GetRegion()) {
						const CRegionOptions::Region PreviousRegion = App.RegionOptions.GetRegion();

						App.RegionOptions.SetRegion(Selected);
						if (!RestartForRegion()) {
							App.RegionOptions.SetRegion(PreviousRegion);
							DlgComboBox_SetCurSel(
								hDlg, IDC_OPTIONS_REGION_COUNTRY,
								static_cast<int>(PreviousRegion));
						}
					}
				}
			}
			break;

		case IDC_OPTIONS_DRIVERDIRECTORY_BROWSE:
			{
				TCHAR szDirectory[MAX_PATH];

				if (::GetDlgItemText(hDlg, IDC_OPTIONS_DRIVERDIRECTORY, szDirectory, lengthof(szDirectory)) > 0) {
					if (::PathIsRelative(szDirectory)) {
						TCHAR szTemp[MAX_PATH];

						GetAppClass().GetAppDirectory(szTemp);
						::PathAppend(szTemp, szDirectory);
						::PathCanonicalize(szDirectory, szTemp);
					}
				} else {
					GetAppClass().GetAppDirectory(szDirectory);
				}
				// Classic tree on purpose: the shell folder view's overlay handlers crashed here.
				if (BrowseFolderDialogClassic(hDlg, szDirectory, GetUIStringCached(60840, TEXT("BonDriver の検索フォルダを選択してください。"))))
					::SetDlgItemText(hDlg, IDC_OPTIONS_DRIVERDIRECTORY, szDirectory);
			}
			return TRUE;

		case IDC_OPTIONS_DEFAULTDRIVER_NONE:
		case IDC_OPTIONS_DEFAULTDRIVER_LAST:
		case IDC_OPTIONS_DEFAULTDRIVER_CUSTOM:
			EnableDlgItemsSyncCheckBox(
				hDlg, IDC_OPTIONS_DEFAULTDRIVER,
				IDC_OPTIONS_DEFAULTDRIVER_BROWSE,
				IDC_OPTIONS_DEFAULTDRIVER_CUSTOM);
			return TRUE;

		case IDC_OPTIONS_DEFAULTDRIVER_BROWSE:
			{
				OPENFILENAME ofn;
				TCHAR szFileName[MAX_PATH];
				String FileName, InitDir;

				::GetDlgItemText(hDlg, IDC_OPTIONS_DEFAULTDRIVER, szFileName, lengthof(szFileName));
				if (PathUtil::Split(szFileName, &InitDir, &FileName)) {
					StringCopy(szFileName, FileName.c_str());
				} else {
					GetAppClass().GetAppDirectory(&InitDir);
				}
				InitOpenFileName(&ofn);
				ofn.hwndOwner = hDlg;
				ofn.lpstrFilter =
					GetUIStringFilterCached(61007,
						TEXT("BonDriver(BonDriver*.dll)\0BonDriver*.dll\0")
						TEXT("すべてのファイル\0*.*\0"));
				ofn.lpstrFile = szFileName;
				ofn.nMaxFile = lengthof(szFileName);
				ofn.lpstrInitialDir = InitDir.c_str();
				ofn.lpstrTitle = GetUIStringCached(60722, TEXT("BonDriverの選択"));
				ofn.Flags = OFN_HIDEREADONLY | OFN_FILEMUSTEXIST | OFN_EXPLORER;
				if (FileOpenDialog(&ofn))
					::SetDlgItemText(hDlg, IDC_OPTIONS_DEFAULTDRIVER, szFileName);
			}
			return TRUE;

		case IDC_OPTIONS_ENABLEJUMPLIST:
			EnableDlgItemSyncCheckBox(
				hDlg,
				IDC_OPTIONS_JUMPLISTKEEPSINGLETASK,
				IDC_OPTIONS_ENABLEJUMPLIST);
			return TRUE;

		case IDC_OPTIONS_NOMONITORLOWPOWER:
			EnableDlgItemSyncCheckBox(
				hDlg, IDC_OPTIONS_NOMONITORLOWPOWERACTIVEONLY,
				IDC_OPTIONS_NOMONITORLOWPOWER);
			return TRUE;
		}
		return TRUE;

	case WM_NOTIFY:
		switch (reinterpret_cast<LPNMHDR>(lParam)->code) {
		case PSN_APPLY:
			{
				TCHAR szDirectory[MAX_PATH];
				::GetDlgItemText(
					hDlg, IDC_OPTIONS_DRIVERDIRECTORY,
					szDirectory, lengthof(szDirectory));
				m_BonDriverDirectory = szDirectory;

				m_DefaultDriverType = static_cast<DefaultDriverType>(
					GetCheckedRadioButton(
						hDlg,
						IDC_OPTIONS_DEFAULTDRIVER_NONE,
						IDC_OPTIONS_DEFAULTDRIVER_CUSTOM) -
						IDC_OPTIONS_DEFAULTDRIVER_NONE);

				TCHAR szDefaultBonDriver[MAX_PATH];
				::GetDlgItemText(
					hDlg, IDC_OPTIONS_DEFAULTDRIVER,
					szDefaultBonDriver, lengthof(szDefaultBonDriver));
				m_DefaultBonDriverName = szDefaultBonDriver;

				const bool fResident = DlgCheckBox_IsChecked(hDlg, IDC_OPTIONS_RESIDENT);
				if (fResident != m_fResident) {
					m_fResident = fResident;
					SetUpdateFlag(UPDATE_RESIDENT);
				}

				m_fKeepSingleTask =
					DlgCheckBox_IsChecked(hDlg, IDC_OPTIONS_KEEPSINGLETASK);

				m_fStandaloneProgramGuide =
					DlgCheckBox_IsChecked(hDlg, IDC_OPTIONS_STANDALONEPROGRAMGUIDE);

				const bool fEnable1SegFallback =
					DlgCheckBox_IsChecked(hDlg, IDC_OPTIONS_ENABLE1SEGFALLBACK);
				if (fEnable1SegFallback != m_fEnable1SegFallback) {
					m_fEnable1SegFallback = fEnable1SegFallback;
					SetUpdateFlag(UPDATE_1SEGFALLBACK);
				}

				CTaskbarOptions &TaskbarOptions = GetAppClass().TaskbarOptions;

				TaskbarOptions.SetUseUniqueAppID(
					DlgCheckBox_IsChecked(hDlg, IDC_OPTIONS_USEUNIQUEAPPID));
				TaskbarOptions.SetEnableJumpList(
					DlgCheckBox_IsChecked(hDlg, IDC_OPTIONS_ENABLEJUMPLIST));
				TaskbarOptions.SetJumpListKeepSingleTask(
					DlgCheckBox_IsChecked(hDlg, IDC_OPTIONS_JUMPLISTKEEPSINGLETASK));
				TaskbarOptions.SetChanged();

				m_fNoScreenSaver =
					DlgCheckBox_IsChecked(hDlg, IDC_OPTIONS_NOSCREENSAVER);
				m_fNoMonitorLowPower =
					DlgCheckBox_IsChecked(hDlg, IDC_OPTIONS_NOMONITORLOWPOWER);
				m_fNoMonitorLowPowerActiveOnly =
					DlgCheckBox_IsChecked(hDlg, IDC_OPTIONS_NOMONITORLOWPOWERACTIVEONLY);

				CAppMain &App = GetAppClass();
				App.UICore.PreventDisplaySave(App.UICore.IsViewerEnabled());

				{
					const LRESULT Country =
						DlgComboBox_GetCurSel(hDlg, IDC_OPTIONS_REGION_COUNTRY);

					if (Country >= static_cast<LRESULT>(CRegionOptions::Region::Philippines)
							&& Country <= static_cast<LRESULT>(CRegionOptions::Region::Japan)) {
						App.RegionOptions.SetRegion(
							static_cast<CRegionOptions::Region>(Country));
					}
				}

				m_fChanged = true;
			}
			return TRUE;
		}
		break;
	}

	return FALSE;
}


bool CGeneralOptions::RestartForLanguage(Language Language)
{
	const String Message = GetUIStringFor(
		Language == LANGUAGE_ENGLISH,
		IDS_UI_LANGUAGE_RESTART,
		GetUIStringCached(60841, TEXT("言語の変更は再起動後に反映されます。\n今すぐ再起動しますか?")));

	if (::MessageBox(
			GetHandle(), Message.c_str(), APP_NAME,
			MB_OKCANCEL | MB_ICONINFORMATION) != IDOK)
		return false;

	return RestartApplication();
}


bool CGeneralOptions::RestartForRegion()
{
	const String Message = GetUIString(
		IDS_UI_REGION_RESTART,
		GetUIStringCached(60842, TEXT("地域の変更は再起動後に反映されます。\n今すぐ再起動しますか?")));

	if (::MessageBox(
			GetHandle(), Message.c_str(), APP_NAME,
			MB_OKCANCEL | MB_ICONINFORMATION) != IDOK)
		return false;

	return RestartApplication();
}


// Strip a /waitpid <pid> left by an earlier restart, so only the user's arguments pass on.
static String RemoveRestartWaitOption(const TCHAR *pszArgs)
{
	String Result;
	const TCHAR *p = pszArgs;

	while (*p != '\0') {
		while (_istspace(*p))
			++p;
		if (*p == '\0')
			break;
		const TCHAR *const pToken = p;
		bool fQuote = false;
		while (*p != '\0' && (fQuote || !_istspace(*p))) {
			if (*p == TEXT('"'))
				fQuote = !fQuote;
			++p;
		}
		const size_t Length = static_cast<size_t>(p - pToken);

		if (Length == 8
				&& (::_tcsnicmp(pToken, TEXT("/waitpid"), 8) == 0
					|| ::_tcsnicmp(pToken, TEXT("-waitpid"), 8) == 0)) {
			while (_istspace(*p))
				++p;
			while (*p != '\0' && !_istspace(*p))
				++p;
			continue;
		}

		if (!Result.empty())
			Result += TEXT(' ');
		Result.append(pToken, Length);
	}

	return Result;
}


bool CGeneralOptions::RestartApplication()
{
	COptionFrame *pFrame = COptions::GetFrame();
	if (pFrame != nullptr && !pFrame->ApplyPages())
		return false;

	// Save now: the normal exit path saves status only, and the language/region in memory must survive the restart.
	GetAppClass().SaveSettings(CAppMain::SaveSettingsFlag::Options);

	String ExePath;

	if (!GetAppClass().GetAppFilePath(&ExePath))
		return true;

	LPCTSTR pszArgs = ::GetCommandLine();

	if (*pszArgs == TEXT('"')) {
		pszArgs = _tcschr(pszArgs + 1, TEXT('"'));
		if (pszArgs != nullptr)
			pszArgs++;
	} else {
		while (*pszArgs != TEXT('\0') && !_istspace(*pszArgs))
			pszArgs++;
	}
	while (*pszArgs != TEXT('\0') && _istspace(*pszArgs))
		pszArgs++;

	String Args = RemoveRestartWaitOption(pszArgs);

	// Start our own exe directly (no cmd.exe): the new copy waits for this pid to end before reading settings.
	// /waitpid goes FIRST because TvtPlay takes the LAST argument as the file to play.
	TCHAR szWait[32];
	::_sntprintf_s(szWait, lengthof(szWait), _TRUNCATE, TEXT(" /waitpid %lu"), ::GetCurrentProcessId());

	String CommandLine;

	CommandLine += TEXT('"');
	CommandLine += ExePath;
	CommandLine += TEXT('"');
	CommandLine += szWait;
	if (!Args.empty()) {
		CommandLine += TEXT(' ');
		CommandLine += Args;
	}

	TCHAR szDirectory[MAX_PATH];
	::GetModuleFileName(nullptr, szDirectory, MAX_PATH);
	::PathRemoveFileSpec(szDirectory);

	STARTUPINFO si = {};
	PROCESS_INFORMATION pi = {};
	si.cb = sizeof(si);

	if (::CreateProcess(
			ExePath.c_str(), CommandLine.data(), nullptr, nullptr, FALSE, 0,
			nullptr, szDirectory, &si, &pi)) {
		::CloseHandle(pi.hThread);
		::CloseHandle(pi.hProcess);
		::PostMessage(GetAppClass().MainWindow.GetHandle(), WM_CLOSE, 0, 0);
	}

	return true;
}


} // namespace TVTest

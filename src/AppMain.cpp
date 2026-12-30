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
#include "EwbsAlertBus.h"
#include "EwbsAreaTable.h"
#include "EwbsAreaNames.h"
#include "Localization.h"
#include "LibISDB/LibISDB/LibISDBLocalize.hpp"
#include "AppUtil.h"
#include "DarkMode.h"
#include "InitialSettings.h"
#include "TVTestVersion.h"
#include "resource.h"
#include "Common/DebugDef.h"
#include <exception>
#include <string>
#include <cstdio>
#include <map>
#include <set>
#include <mutex>
#include <atomic>



// Optional crash reporter: [Settings] CrashReporter=1 writes TVTest-PHL.terminate.txt beside the exe.


namespace {

const DWORD CXX_EXCEPTION_CODE = 0xE06D7363;	// MSVC C++ exception

thread_local void *g_LastCxxFrames[24];
thread_local LONG g_LastCxxFrameCount = 0;
volatile LONG g_TerminateReported = 0;

// Wide I/O only: narrow fprintf trips the invalid-parameter handler.
const ULONGLONG ReportFileMaxBytes = 4 * 1024 * 1024;

void RotateReportIfLarge(LPCTSTR pszPath)
{
	WIN32_FILE_ATTRIBUTE_DATA Info = {};
	if (!::GetFileAttributesEx(pszPath, GetFileExInfoStandard, &Info))
		return;
	const ULONGLONG Size = (static_cast<ULONGLONG>(Info.nFileSizeHigh) << 32) | Info.nFileSizeLow;
	if (Size < ReportFileMaxBytes)
		return;
	TCHAR szOld[MAX_PATH] = {};
	_tcscpy_s(szOld, pszPath);
	_tcscat_s(szOld, _T(".1"));
	::MoveFileEx(pszPath, szOld, MOVEFILE_REPLACE_EXISTING);
}

void AppendReport(LPCTSTR pszFileName, const std::wstring &Text)
{
	TCHAR szPath[MAX_PATH] = {};
	::GetModuleFileName(nullptr, szPath, _countof(szPath));
	if (TCHAR *p = _tcsrchr(szPath, _T('\\')))
		*(p + 1) = _T('\0');
	_tcscat_s(szPath, _countof(szPath), pszFileName);

	RotateReportIfLarge(szPath);

	FILE *fp = nullptr;
	if (_tfopen_s(&fp, szPath, _T("a, ccs=UTF-8")) == 0) {
		fwprintf(fp, L"%ls", Text.c_str());
		fflush(fp);
		fclose(fp);
	}
}

std::wstring NarrowToWide(const char *pszText)
{
	std::wstring Wide;
	if (pszText == nullptr)
		return Wide;
	int Length = ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, pszText, -1, nullptr, 0);
	UINT CodePage = CP_UTF8;
	if (Length <= 0) {
		CodePage = CP_ACP;
		Length = ::MultiByteToWideChar(CodePage, 0, pszText, -1, nullptr, 0);
	}
	if (Length > 0) {
		Wide.resize(static_cast<size_t>(Length));
		::MultiByteToWideChar(CodePage, 0, pszText, -1, &Wide[0], Length);
		if (!Wide.empty() && Wide.back() == L'\0')
			Wide.pop_back();
	}
	return Wide;
}

std::wstring TimeStamp()
{
	SYSTEMTIME st;
	::GetLocalTime(&st);
	TCHAR szText[64];
	_stprintf_s(szText, _T("%04d-%02d-%02d %02d:%02d:%02d.%03d"),
		st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
	return szText;
}

LONG CALLBACK CxxExceptionWatcher(PEXCEPTION_POINTERS pExceptionInfo)
{
	if (pExceptionInfo->ExceptionRecord->ExceptionCode == CXX_EXCEPTION_CODE) {
		const LONG Count = static_cast<LONG>(
			::RtlCaptureStackBackTrace(0, _countof(g_LastCxxFrames), g_LastCxxFrames, nullptr));
		g_LastCxxFrameCount = Count;

		std::wstring Text = TimeStamp();
		TCHAR szLine[128];
		_stprintf_s(szLine, _T("  first-chance C++ exception (%ld frames)\r\n"), static_cast<long>(Count));
		Text += szLine;
		for (LONG i = 0; i < Count; ++i) {
			_stprintf_s(szLine, _T("  [%02ld] %p\r\n"), static_cast<long>(i), g_LastCxxFrames[i]);
			Text += szLine;
		}
		AppendReport(_T("TVTest-PHL.exceptions.txt"), Text);
	}
	return EXCEPTION_CONTINUE_SEARCH;
}

DWORD g_MainThreadId = 0;
bool AddressIsInUiaModule(uintptr_t Address);
bool FramesMentionUia();
bool StackMentionsUia(EXCEPTION_POINTERS *pExceptionInfo);
bool ContainUiaException(LPCTSTR pszWhere);

void WriteTerminateReport()
{
	if (::InterlockedExchange(&g_TerminateReported, 1) != 0) {
		return;
	}

	// Not a bare `throw;`: terminate can be called outside a catch block.
	std::wstring Message = L"(no exception in flight - terminate was called directly)";
	bool fStdException = false;
	const std::exception_ptr pException = std::current_exception();
	if (pException) {
		try {
			std::rethrow_exception(pException);
		} catch (const std::exception &e) {
			Message = NarrowToWide(e.what());
			fStdException = true;
		} catch (...) {
			Message = L"(not a std::exception)";
		}
	}

	std::wstring Text = TimeStamp();
	Text += fStdException ? L"  unhandled C++ exception\r\n" : L"  terminate\r\n";
	Text += L"  message : " + Message + L"\r\n";
	TCHAR szLine[256];
	const LONG Count = g_LastCxxFrameCount;
	_stprintf_s(szLine, _T("  thread  : %lu%s\r\n"), ::GetCurrentThreadId(),
		::GetCurrentThreadId() == g_MainThreadId ? _T(" (main)") : _T(""));
	Text += szLine;
	_stprintf_s(szLine, _T("  frames  : %ld\r\n"), static_cast<long>(Count));
	Text += szLine;
	for (LONG i = 0; i < Count; ++i) {
		_stprintf_s(szLine, _T("    [%02ld] %p\r\n"), static_cast<long>(i), g_LastCxxFrames[i]);
		Text += szLine;
	}

	bool fSurvived = false;
	if (Count > 0 && ::GetCurrentThreadId() != g_MainThreadId) {
		for (LONG i = 0; i < Count; ++i) {
			if (AddressIsInUiaModule(reinterpret_cast<uintptr_t>(g_LastCxxFrames[i]))) {
				fSurvived = true;
				break;
			}
		}
	}
	if (fSurvived)
		Text += L"  UIAutomationCore threw: that thread was ended, the app lives on\r\n";

	AppendReport(_T("TVTest-PHL.terminate.txt"), Text);

	std::wstring Debug = L"TVTest: terminate: " + Message;
	::OutputDebugString(Debug.c_str());

	if (fSurvived)
		ContainUiaException(_T("terminate handler"));

}


bool AddressIsInUiaModule(uintptr_t Address)
{
	if (Address == 0)
		return false;
	const HMODULE hModule = ::GetModuleHandleW(L"UIAutomationCore.dll");
	if (hModule == nullptr)
		return false;
	const uintptr_t Base = reinterpret_cast<uintptr_t>(hModule);
	const IMAGE_DOS_HEADER *pDos = reinterpret_cast<const IMAGE_DOS_HEADER *>(hModule);
	if (pDos->e_magic != IMAGE_DOS_SIGNATURE)
		return false;
	const IMAGE_NT_HEADERS *pNt = reinterpret_cast<const IMAGE_NT_HEADERS *>(Base + pDos->e_lfanew);
	if (pNt->Signature != IMAGE_NT_SIGNATURE)
		return false;
	return Address >= Base && Address < Base + pNt->OptionalHeader.SizeOfImage;
}

bool FramesMentionUia()
{
	const LONG Count = g_LastCxxFrameCount;
	for (LONG i = 0; i < Count; ++i) {
		if (AddressIsInUiaModule(reinterpret_cast<uintptr_t>(g_LastCxxFrames[i])))
			return true;
	}
	return false;
}

bool StackMentionsUia(EXCEPTION_POINTERS *pExceptionInfo)
{
	if (pExceptionInfo == nullptr || pExceptionInfo->ContextRecord == nullptr)
		return false;
	const ULONG_PTR *pStack = reinterpret_cast<const ULONG_PTR *>(pExceptionInfo->ContextRecord->Rsp);
	for (int i = 0; i < 8192; ++i) {	
		ULONG_PTR Value = 0;
		__try {
			Value = pStack[i];
		} __except (EXCEPTION_EXECUTE_HANDLER) {
			break;	
		}
		if (AddressIsInUiaModule(static_cast<uintptr_t>(Value)))
			return true;
	}
	return false;
}

bool ExceptionCameFromUia(EXCEPTION_POINTERS *pExceptionInfo)
{
	if (AddressIsInUiaModule(
			reinterpret_cast<uintptr_t>(pExceptionInfo->ExceptionRecord->ExceptionAddress)))
		return true;

	if (FramesMentionUia())
		return true;

	return StackMentionsUia(pExceptionInfo);
}

bool ContainUiaException(LPCTSTR pszWhere)
{
	if (::GetCurrentThreadId() == g_MainThreadId)
		return false;	

	std::wstring Text = TimeStamp();
	Text += L"  exception from UIAutomationCore\r\n";
	Text += std::wstring(L"  reached : ") + pszWhere + L"\r\n";
	TCHAR szLine[256];
	_stprintf_s(szLine, _T("  thread  : %lu\r\n  frames  : %ld\r\n"),
		::GetCurrentThreadId(), static_cast<long>(g_LastCxxFrameCount));
	Text += szLine;
	for (LONG i = 0; i < g_LastCxxFrameCount; ++i) {
		_stprintf_s(szLine, _T("    [%02ld] %p\r\n"), static_cast<long>(i), g_LastCxxFrames[i]);
		Text += szLine;
	}
	Text += L"  -> that thread was ended; the app lives on\r\n";
	AppendReport(_T("TVTest-PHL.uia-survived.txt"), Text);

	::ExitThread(0);
	return true;
}

[[maybe_unused]] LONG WINAPI SurvivalFilter(EXCEPTION_POINTERS *pExceptionInfo)
{
	{
		std::wstring Text = TimeStamp();
		Text += L"  unhandled-exception filter called\r\n";
		TCHAR szLine[256];
		_stprintf_s(szLine, _T("  thread  : %lu%s\r\n  code    : 0x%08X\r\n  address : %p\r\n"),
			::GetCurrentThreadId(), ::GetCurrentThreadId() == g_MainThreadId ? _T(" (main)") : _T(""),
			pExceptionInfo->ExceptionRecord->ExceptionCode,
			pExceptionInfo->ExceptionRecord->ExceptionAddress);
		Text += szLine;
		_stprintf_s(szLine, _T("  frames  : %ld  uia-in-address=%d uia-in-frames=%d uia-in-stack=%d\r\n"),
			static_cast<long>(g_LastCxxFrameCount),
			AddressIsInUiaModule(reinterpret_cast<uintptr_t>(pExceptionInfo->ExceptionRecord->ExceptionAddress)) ? 1 : 0,
			FramesMentionUia() ? 1 : 0,
			StackMentionsUia(pExceptionInfo) ? 1 : 0);
		Text += szLine;
		AppendReport(_T("TVTest-PHL.filter.txt"), Text);
	}

	if (ExceptionCameFromUia(pExceptionInfo)) {
		if (ContainUiaException(_T("unhandled-exception filter")))
			return EXCEPTION_CONTINUE_SEARCH;
	}
	return EXCEPTION_CONTINUE_SEARCH;
}

void CrtFatalReport(const wchar_t *pszWhy)
{
	void *Frames[32];
	const USHORT Count = ::RtlCaptureStackBackTrace(0, _countof(Frames), Frames, nullptr);

	std::wstring Text = TimeStamp();
	Text += L"  ";
	Text += pszWhy != nullptr ? pszWhy : L"CRT fatal";
	Text += L"\r\n";
	TCHAR szLine[128];
	_stprintf_s(szLine, _T("  thread  : %lu%s\r\n"), ::GetCurrentThreadId(),
		::GetCurrentThreadId() == g_MainThreadId ? _T(" (main)") : _T(""));
	Text += szLine;
	_stprintf_s(szLine, _T("  frames  : %u\r\n"), static_cast<unsigned>(Count));
	Text += szLine;
	for (USHORT i = 0; i < Count; ++i) {
		_stprintf_s(szLine, _T("    [%02u] %p\r\n"), static_cast<unsigned>(i), Frames[i]);
		Text += szLine;
	}
	AppendReport(_T("TVTest-PHL.crtfatal.txt"), Text);
}

void InvalidParameterHandler(const wchar_t *pszExpression, const wchar_t *pszFunction, const wchar_t *pszFile,
	unsigned int Line, uintptr_t )
{
	wchar_t szWhy[512];
	_stprintf_s(szWhy, _countof(szWhy), L"invalid parameter: %ls in %ls (%ls:%u)",
		pszExpression != nullptr ? pszExpression : L"?",
		pszFunction != nullptr ? pszFunction : L"?",
		pszFile != nullptr ? pszFile : L"?", Line);
	CrtFatalReport(szWhy);
}

void PurecallHandler()
{
	CrtFatalReport(L"pure virtual call");
}

void InstallCrashReporter(bool fEnable)
{
	if (!fEnable) {
		return;
	}

	static bool fInstalled = false;
	if (fInstalled)
		return;
	fInstalled = true;
	g_MainThreadId = ::GetCurrentThreadId();
	std::set_terminate(WriteTerminateReport);
	::AddVectoredExceptionHandler(1, CxxExceptionWatcher);
	::_set_invalid_parameter_handler(InvalidParameterHandler);
	::_set_purecall_handler(PurecallHandler);
	// Do not replace CDebugHelper's unhandled-exception filter; it owns the user's dialog.
}

}	// namespace

namespace TVTest
{

#ifndef _DEBUG
CDebugHelper CAppMain::DebugHelper;
#endif


void ApplyTextCoding()
{
	using LibISDB::ARIBStringDecoder;

	ARIBStringDecoder::DecodeFlag Flags = ARIBStringDecoder::DecodeFlag::None;

	switch (GetAppClass().RegionOptions.GetTextCoding()) {
	case CRegionOptions::TextCoding::Auto:
		Flags = ARIBStringDecoder::DecodeFlag::AutoLatin;
		break;

	case CRegionOptions::TextCoding::Unicode:
		Flags = ARIBStringDecoder::DecodeFlag::UCS;
		break;

	case CRegionOptions::TextCoding::Arib:
	default:
		break;
	}

	ARIBStringDecoder::SetDefaultDecodeFlags(Flags);
}


void ApplyEPGTimeBase();


void ApplyRegionProfile()
{
	LibISDB::SetUILanguage(
		GetAppClass().GeneralOptions.GetLanguage() == CGeneralOptions::LANGUAGE_ENGLISH);

	if (GetAppClass().RegionOptions.GetRegion() == CRegionOptions::Region::Japan) {
		LibISDB::ARIBStringDecoder::SetDefaultDecodeFlags(
			LibISDB::ARIBStringDecoder::DecodeFlag::None);
		LibISDB::SetEPGTimeBase(540);		
		return;
	}

	ApplyTextCoding();						
	ApplyEPGTimeBase();						
}


void ApplyEPGTimeBase()
{
	LibISDB::SetEPGTimeBase(0);
}


static HANDLE GetCurrentThreadHandle()
{
	HANDLE hThread = nullptr;

	if (!::DuplicateHandle(
				::GetCurrentProcess(),
				::GetCurrentThread(),
				::GetCurrentProcess(),
				&hThread, 0, FALSE, DUPLICATE_SAME_ACCESS))
		return nullptr;
	return hThread;
}




#ifndef _DEBUG
#define WATCH_EXIT
#endif

#ifdef WATCH_EXIT

class CAppTerminator
{
public:
	CAppTerminator(CAppMain &App);
	bool BeginWatching(DWORD Timeout);
	void EndWatching();
	void Continue();

private:
	CAppMain &m_App;
	HANDLE m_hThread = nullptr;
	HANDLE m_hEndEvent = nullptr;
	HANDLE m_hContinueEvent = nullptr;
	HANDLE m_hMainThread = nullptr;
	DWORD m_Timeout;

	void Finalize();
	static DWORD WINAPI WatchThread(LPVOID lpParameter);
};


CAppTerminator::CAppTerminator(CAppMain &App)
	: m_App(App)
{
}


bool CAppTerminator::BeginWatching(DWORD Timeout)
{
	m_hEndEvent = ::CreateEvent(nullptr, TRUE, FALSE, nullptr);
	m_hContinueEvent = ::CreateEvent(nullptr, FALSE, FALSE, nullptr);
	if (m_hEndEvent == nullptr || m_hContinueEvent == nullptr) {
		Finalize();
		return false;
	}
	m_hMainThread = GetCurrentThreadHandle();
	m_Timeout = Timeout;
	m_hThread = ::CreateThread(nullptr, 0, WatchThread, this, 0, nullptr);
	if (m_hThread == nullptr) {
		Finalize();
		return false;
	}

	return true;
}


void CAppTerminator::EndWatching()
{
	if (m_hThread != nullptr) {
		if (::SignalObjectAndWait(m_hEndEvent, m_hThread, 5000, FALSE) != WAIT_OBJECT_0)
			::TerminateThread(m_hThread, -1);
		::CloseHandle(m_hThread);
		m_hThread = nullptr;
	}

	Finalize();
}


void CAppTerminator::Continue()
{
	if (m_hContinueEvent != nullptr)
		::SetEvent(m_hContinueEvent);
}


void CAppTerminator::Finalize()
{
	if (m_hEndEvent != nullptr) {
		::CloseHandle(m_hEndEvent);
		m_hEndEvent = nullptr;
	}
	if (m_hContinueEvent != nullptr) {
		::CloseHandle(m_hContinueEvent);
		m_hContinueEvent = nullptr;
	}
	if (m_hMainThread != nullptr) {
		::CloseHandle(m_hMainThread);
		m_hMainThread = nullptr;
	}
}


DWORD WINAPI CAppTerminator::WatchThread(LPVOID lpParameter)
{
	CAppTerminator *pThis = static_cast<CAppTerminator*>(lpParameter);
	HANDLE hEvents[2];

	hEvents[0] = pThis->m_hEndEvent;
	hEvents[1] = pThis->m_hContinueEvent;

	for (;;) {
		const DWORD Result = ::WaitForMultipleObjects(2, hEvents, FALSE, pThis->m_Timeout);
		if (Result == WAIT_OBJECT_0)
			break;

		if (Result == WAIT_TIMEOUT) {
			pThis->m_App.AddLog(
				CLogItem::LogType::Warning,
				GetUIStringCached(60617, TEXT("終了処理がタイムアウトしました({}ms)。プロセスを強制的に終了させます。")),
				pThis->m_Timeout);

			if (pThis->m_hMainThread != nullptr) {
				::CancelSynchronousIo(pThis->m_hMainThread);
			}

			pThis->Finalize();

			::ExitProcess(-1);
		}
	}

	return 0;
}

#endif // WATCH_EXIT



HICON CAppMain::m_hicoApp = nullptr;
HICON CAppMain::m_hicoAppSmall = nullptr;


CAppMain::CAppMain()
	: SideBar(&CommandManager)
	, ChannelDisplay(&EPGDatabase)

	, Epg(EPGDatabase, EventSearchOptions)

	, OSDManager(&OSDOptions)
	, StatusOptions(&StatusView)
	, SideBarOptions(&SideBar, &ZoomOptions)
	, ProgramGuideOptions(&Epg.ProgramGuide, &PluginManager)
	, PluginOptions(&PluginManager)
	, TSProcessorOptions(TSProcessorManager)
	, FeaturedEvents(EventSearchOptions)
{
	UICore.SetSkin(&MainWindow);

	AppEventManager.AddEventHandler(&PluginManager);

	StreamInfo.SetEventHandler(&m_StreamInfoEventHandler);
	CaptureWindow.SetEventHandler(&m_CaptureWindowEventHandler);
}


CAppMain::~CAppMain()
{
	if (m_hicoApp != nullptr) {
		::DestroyIcon(m_hicoApp);
		m_hicoApp = nullptr;
	}
	if (m_hicoAppSmall != nullptr) {
		::DestroyIcon(m_hicoAppSmall);
		m_hicoAppSmall = nullptr;
	}
}


HINSTANCE CAppMain::GetInstance() const
{
	return m_hInst;
}


HINSTANCE CAppMain::GetResourceInstance() const
{
	return m_hInstResources != nullptr ? m_hInstResources : m_hInst;
}


bool CAppMain::LoadLanguageResources(bool fEnglish)
{
	if (!fEnglish) {
		if (m_hInstResources != nullptr) {
			::FreeLibrary(m_hInstResources);
			m_hInstResources = nullptr;
		}
		return false;
	}

	if (m_hInstResources != nullptr)
		return true;

	TCHAR szDirectory[MAX_PATH];
	if (!GetAppDirectory(szDirectory))
		return false;

	String Path = szDirectory;
	Path += TEXT("\\TVTest.en-US.dll");

	m_hInstResources = ::LoadLibraryEx(Path.c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE);

	return m_hInstResources != nullptr;
}


bool CAppMain::GetAppFilePath(String *pPath) const
{
	if (pPath == nullptr)
		return false;

	TCHAR szPath[MAX_PATH];
	const DWORD Length = ::GetModuleFileName(nullptr, szPath, MAX_PATH);
	if ((Length == 0) || (Length >= MAX_PATH)) {
		pPath->clear();
		return false;
	}

	pPath->assign(szPath);

	return true;
}


bool CAppMain::GetAppDirectory(String *pDirectory) const
{
	if (pDirectory == nullptr)
		return false;

	TCHAR szDir[MAX_PATH];
	const DWORD Length = ::GetModuleFileName(nullptr, szDir, MAX_PATH);
	if ((Length == 0) || (Length >= MAX_PATH)) {
		pDirectory->clear();
		return false;
	}

	::PathRemoveFileSpec(szDir);

	pDirectory->assign(szDir);

	return true;
}


bool CAppMain::GetAppDirectory(LPTSTR pszDirectory) const
{
	if (pszDirectory == nullptr)
		return false;

	const DWORD Length = ::GetModuleFileName(nullptr, pszDirectory, MAX_PATH);
	if ((Length == 0) || (Length >= MAX_PATH)) {
		pszDirectory[0] = _T('\0');
		return false;
	}

	::PathRemoveFileSpec(pszDirectory);

	return true;
}


bool CAppMain::IsFirstExecute() const
{
	return m_fFirstExecute;
}


void CAppMain::DetermineIniFileName()
{
	TCHAR szModuleFileName[MAX_PATH];

	::GetModuleFileName(nullptr, szModuleFileName, MAX_PATH);

	if (CmdLineOptions.m_IniFileName.empty()) {
		m_IniFileName = szModuleFileName;
		m_IniFileName.RenameExtension(TEXT(".ini"));
	} else if (PathUtil::IsRelative(CmdLineOptions.m_IniFileName)) {
		CFilePath Dir(szModuleFileName);
		Dir.RemoveFileName();
		PathUtil::RelativeToAbsolute(
			&m_IniFileName, Dir, CmdLineOptions.m_IniFileName);
	} else {
		m_IniFileName = CmdLineOptions.m_IniFileName;
	}
}


void CAppMain::Initialize()
{
	TCHAR szModuleFileName[MAX_PATH];

	::GetModuleFileName(nullptr, szModuleFileName, MAX_PATH);

	DetermineIniFileName();

	m_FavoritesFileName = szModuleFileName;
	m_FavoritesFileName.RenameExtension(TEXT(".tvfavorites"));

	const bool fExists = m_IniFileName.IsFileExists();
	bool fShowInitialSettings = false;
	if (fExists) {
		CSettings IniSettings;
		if (IniSettings.Open(m_IniFileName.c_str(), CSettings::OpenFlag::Read)
				&& IniSettings.SetSection(TEXT("Settings"))) {
			IniSettings.Read(TEXT("ShowInitialSettings"), &fShowInitialSettings);
		}
	}
	m_fFirstExecute =
		fShowInitialSettings || (!fExists && CmdLineOptions.m_IniFileName.empty());
	if (fExists) {
		// The language DLL is not loaded yet; this one line stays English.
		AddLog(TEXT("Loading the settings..."));
		LoadSettings();
	}
	LoadLanguageResources(GeneralOptions.GetLanguage() == CGeneralOptions::LANGUAGE_ENGLISH);

	// Must be set before the first stream or the stored guide is loaded.
	ApplyRegionProfile();
}


void CAppMain::Finalize()
{
#ifdef WATCH_EXIT
	CAppTerminator Terminator(*this);
	if (m_ExitTimeout != 0)
		Terminator.BeginWatching(m_ExitTimeout);
#define FINALIZE_CONTINUE Terminator.Continue();
#else
#define FINALIZE_CONTINUE
#endif

	RecordManager.Terminate();

	TaskTrayManager.Finalize();
	ChannelMenu.Destroy();
	FavoritesMenu.Destroy();
	MainMenu.Destroy();
	Accelerator.Finalize();
	ControllerManager.DeleteAllControllers();
	TaskbarManager.Finalize();
	Epg.ProgramGuideFrame.Destroy();
	NotifyBalloonTip.Finalize();

	Core.SaveCurrentChannel();

	FINALIZE_CONTINUE

	CoreEngine.Close();
	CoreEngine.SetLogger(nullptr);

	FINALIZE_CONTINUE

	if (!CmdLineOptions.m_fNoPlugin)
		PluginOptions.StorePluginOptions();
	PluginManager.FreePlugins();

	FINALIZE_CONTINUE

	// 終了時の負荷で他のプロセスの録画がドロップすることがあるらしい...
	::SetPriorityClass(::GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);

	if (!CmdLineOptions.m_fNoEpg) {
		EpgOptions.SaveEpgFile(&EPGDatabase);
	}

	FINALIZE_CONTINUE

	EpgOptions.SaveLogoFile();
	EpgOptions.Finalize();

#ifdef WATCH_EXIT
	Terminator.EndWatching();
#endif

	if (FavoritesManager.GetModified())
		FavoritesManager.Save(m_FavoritesFileName.c_str());

	AddLog(GetUIStringCached(60619, TEXT("設定を保存しています...")));
	SaveSettings(SaveSettingsFlag::Status | (m_fInitialSettings ? SaveSettingsFlag::Options : SaveSettingsFlag::None));
}


void CAppMain::Exit()
{
	UICore.DoCommandAsync(CM_EXIT);
}


bool CAppMain::LoadSettings()
{
	CSettings &Settings = m_Settings;

	if (!Settings.Open(m_IniFileName.c_str(), CSettings::OpenFlag::Read | CSettings::OpenFlag::WriteVolatile)) {
		AddLog(CLogItem::LogType::Error, GetUIString(60614, TEXT("設定ファイル \"{}\" を開けません。")), m_IniFileName);
		return false;
	}

	if (!CmdLineOptions.m_IniValueList.empty()) {
		for (const auto &Entry : CmdLineOptions.m_IniValueList) {
			TRACE(
				TEXT("Override INI entry : [{}] {}={}\n"),
				Entry.Section, Entry.Name, Entry.Value);
			if (Settings.SetSection(Entry.Section.empty() ? TEXT("Settings") : Entry.Section.c_str())) {
				Settings.Write(Entry.Name.c_str(), Entry.Value);
			}
		}
	}

	if (Settings.SetSection(TEXT("Settings"))) {
		int Value;
		TCHAR szText[MAX_PATH];
		int Left, Top, Width, Height;
		bool f;

		Settings.Read(TEXT("EnablePlay"), &m_fEnablePlaybackOnStart);
		if (Settings.Read(TEXT("Volume"), &Value))
			CoreEngine.SetVolume(std::clamp(Value, 0, CCoreEngine::MAX_VOLUME));
		int Gain = 100, SurroundGain;
		Settings.Read(TEXT("VolumeNormalizeLevel"), &Gain);
		if (!Settings.Read(TEXT("SurroundGain"), &SurroundGain))
			SurroundGain = Gain;
		CoreEngine.SetAudioGainControl(Gain, SurroundGain);
		Settings.Read(TEXT("ShowInfoWindow"), &Panel.fShowPanelWindow);
		if (Settings.Read(TEXT("OptionPage"), &Value))
			m_OptionDialog.SetCurrentPage(Value);

		if (Settings.Read(TEXT("RecOptionFileName"), szText, MAX_PATH) && szText[0] != '\0')
			RecordManager.SetFileName(szText);
		/*
		if (Settings.Read(TEXT("RecOptionExistsOperation"), &Value))
			RecordManager.SetFileExistsOperation(static_cast<CRecordManager::FileExistsOperation>(Value));
		*/
		/*
		if (Settings.Read(TEXT("RecOptionStopTimeSpec"), &f))
			RecordManager.SetStopTimeSpec(f);
		unsigned int Time;
		if (Settings.Read(TEXT("RecOptionStopTime"), &Time))
			RecordManager.SetStopTime(Time);
		*/

		Panel.Frame.GetPosition(&Left, &Top, &Width, &Height);
		Settings.Read(TEXT("InfoLeft"), &Left);
		Settings.Read(TEXT("InfoTop"), &Top);
		Settings.Read(TEXT("InfoWidth"), &Width);
		Settings.Read(TEXT("InfoHeight"), &Height);
		Panel.Frame.SetPosition(Left, Top, Width, Height);
		Panel.Frame.MoveToMonitorInside();
		if (Settings.Read(TEXT("PanelFloating"), &f))
			Panel.Frame.SetFloating(f);
		if (Settings.Read(TEXT("PanelDockingWidth"), &Value))
			Panel.Frame.SetDockingWidth(Value);
		if (Settings.Read(TEXT("PanelDockingHeight"), &Value))
			Panel.Frame.SetDockingHeight(Value);

		Epg.ProgramGuideFrame.GetPosition(&Left, &Top, &Width, &Height);
		Settings.Read(TEXT("ProgramGuideLeft"), &Left);
		Settings.Read(TEXT("ProgramGuideTop"), &Top);
		Settings.Read(TEXT("ProgramGuideWidth"), &Width);
		Settings.Read(TEXT("ProgramGuideHeight"), &Height);
		Epg.ProgramGuideFrame.SetPosition(Left, Top, Width, Height);
		Epg.ProgramGuideFrame.MoveToMonitorInside();
		if (Settings.Read(TEXT("ProgramGuideMaximized"), &f) && f)
			Epg.ProgramGuideFrame.SetMaximize(f);
		if (Settings.Read(TEXT("ProgramGuideAlwaysOnTop"), &f))
			Epg.ProgramGuideFrame.SetAlwaysOnTop(f);

		CaptureWindow.GetPosition(&Left, &Top, &Width, &Height);
		Settings.Read(TEXT("CapturePreviewLeft"), &Left);
		Settings.Read(TEXT("CapturePreviewTop"), &Top);
		Settings.Read(TEXT("CapturePreviewWidth"), &Width);
		Settings.Read(TEXT("CapturePreviewHeight"), &Height);
		CaptureWindow.SetPosition(Left, Top, Width, Height);
		CaptureWindow.MoveToMonitorInside();
		if (Settings.Read(TEXT("CaptureStatusBar"), &f))
			CaptureWindow.ShowStatusBar(f);

		StreamInfo.LoadSettings(Settings);

		CBasicDialog::Position Pos;
		if (Settings.Read(TEXT("OrganizeFavoritesLeft"), &Pos.x)
				&& Settings.Read(TEXT("OrganizeFavoritesTop"), &Pos.y)) {
			Settings.Read(TEXT("OrganizeFavoritesWidth"), &Pos.Width);
			Settings.Read(TEXT("OrganizeFavoritesHeight"), &Pos.Height);
			FavoritesManager.SetOrganizeDialogPos(Pos);
		}

		if (Settings.Read(TEXT("OptionDialogLeft"), &Pos.x)
				&& Settings.Read(TEXT("OptionDialogTop"), &Pos.y)) {
			Pos.Width = 0;
			Pos.Height = 0;
			Settings.Read(TEXT("OptionDialogWidth"), &Pos.Width);
			Settings.Read(TEXT("OptionDialogHeight"), &Pos.Height);
			m_OptionDialog.SetPosition(Pos);
		}

		Settings.Read(TEXT("ExitTimeout"), &m_ExitTimeout);
		Settings.Read(TEXT("IncrementUDPPort"), &m_fIncrementNetworkPort);

		MainWindow.ReadSettings(Settings);
		GeneralOptions.ReadSettings(Settings);
		RegionOptions.ReadSettings(Settings);
	JapanRegionOptions.ReadSettings(Settings);
		ViewOptions.ReadSettings(Settings);
		OSDOptions.ReadSettings(Settings);
		NotificationBarOptions.ReadSettings(Settings);
		PanelOptions.ReadSettings(Settings);
		PlaybackOptions.ReadSettings(Settings);
		VideoOptions.ReadSettings(Settings);
		AudioOptions.ReadSettings(Settings);
		RecordOptions.ReadSettings(Settings);
		CaptureOptions.ReadSettings(Settings);
		ControllerManager.ReadSettings(Settings);
		ChannelScan.ReadSettings(Settings);
		EpgOptions.ReadSettings(Settings);
		Logger.ReadSettings(Settings);
		ZoomOptions.ReadSettings(Settings);

		LoadLanguageResources(GeneralOptions.GetLanguage() == CGeneralOptions::LANGUAGE_ENGLISH);
	}

	StatusOptions.LoadSettings(Settings);
	SideBarOptions.LoadSettings(Settings);
	MenuOptions.LoadSettings(Settings);
	ColorSchemeOptions.LoadSettings(Settings);
	DriverOptions.LoadSettings(Settings);
	ProgramGuideOptions.LoadSettings(Settings);
	Epg.ProgramGuideFrameSettings.LoadSettings(Settings);
	PluginOptions.LoadSettings(Settings);
	TaskbarOptions.LoadSettings(Settings);
	RecentChannelList.LoadSettings(Settings);
	Panel.InfoPanel.LoadSettings(Settings);
	Panel.ProgramListPanel.LoadSettings(Settings);
	Panel.ChannelPanel.LoadSettings(Settings);
	Panel.CaptionPanel.LoadSettings(Settings);
	PanAndScanOptions.LoadSettings(Settings);
	HomeDisplay.LoadSettings(Settings);
	NetworkDefinition.LoadSettings(Settings);
	TSProcessorOptions.LoadSettings(Settings);
	FeaturedEvents.LoadSettings(Settings);
	TaskbarManager.LoadSettings(Settings);
	VideoDecoderOptions.LoadSettings(Settings);

	return true;
}


bool CAppMain::SaveSettings(SaveSettingsFlag Flags)
{
	CSettings Settings;
	if (!Settings.Open(m_IniFileName.c_str(), CSettings::OpenFlag::Write)) {
		TCHAR szMessage[64 + MAX_PATH];
		StringVFormat(
			szMessage,
			GetUIStringCached(60614, TEXT("設定ファイル \"{}\" を開けません。")),
			m_IniFileName);
		AddLogRaw(CLogItem::LogType::Error, szMessage);
		if (!Core.IsSilent())
			UICore.GetSkin()->ShowErrorMessage(szMessage);
		return false;
	}

	if (Settings.SetSection(TEXT("Settings"))) {
		Settings.Write(TEXT("Version"), VERSION_TEXT);
		if (m_fInitialSettings)
			Settings.DeleteValue(TEXT("ShowInitialSettings"));

		if (!!(Flags & SaveSettingsFlag::Status)) {
			int Left, Top, Width, Height;
			CBasicDialog::Position Pos;

			Settings.Write(TEXT("EnablePlay"), m_fEnablePlaybackOnStart);
			Settings.Write(TEXT("Volume"), CoreEngine.GetVolume());
			int Gain, SurroundGain;
			CoreEngine.GetAudioGainControl(&Gain, &SurroundGain);
			Settings.Write(TEXT("VolumeNormalizeLevel"), Gain);
			Settings.Write(TEXT("SurroundGain"), SurroundGain);
			Settings.Write(TEXT("ShowInfoWindow"), Panel.fShowPanelWindow);
			Settings.Write(TEXT("OptionPage"), m_OptionDialog.GetCurrentPage());

			if (RecordManager.GetFileName() != nullptr)
				Settings.Write(TEXT("RecOptionFileName"), RecordManager.GetFileName());
			/*
			Settings.Write(TEXT("RecOptionExistsOperation"), RecordManager.GetFileExistsOperation());
			*/
			/*
			Settings.Write(TEXT("RecOptionStopTimeSpec"), RecordManager.GetStopTimeSpec());
			Settings.Write(TEXT("RecOptionStopTime"), RecordManager.GetStopTime());
			*/

			Panel.Frame.GetPosition(&Left, &Top, &Width, &Height);
			Settings.Write(TEXT("InfoLeft"), Left);
			Settings.Write(TEXT("InfoTop"), Top);
			Settings.Write(TEXT("InfoWidth"), Width);
			Settings.Write(TEXT("InfoHeight"), Height);
			Settings.Write(TEXT("PanelFloating"), Panel.Frame.GetFloating());
			Settings.Write(TEXT("PanelDockingWidth"), Panel.Frame.GetDockingWidth());
			Settings.Write(TEXT("PanelDockingHeight"), Panel.Frame.GetDockingHeight());

			Epg.ProgramGuideFrame.GetPosition(&Left, &Top, &Width, &Height);
			Settings.Write(TEXT("ProgramGuideLeft"), Left);
			Settings.Write(TEXT("ProgramGuideTop"), Top);
			Settings.Write(TEXT("ProgramGuideWidth"), Width);
			Settings.Write(TEXT("ProgramGuideHeight"), Height);
			Settings.Write(TEXT("ProgramGuideMaximized"), Epg.ProgramGuideFrame.GetMaximize());
			Settings.Write(TEXT("ProgramGuideAlwaysOnTop"), Epg.ProgramGuideFrame.GetAlwaysOnTop());

			CaptureWindow.GetPosition(&Left, &Top, &Width, &Height);
			Settings.Write(TEXT("CapturePreviewLeft"), Left);
			Settings.Write(TEXT("CapturePreviewTop"), Top);
			Settings.Write(TEXT("CapturePreviewWidth"), Width);
			Settings.Write(TEXT("CapturePreviewHeight"), Height);
			Settings.Write(TEXT("CaptureStatusBar"), CaptureWindow.IsStatusBarVisible());

			StreamInfo.SaveSettings(Settings);

			if (FavoritesManager.IsOrganizeDialogPosSet()) {
				FavoritesManager.GetOrganizeDialogPos(&Pos);
				Settings.Write(TEXT("OrganizeFavoritesLeft"), Pos.x);
				Settings.Write(TEXT("OrganizeFavoritesTop"), Pos.y);
				Settings.Write(TEXT("OrganizeFavoritesWidth"), Pos.Width);
				Settings.Write(TEXT("OrganizeFavoritesHeight"), Pos.Height);
			}

			if (m_OptionDialog.IsPositionSet()) {
				m_OptionDialog.GetPosition(&Pos);
				Settings.Write(TEXT("OptionDialogLeft"), Pos.x);
				Settings.Write(TEXT("OptionDialogTop"), Pos.y);
				if (Pos.Width > 0)
					Settings.Write(TEXT("OptionDialogWidth"), Pos.Width);
				if (Pos.Height > 0)
					Settings.Write(TEXT("OptionDialogHeight"), Pos.Height);
			}

			//Settings.Write(TEXT("ExitTimeout"), m_ExitTimeout);
			//Settings.Write(TEXT("IncrementUDPPort"), m_fIncrementNetworkPort);

			MainWindow.WriteSettings(Settings);
		}
	}

	static const struct {
		CSettingsBase *pSettings;
		bool fHasStatus;
	} SettingsList[] = {
		{&GeneralOptions,                true},
		{&RegionOptions,                 false},
		{&JapanRegionOptions,            false},
		{&StatusOptions,                 true},
		{&SideBarOptions,                true},
		{&PanelOptions,                  true},
		{&DriverOptions,                 true},
		{&VideoOptions,                  false},
		{&AudioOptions,                  false},
		{&PlaybackOptions,               true},
		{&RecordOptions,                 true},
		{&CaptureOptions,                true},
		{&PluginOptions,                 true},
		{&ViewOptions,                   false},
		{&OSDOptions,                    false},
		{&NotificationBarOptions,        false},
		{&MenuOptions,                   false},
		{&ColorSchemeOptions,            false},
		{&OperationOptions,              false},
		{&Accelerator,                   false},
		{&ControllerManager,             false},
		{&ChannelScan,                   false},
		{&EpgOptions,                    false},
		{&ProgramGuideOptions,           true},
		{&TSProcessorOptions,            true},
		{&TaskbarOptions,                false},
		{&VideoDecoderOptions,           true},
		{&Logger,                        false},
		//{&ZoomOptions,                   false},
		//{&PanAndScanOptions,             false},
		{&Epg.ProgramGuideFrameSettings, true},
		{&HomeDisplay,                   true},
		{&FeaturedEvents,                true},
	};

	for (size_t i = 0; i < lengthof(SettingsList); i++) {
		CSettingsBase *pSettings = SettingsList[i].pSettings;
		if ((!!(Flags & SaveSettingsFlag::Options) && pSettings->IsChanged())
				|| (!!(Flags & SaveSettingsFlag::Status) && SettingsList[i].fHasStatus)) {
			if (pSettings->SaveSettings(Settings))
				pSettings->ClearChanged();
		}
	}

	if (!!(Flags & SaveSettingsFlag::Status)) {
		RecentChannelList.SaveSettings(Settings);
		Panel.InfoPanel.SaveSettings(Settings);
		Panel.ProgramListPanel.SaveSettings(Settings);
		Panel.ChannelPanel.SaveSettings(Settings);
		Panel.CaptionPanel.SaveSettings(Settings);
		TaskbarManager.SaveSettings(Settings);
	}

	return true;
}


int CAppMain::Main(HINSTANCE hInstance, LPCTSTR pszCmdLine, int nCmdShow)
{
	m_hInst = hInstance;

	// コマンドラインの解析
	if (pszCmdLine[0] != _T('\0')) {
		// Not the cached lookup: the language DLL is not loaded yet.
		AddLog(GetUIString(60615, TEXT("コマンドラインオプション : {}")), pszCmdLine);

		CmdLineOptions.Parse(pszCmdLine);

		if (CmdLineOptions.m_TvRockDID >= 0)
			CmdLineOptions.m_fSilent = true;
		if (CmdLineOptions.m_fSilent)
			Core.SetSilent(true);
		if (CmdLineOptions.m_fTray)
			CmdLineOptions.m_fMinimize = true;

		if (CmdLineOptions.m_fProgramGuideOnly) {
			CmdLineOptions.m_fShowProgramGuide = true;
			CmdLineOptions.m_fStandby = true;
		}
	}

	// After a restart, wait for the old copy to save the ini before anything reads it.
	if (CmdLineOptions.m_RestartWaitProcessId != 0) {
		const HANDLE hOldProcess = ::OpenProcess(
			SYNCHRONIZE, FALSE, CmdLineOptions.m_RestartWaitProcessId);
		if (hOldProcess != nullptr) {
			const DWORD WaitResult = ::WaitForSingleObject(hOldProcess, 10000);
			::CloseHandle(hOldProcess);
			if (WaitResult == WAIT_OBJECT_0)
				AddLog(TEXT("Restart: the previous instance has ended."));
			else
				AddLog(TEXT("Restart: the previous instance did not end within 10 s."));
		}
	}

	DetermineIniFileName();
	InstallCrashReporter(
		::GetPrivateProfileIntW(TEXT("Settings"), TEXT("CrashReporter"), 0, m_IniFileName.c_str()) != 0);

	AppCommand.RegisterDefaultCommands();

	Initialize();

	CAppMutex AppMutex(true);

	if (CmdLineOptions.m_fJumpList && TaskbarOptions.GetJumpListKeepSingleTask())
		CmdLineOptions.m_fSingleTask = true;

	// 複数起動のチェック
	if (AppMutex.AlreadyExists()
			&& (GeneralOptions.GetKeepSingleTask() || CmdLineOptions.m_fSingleTask)) {
		AddLog(GetUIStringCached(60620, TEXT("複数起動が禁止されています。")));
		CTVTestWindowFinder Finder;
		const HWND hwnd = Finder.FindCommandLineTarget();
		if (::IsWindow(hwnd)) {
			if (!SendInterprocessMessage(
						hwnd, PROCESS_MESSAGE_EXECUTE,
						pszCmdLine, (::lstrlen(pszCmdLine) + 1) * sizeof(TCHAR))) {
				AddLog(CLogItem::LogType::Error, GetUIStringCached(60621, TEXT("既存のプロセスにメッセージを送信できません。")));
			}
			return 0;
		}
		if (!CmdLineOptions.m_fSingleTask) {
			if (!Core.IsSilent()) {
				const String Message =
					String(APP_NAME) + GetUIStringCached(61006,
						TEXT(" は既に起動しています。\n")
						TEXT("ウィンドウが見当たらない場合はタスクマネージャに隠れていますので\n")
						TEXT("強制終了させてください。"));
				::MessageBox(
					nullptr,
					Message.c_str(),
					APP_NAME,
					MB_OK | MB_ICONEXCLAMATION);
			}
			return 0;
		}
	}

	// コモンコントロールの初期化
	{
		INITCOMMONCONTROLSEX iccex;

		iccex.dwSize = sizeof(INITCOMMONCONTROLSEX);
		iccex.dwICC =
			ICC_UPDOWN_CLASS |
			ICC_BAR_CLASSES |
			ICC_LISTVIEW_CLASSES |
			ICC_TREEVIEW_CLASSES |
			ICC_DATE_CLASSES |
			ICC_PROGRESS_CLASS |
			ICC_TAB_CLASSES;
		::InitCommonControlsEx(&iccex);
	}

	// Buffered paint の初期化
	CBufferedPaint::Initialize();

	// BonDriver の検索
	{
		String Directory;
		CoreEngine.GetDriverDirectoryPath(&Directory);
		DriverManager.Find(Directory.c_str());
	}
	// チューナー仕様定義の読み込み
	{
		TCHAR szTunerSpecFileName[MAX_PATH];
		::GetModuleFileName(nullptr, szTunerSpecFileName, lengthof(szTunerSpecFileName));
		::PathRenameExtension(szTunerSpecFileName, TEXT(".tuner.ini"));
		if (::PathFileExists(szTunerSpecFileName)) {
			AddLog(GetUIStringCached(60622, TEXT("チューナー仕様定義を \"{}\" から読み込みます...")), szTunerSpecFileName);
			DriverManager.LoadTunerSpec(szTunerSpecFileName);
		}
	}
	DriverOptions.Initialize(&DriverManager);

	// スタイル設定の読み込み
	{
		TCHAR szStyleFileName[MAX_PATH];
		if (!CmdLineOptions.m_StyleFileName.empty()) {
			GetAbsolutePath(CmdLineOptions.m_StyleFileName.c_str(), szStyleFileName);
		} else {
			::GetModuleFileName(nullptr, szStyleFileName, lengthof(szStyleFileName));
			::PathRenameExtension(szStyleFileName, TEXT(".style.ini"));
		}
		if (::PathFileExists(szStyleFileName)) {
			AddLog(GetUIStringCached(60623, TEXT("スタイル設定を \"{}\" から読み込みます...")), szStyleFileName);
			StyleManager.Load(szStyleFileName);
		}
	}

	if (StyleManager.IsUseDarkMenu())
		SetAppAllowDarkMode(true);

	// 初期設定ダイアログを表示するか
	m_fInitialSettings =
		CmdLineOptions.m_fInitialSettings
		|| (m_fFirstExecute && CmdLineOptions.m_DriverName.empty());

	GraphicsCore.Initialize();

	String DriverFileName;

	// 初期設定ダイアログの表示
	if (m_fInitialSettings) {
		CInitialSettings InitialSettings(&DriverManager, m_fFirstExecute);

		if (!InitialSettings.Show(nullptr))
			return 0;
		DriverFileName = InitialSettings.GetDriverFileName();
		// Leave the saved type as it is. On Last used, the choice here becomes the
		// last used driver, so the first start opens it and later starts follow the
		// driver that was used last. A default the user set in Settings still counts.
		if (GeneralOptions.GetDefaultDriverType() == CGeneralOptions::DefaultDriverType::Last
				&& !DriverFileName.empty()) {
			GeneralOptions.SetLastDriverName(DriverFileName.c_str());
			GeneralOptions.SetChanged();
		}
		VideoOptions.SetMpeg2DecoderName(InitialSettings.GetMpeg2DecoderName());
		VideoOptions.SetH264DecoderName(InitialSettings.GetH264DecoderName());
		VideoOptions.SetH265DecoderName(InitialSettings.GetH265DecoderName());
		VideoOptions.SetVideoRendererType(InitialSettings.GetVideoRenderer());
		VideoOptions.SetChanged();
		RecordOptions.SetSaveFolder(InitialSettings.GetRecordFolder());
		RecordOptions.SetChanged();

		// Save first: the data broadcast plugin reads these from the ini on the first run.
		GeneralOptions.SetLanguage(InitialSettings.GetLanguage());
		GeneralOptions.SetChanged();
		RegionOptions.SetRegion(InitialSettings.GetRegion());
		LoadLanguageResources(
			GeneralOptions.GetLanguage() == CGeneralOptions::LANGUAGE_ENGLISH);
		ApplyRegionProfile();
		if (!SaveSettings(SaveSettingsFlag::Options))
			return 0;
	} else if (!CmdLineOptions.m_DriverName.empty()) {
		DriverFileName = CmdLineOptions.m_DriverName;
	} else if (!CmdLineOptions.m_fNoDriver) {
		GeneralOptions.GetFirstDriverName(&DriverFileName);
	}

	// 各ウィンドウの初期化
	CMainWindow::Initialize(m_hInst);
	CViewWindow::Initialize(m_hInst);
	CVideoContainerWindow::Initialize(m_hInst);
	CStatusView::Initialize(m_hInst);
	CSideBar::Initialize(m_hInst);
	Layout::CLayoutBase::Initialize(m_hInst);
	CTitleBar::Initialize(m_hInst);
	CPanelFrame::Initialize(m_hInst);
	CPanelForm::Initialize(m_hInst);
	CInformationPanel::Initialize(m_hInst);
	CProgramListPanel::Initialize(m_hInst);
	CChannelPanel::Initialize(m_hInst);
	CControlPanel::Initialize(m_hInst);
	CCaptionPanel::Initialize(m_hInst);
	CProgramGuide::Initialize(m_hInst);
	CProgramGuideFrame::Initialize(m_hInst);
	CProgramGuideDisplay::Initialize(m_hInst);
	CCaptureWindow::Initialize(m_hInst);
	CPseudoOSD::Initialize(m_hInst);
	CNotificationBar::Initialize(m_hInst);
	CEventInfoPopup::Initialize(m_hInst);
	CDropDownMenu::Initialize(m_hInst);
	CHomeDisplay::Initialize(m_hInst);
	CChannelDisplay::Initialize(m_hInst);

	// ウィンドウ位置とサイズの設定
	if (CmdLineOptions.m_fMaximize)
		MainWindow.SetMaximize(true);
	{
		int Left, Top, Width, Height;
		MainWindow.GetPosition(&Left, &Top, &Width, &Height);
		if (CmdLineOptions.m_WindowLeft != CCommandLineOptions::INVALID_WINDOW_POS)
			Left = CmdLineOptions.m_WindowLeft;
		if (CmdLineOptions.m_WindowTop != CCommandLineOptions::INVALID_WINDOW_POS)
			Top = CmdLineOptions.m_WindowTop;
		if (CmdLineOptions.m_WindowWidth > 0)
			Width = CmdLineOptions.m_WindowWidth;
		if (CmdLineOptions.m_WindowHeight > 0)
			Height = CmdLineOptions.m_WindowHeight;
		MainWindow.SetPosition(Left, Top, Width, Height);
	}

	ColorSchemeOptions.SetEventHandler(&UICore);
	ColorSchemeOptions.ApplyColorScheme();

	if (CmdLineOptions.m_fNoTSProcessor)
		CoreEngine.EnableTSProcessor(false);
	CoreEngine.SetNoEpg(CmdLineOptions.m_fNoEpg);

	CoreEngine.CreateFilters();

	LibISDB::EPGDatabaseFilter *pEPGDatabaseFilter = CoreEngine.GetFilter<LibISDB::EPGDatabaseFilter>();
	if (pEPGDatabaseFilter != nullptr)
		pEPGDatabaseFilter->SetEPGDatabase(&EPGDatabase);

	if (nCmdShow == SW_SHOWMINIMIZED || nCmdShow == SW_SHOWMINNOACTIVE || nCmdShow == SW_MINIMIZE)
		CmdLineOptions.m_fMinimize = true;
	if (CmdLineOptions.m_fStandby && CmdLineOptions.m_fMinimize)
		CmdLineOptions.m_fMinimize = false;

	const bool fMinimizeToTray = CmdLineOptions.m_fTray || ViewOptions.GetMinimizeToTray();

	DWORD WindowStyle = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;
	DWORD WindowExStyle = 0;
	if (CmdLineOptions.m_fMinimize) {
		WindowStyle |= WS_MINIMIZE;
		WindowExStyle |= WS_EX_NOACTIVATE;
		if (!fMinimizeToTray)
			WindowExStyle |= WS_EX_APPWINDOW;
	}

	// ウィンドウの作成
	if (!MainWindow.Create(nullptr, WindowStyle, WindowExStyle)) {
		AddLog(CLogItem::LogType::Error, GetUIStringCached(60616, TEXT("ウィンドウが作成できません。")));
		if (!Core.IsSilent())
			MessageBox(nullptr, GetUIStringCached(60616, TEXT("ウィンドウが作成できません。")), nullptr, MB_OK | MB_ICONSTOP);
		return 0;
	}

	if (!CmdLineOptions.m_fStandby && !CmdLineOptions.m_fMinimize)
		MainWindow.Show(nCmdShow);

	GeneralOptions.Apply(COptions::UPDATE_ALL);

	TaskTrayManager.Initialize(MainWindow.GetHandle(), WM_APP_TRAYICON);
	TaskTrayManager.SetMinimizeToTray(fMinimizeToTray);
	if (CmdLineOptions.m_fMinimize) {
		MainWindow.InitMinimize();
		MainWindow.SetWindowExStyle(MainWindow.GetWindowExStyle() & ~(WS_EX_NOACTIVATE | WS_EX_APPWINDOW));
	}

	if (CmdLineOptions.m_fMpeg2 || CmdLineOptions.m_fH264 || CmdLineOptions.m_fH265) {
		CoreEngine.SetStreamTypePlayable(
			LibISDB::STREAM_TYPE_MPEG2_VIDEO, CmdLineOptions.m_fMpeg2);
		CoreEngine.SetStreamTypePlayable(
			LibISDB::STREAM_TYPE_H264, CmdLineOptions.m_fH264);
		CoreEngine.SetStreamTypePlayable(
			LibISDB::STREAM_TYPE_H265, CmdLineOptions.m_fH265);
	} else {
		CoreEngine.SetStreamTypePlayable(LibISDB::STREAM_TYPE_MPEG2_VIDEO, true);
		CoreEngine.SetStreamTypePlayable(LibISDB::STREAM_TYPE_H264, true);
		CoreEngine.SetStreamTypePlayable(LibISDB::STREAM_TYPE_H265, true);
	}
	CoreEngine.SetStreamTypePlayable(LibISDB::STREAM_TYPE_MPEG1_AUDIO, true);
	CoreEngine.SetStreamTypePlayable(LibISDB::STREAM_TYPE_MPEG2_AUDIO, true);
	CoreEngine.SetStreamTypePlayable(LibISDB::STREAM_TYPE_AAC, true);
	CoreEngine.SetStreamTypePlayable(LibISDB::STREAM_TYPE_AC3, true);

	if (CmdLineOptions.m_f1Seg || PlaybackOptions.Is1SegModeOnStartup())
		Core.Set1SegMode(true, false);
	CoreEngine.SetMinTimerResolution(PlaybackOptions.GetMinTimerResolution());

	RecordManager.SetRecorderFilter(&CoreEngine, CoreEngine.GetFilter<LibISDB::RecorderFilter>());

	ViewOptions.Apply(COptions::UPDATE_ALL);
	VideoOptions.Apply(COptions::UPDATE_ALL);
	PlaybackOptions.Apply(COptions::UPDATE_ALL);
	VideoDecoderOptions.ApplyVideoDecoderSettings();
	LibISDB::LogoDownloaderFilter *pLogoDownloader =
		CoreEngine.GetFilter<LibISDB::LogoDownloaderFilter>();
	if (pLogoDownloader != nullptr)
		pLogoDownloader->SetLogoHandler(&LogoManager);
	CoreEngine.SetLogger(&UICore);
	UICore.SetStatusBarTrace(true);
	RecordOptions.Apply(COptions::UPDATE_ALL);

	// プラグインの読み込み
	if (!CmdLineOptions.m_fNoPlugin) {
		TCHAR szPluginDir[MAX_PATH];
		std::vector<LPCTSTR> ExcludePlugins;

		CPlugin::SetMessageWindow(MainWindow.GetHandle(), WM_APP_PLUGINMESSAGE);
		StatusView.SetSingleText(GetUIStringCached(60624, TEXT("プラグインを読み込んでいます...")));
		if (!CmdLineOptions.m_PluginsDirectory.empty()) {
			GetAbsolutePath(CmdLineOptions.m_PluginsDirectory.c_str(), szPluginDir);
		} else {
			GetAppDirectory(szPluginDir);
			::PathAppend(szPluginDir, TEXT("Plugins"));
		}
		AddLog(GetUIStringCached(60625, TEXT("プラグインを \"{}\" から読み込みます...")), szPluginDir);
		if (CmdLineOptions.m_NoLoadPlugins.size() > 0) {
			for (const String &Plugin : CmdLineOptions.m_NoLoadPlugins)
				ExcludePlugins.push_back(Plugin.c_str());
		}
		PluginManager.LoadPlugins(szPluginDir, &ExcludePlugins);
	}

	AppCommand.RegisterDynamicCommands();
	CommandManager.AddCommandCustomizer(&ZoomOptions);
	CommandManager.AddCommandCustomizer(&PanAndScanOptions);

	if (!CmdLineOptions.m_fNoPlugin)
		PluginOptions.RestorePluginOptions();

	PluginManager.RegisterStatusItems();
	StatusOptions.ApplyItemList();
	PluginManager.SendStatusItemCreatedEvent();
	MainWindow.OnStatusBarInitialized();

	SideBarOptions.ApplyItemList();
	if (MainWindow.GetSideBarVisible()) {
		MainWindow.GetLayoutBase().SetContainerVisible(CONTAINER_ID_SIDEBAR, true);
		SideBar.Update();
	}

	CoreEngine.AddEventListener(&m_EngineEventListener);
	CoreEngine.BuildEngine();
	TSProcessorManager.OpenDefaultFilters();

	// BonDriver の読み込み
	CoreEngine.SetDriverFileName(DriverFileName.c_str());
	if (!CmdLineOptions.m_fNoDriver && !CmdLineOptions.m_fStandby) {
		if (CoreEngine.IsDriverSpecified()) {
			StatusView.SetSingleText(GetUIStringCached(60626, TEXT("BonDriverの読み込み中...")));
			if (Core.OpenAndInitializeTuner(
						Core.IsSilent() ?
							CAppCore::OpenTunerFlag::NoUI :
							CAppCore::OpenTunerFlag::RetryDialog)) {
				AppEventManager.OnTunerChanged();
			} else {
				Core.OnError(&CoreEngine, GetUIStringCached(60627, TEXT("BonDriverの初期化ができません。")));
			}
		} else {
			AddLog(GetUIStringCached(60628, TEXT("デフォルトのBonDriverはありません。")));
		}
	}

	// 再生の初期化
	LibISDB::ViewerFilter *pViewerFilter = CoreEngine.GetFilter<LibISDB::ViewerFilter>();
	if (pViewerFilter != nullptr)
		pViewerFilter->SetUseAudioRendererClock(PlaybackOptions.GetUseAudioRendererClock());
	CoreEngine.SetSPDIFOptions(AudioOptions.GetSpdifOptions());
	if (CmdLineOptions.m_Volume >= 0)
		CoreEngine.SetVolume(std::min(CmdLineOptions.m_Volume, CCoreEngine::MAX_VOLUME));
	if (PlaybackOptions.IsMuteOnStartUp() || CmdLineOptions.m_fMute)
		UICore.SetMute(true);

	// 一つのコーデックのみ指定されている場合、ver.0.8.xまでとの互換動作として先にフィルタグラフを構築
	if (!CmdLineOptions.m_fStandby && !CmdLineOptions.m_fNoDirectShow) {
		unsigned int StreamTypeFlags = 0;
		if (CmdLineOptions.m_fMpeg2)
			StreamTypeFlags |= 0x01;
		if (CmdLineOptions.m_fH264)
			StreamTypeFlags |= 0x02;
		if (CmdLineOptions.m_fH265)
			StreamTypeFlags |= 0x04;
		BYTE VideoStreamType = 0;
		switch (StreamTypeFlags) {
		case 0x01: VideoStreamType = LibISDB::STREAM_TYPE_MPEG2_VIDEO; break;
		case 0x02: VideoStreamType = LibISDB::STREAM_TYPE_H264;        break;
		case 0x04: VideoStreamType = LibISDB::STREAM_TYPE_H265;        break;
		}
		if (VideoStreamType != 0)
			UICore.InitializeViewer(VideoStreamType);
	}

	const bool fEnablePlayback =
		!PlaybackOptions.GetRestorePlayStatus() || m_fEnablePlaybackOnStart;
	if (fEnablePlayback
			&& CoreEngine.IsViewerOpen()
			&& !CmdLineOptions.m_fNoView
			&& !CmdLineOptions.m_fMinimize) {
		UICore.EnableViewer(true);
	} else {
		MainWindow.EnablePlayback(
			fEnablePlayback
			&& !CmdLineOptions.m_fNoView
			&& !CmdLineOptions.m_fNoDirectShow);
	}

	if (CoreEngine.IsNetworkDriver()) {
		if (m_fIncrementNetworkPort) {
			CPortQuery PortQuery;
			WORD UDPPort =
				CmdLineOptions.m_UDPPort > 0 ? static_cast<uint16_t>(CmdLineOptions.m_UDPPort) :
				CoreEngine.IsUDPDriver() ? 1234_u16 : 2230_u16;

			StatusView.SetSingleText(GetUIStringCached(60629, TEXT("空きポートを検索しています...")));
			PortQuery.Query(MainWindow.GetHandle(), &UDPPort, CoreEngine.IsUDPDriver() ? 1243 : 2239);
			CmdLineOptions.m_UDPPort = UDPPort;
		}
	}

	StatusView.SetSingleText(GetUIStringCached(60630, TEXT("チャンネル設定を読み込んでいます...")));
	Core.InitializeChannel();

	StatusView.SetSingleText(GetUIStringCached(60631, TEXT("ロゴを読み込んでいます...")));
	EpgOptions.LoadLogoFile();

	{
		TCHAR szDRCSMapName[MAX_PATH];

		GetAppDirectory(szDRCSMapName);
		::PathAppend(szDRCSMapName, TEXT("DRCSMap.ini"));
		if (::PathFileExists(szDRCSMapName)) {
			StatusView.SetSingleText(GetUIStringCached(60632, TEXT("DRCSマップを読み込んでいます...")));
			Panel.CaptionPanel.LoadDRCSMap(szDRCSMapName);
		}
	}

	{
		TCHAR szSearchFileName[MAX_PATH];

		::GetModuleFileName(nullptr, szSearchFileName, lengthof(szSearchFileName));
		::PathRenameExtension(szSearchFileName, TEXT(".search.ini"));
		if (::PathFileExists(szSearchFileName)) {
			StatusView.SetSingleText(GetUIStringCached(60633, TEXT("キーワード検索設定を読み込んでいます...")));
			KeywordSearch.Load(szSearchFileName);
		}
	}

	MainWindow.OnStatusBarTraceEnd();
	UICore.SetStatusBarTrace(false);

	MainWindow.CreatePanel();
	if (Panel.fShowPanelWindow
			&& (!Panel.IsFloating()
				|| (!CmdLineOptions.m_fStandby && !CmdLineOptions.m_fMinimize))) {
		Panel.Frame.SetPanelVisible(true, true);
		Panel.Frame.Update();
	}

	if (!CmdLineOptions.m_fNoEpg) {
		EpgOptions.LoadEpgFile(
			&EPGDatabase, &EpgLoadEventHandler,
			CEpgOptions::EpgFileLoadFlag::AllData);
	}

	ApplyEventInfoFont();

	if (CmdLineOptions.m_fFullscreen)
		UICore.SetFullscreen(true);

	CDriverManager::TunerSpec DriverSpec;
	const bool fFileDriver =
		!DriverFileName.empty()
		&& DriverManager.GetTunerSpec(DriverFileName.c_str(), &DriverSpec)
		&& !!(DriverSpec.Flags & CDriverManager::TunerSpec::Flag::File);

	// 初期チャンネルを設定する
	if (CoreEngine.IsSourceOpen()) {
		if (CoreEngine.IsNetworkDriver()) {
			const int FirstPort = CoreEngine.IsUDPDriver() ? 1234 : 2230;
			int Port = FirstPort;
			if (static_cast<int>(CmdLineOptions.m_UDPPort) >= FirstPort && static_cast<int>(CmdLineOptions.m_UDPPort) < FirstPort + 10)
				Port = CmdLineOptions.m_UDPPort;
			else if (RestoreChannelInfo.Channel >= 0 && RestoreChannelInfo.Channel < 10)
				Port = FirstPort + RestoreChannelInfo.Channel;
			Core.SetChannel(0, Port - FirstPort, CmdLineOptions.m_ServiceID);
			if (CmdLineOptions.m_ControllerChannel > 0)
				Core.SetCommandLineChannel(&CmdLineOptions);
		} else if (m_fFirstExecute
				&& !fFileDriver
				&& ChannelManager.GetFileAllChannelList()->NumChannels() == 0) {
			if (MainWindow.ShowMessage(
						GetUIStringCached(60997,
							TEXT("最初にチャンネルスキャンを行うことをおすすめします。\r\n")
							TEXT("今すぐチャンネルスキャンを行いますか?")),
						GetUIStringCached(60634, TEXT("チャンネルスキャンの確認")),
						MB_YESNO | MB_ICONINFORMATION) == IDYES) {
				ShowOptionDialog(MainWindow.GetHandle(), COptionDialog::PAGE_CHANNELSCAN);
			}
		} else if (CmdLineOptions.IsChannelSpecified()) {
			Core.SetCommandLineChannel(&CmdLineOptions);
		} else if (RestoreChannelInfo.Space >= 0
				&& RestoreChannelInfo.Channel >= 0) {
			Core.RestoreChannel();
		} else {
			const LibISDB::BonDriverSourceFilter *pSourceFilter =
				CoreEngine.GetFilter<LibISDB::BonDriverSourceFilter>();
			if (pSourceFilter != nullptr) {
				const int CurSpace = static_cast<int>(pSourceFilter->GetCurSpace());
				const int CurChannel = static_cast<int>(pSourceFilter->GetCurChannel());
				if (CurSpace >= 0 && CurChannel >= 0) {
					const CChannelList *pList = ChannelManager.GetCurrentChannelList();
					const int i = pList->FindByIndex(CurSpace, CurChannel);
					if (i >= 0)
						Core.SwitchChannel(i);
				}
			}
		}
	}

	if (CmdLineOptions.m_fStandby)
		MainWindow.InitStandby();

	if (CmdLineOptions.m_fRecord)
		Core.CommandLineRecord(&CmdLineOptions);
	if (CmdLineOptions.m_fExitOnRecordEnd)
		Core.SetExitOnRecordingStop(true);

	if (Panel.fShowPanelWindow && Panel.Form.GetCurPageID() == PANEL_ID_CHANNEL)
		Panel.ChannelPanel.SetChannelList(ChannelManager.GetCurrentChannelList(), false);

	Accelerator.Initialize(UICore.GetMainWindow(), &MainMenu, m_Settings, &CommandManager);
	OperationOptions.Initialize(m_Settings, &CommandManager);

	m_Settings.Close();

	FavoritesManager.Load(m_FavoritesFileName.c_str());

	// EPG番組表の表示
	if (CmdLineOptions.m_fShowProgramGuide)
		ShowProgramGuideByCommandLine(CmdLineOptions);

	if (CmdLineOptions.m_fHomeDisplay) {
		UICore.DoCommandAsync(CM_HOMEDISPLAY);
	} else if (CmdLineOptions.m_fChannelDisplay) {
		UICore.DoCommandAsync(CM_CHANNELDISPLAY);
	}

	::SetFocus(MainWindow.GetHandle());

	{
		const HWND hwndForeground = ::GetForegroundWindow();
		if (hwndForeground != nullptr) {
			DWORD ProcessID = 0;
			::GetWindowThreadProcessId(hwndForeground, &ProcessID);
			if (ProcessID == ::GetCurrentProcessId())
				BroadcastControllerFocusMessage(nullptr, false, true);
		}
	}

	AppEventManager.OnStartupDone();

	// メッセージループ
	MSG msg;

	while (::GetMessage(&msg, nullptr, 0, 0) > 0) {
		// A third-party shell extension can throw out of a common dialog.
		try {
			if (HtmlHelpClass.PreTranslateMessage(&msg)
					|| UICore.ProcessDialogMessage(&msg))
				continue;
			if ((IsNoAcceleratorMessage(&msg)
						|| !Accelerator.TranslateMessage(MainWindow.GetHandle(), &msg))
					&& !ControllerManager.TranslateMessage(MainWindow.GetHandle(), &msg)) {
				::TranslateMessage(&msg);
				::DispatchMessage(&msg);
			}
		} catch (...) {
		}
	}

	return static_cast<int>(msg.wParam);
}


// アクセラレータにしないメッセージの判定
bool CAppMain::IsNoAcceleratorMessage(const MSG *pmsg)
{
	const HWND hwnd = ::GetFocus();

	if (hwnd != nullptr && ::IsWindowVisible(hwnd)) {
		if (MainWindow.IsNoAcceleratorMessage(pmsg))
			return true;

		const CDisplayView *pDisplayView = MainWindow.GetDisplayBase().GetDisplayView();
		if (pDisplayView != nullptr && hwnd == pDisplayView->GetHandle()) {
			return pDisplayView->IsMessageNeed(pmsg);
		} else if (pmsg->message == WM_KEYDOWN || pmsg->message == WM_KEYUP) {
			const LRESULT Result = ::SendMessage(hwnd, WM_GETDLGCODE, pmsg->wParam, reinterpret_cast<LPARAM>(pmsg));
			if ((Result & (DLGC_WANTALLKEYS | DLGC_WANTCHARS)) != 0)
				return true;
			if ((Result & DLGC_WANTARROWS) != 0) {
				switch (pmsg->wParam) {
				case VK_LEFT:
				case VK_RIGHT:
				case VK_UP:
				case VK_DOWN:
					return true;
				}
			}
		}
	}
	return false;
}


// 設定ダイアログを表示する
bool CAppMain::ShowOptionDialog(HWND hwndOwner, int StartPage)
{
	if (!m_OptionDialog.Show(hwndOwner, StartPage))
		return false;

	if ((COptions::GetGeneralUpdateFlags() & COptions::UPDATE_GENERAL_BUILDMEDIAVIEWER) != 0) {
		const LibISDB::ViewerFilter *pViewer = CoreEngine.GetFilter<LibISDB::ViewerFilter>();
		if (pViewer != nullptr
				&& (pViewer->IsOpen()
					|| UICore.IsViewerInitializeError())) {
			const bool fOldError = UICore.IsViewerInitializeError();
			const bool fResult = UICore.InitializeViewer();
			// エラーで再生オフになっていた場合はオンにする
			if (fResult && fOldError && !UICore.IsViewerEnabled())
				UICore.EnableViewer(true);
		}
	}

	if ((COptions::GetGeneralUpdateFlags() & COptions::UPDATE_GENERAL_EVENTINFOFONT) != 0) {
		ApplyEventInfoFont();
	}

	if ((ProgramGuideOptions.GetUpdateFlags() & CProgramGuideOptions::UPDATE_EVENTICONS) != 0)
		Panel.ProgramListPanel.SetVisibleEventIcons(ProgramGuideOptions.GetVisibleEventIcons());
	if ((ProgramGuideOptions.GetUpdateFlags() & CProgramGuideOptions::UPDATE_ARIBSYMBOL) != 0) {
		Panel.ProgramListPanel.SetUseARIBSymbol(ProgramGuideOptions.GetUseARIBSymbol());
		Panel.ChannelPanel.SetUseARIBSymbol(ProgramGuideOptions.GetUseARIBSymbol());
	}

	TaskTrayManager.SetMinimizeToTray(ViewOptions.GetMinimizeToTray());

	ApplyRegionProfile();

	SaveSettings(SaveSettingsFlag::Options);

	AppEventManager.OnSettingsChanged();

	return true;
}


CAppMain::CreateDirectoryResult CAppMain::CreateDirectory(
	HWND hwnd, LPCTSTR pszDirectory, LPCTSTR pszMessage)
{
	if (IsStringEmpty(pszDirectory))
		return CreateDirectoryResult::NoPath;

	TCHAR szPath[MAX_PATH];
	TCHAR szMessage[MAX_PATH + 80];

	if (!GetAbsolutePath(pszDirectory, szPath)) {
		StringVFormat(
			szMessage,
			GetUIStringCached(60635, TEXT("フォルダ \"{}\" のパスが長過ぎます。")), szPath);
		::MessageBox(hwnd, szMessage, nullptr, MB_OK | MB_ICONEXCLAMATION);
		return CreateDirectoryResult::Error;
	}

	if (!::PathIsDirectory(szPath)) {
		StringVFormat(szMessage, pszMessage, szPath);
		if (::MessageBox(
					hwnd, szMessage, GetUIStringCached(60636, TEXT("フォルダ作成の確認")),
					MB_YESNO | MB_ICONINFORMATION) != IDYES)
			return CreateDirectoryResult::Cancelled;

		const int Result = ::SHCreateDirectoryEx(hwnd, szPath, nullptr);
		if (Result != ERROR_SUCCESS && Result != ERROR_ALREADY_EXISTS) {
			StringVFormat(
				szMessage,
				GetUIStringCached(60637, TEXT("フォルダ \"{}\" を作成できません。(エラーコード {:#x})")), szPath, Result);
			AddLog(CLogItem::LogType::Error, szMessage);
			::MessageBox(hwnd, szMessage, nullptr, MB_OK | MB_ICONEXCLAMATION);
			return CreateDirectoryResult::Error;
		}

		AddLog(CLogItem::LogType::Information, GetUIStringCached(60638, TEXT("フォルダ \"{}\" を作成しました。")), szPath);
	}

	return CreateDirectoryResult::Success;
}


bool CAppMain::SendInterprocessMessage(HWND hwnd, UINT Message, const void *pParam, DWORD ParamSize)
{
	COPYDATASTRUCT cds;
	cds.dwData = Message;
	cds.cbData = ParamSize;
	cds.lpData = const_cast<void*>(pParam);

	DWORD_PTR Result = 0;
	return ::SendMessageTimeout(
		hwnd, WM_COPYDATA, 0, reinterpret_cast<LPARAM>(&cds),
		SMTO_NORMAL | SMTO_NOTIMEOUTIFNOTHUNG, 10000, &Result) != 0
		&& Result != 0;
}


LRESULT CAppMain::ReceiveInterprocessMessage(HWND hwnd, WPARAM wParam, LPARAM lParam)
{
	::ReplyMessage(TRUE);

	const COPYDATASTRUCT *pcds = reinterpret_cast<const COPYDATASTRUCT*>(lParam);

	switch (pcds->dwData) {
	case PROCESS_MESSAGE_EXECUTE:
		if (pcds->cbData >= sizeof(TCHAR) && pcds->lpData != nullptr) {
			LPCTSTR pszCommandLine = static_cast<LPCTSTR>(pcds->lpData);
			if (pszCommandLine[pcds->cbData / sizeof(TCHAR) - 1] == _T('\0'))
				ProcessCommandLine(pszCommandLine);
		}
		break;

	default:
		AddLog(CLogItem::LogType::Warning, GetUIStringCached(60639, TEXT("未知のメッセージ {} を受信しました。")), pcds->dwData);
		break;
	}

	return TRUE;
}


bool CAppMain::BroadcastControllerFocusMessage(
	HWND hwnd, bool fSkipSelf, bool fFocus, DWORD ActiveThreadID)
{
	ControllerFocusInfo Info;

	Info.hwnd = hwnd;
	Info.fSkipSelf = fSkipSelf;
	Info.fFocus = fFocus;
	return EnumTVTestWindows(ControllerFocusCallback, reinterpret_cast<LPARAM>(&Info));
}


BOOL CALLBACK CAppMain::ControllerFocusCallback(HWND hwnd, LPARAM Param)
{
	ControllerFocusInfo *pInfo = reinterpret_cast<ControllerFocusInfo*>(Param);

	if (!pInfo->fSkipSelf || hwnd != pInfo->hwnd) {
		::PostMessage(hwnd, WM_APP_CONTROLLERFOCUS, pInfo->fFocus, 0);
		pInfo->fFocus = false;
	}
	return TRUE;
}


void CAppMain::ApplyEventInfoFont()
{
	Panel.ProgramListPanel.SetEventInfoFont(EpgOptions.GetEventInfoFont());
	Panel.ChannelPanel.SetEventInfoFont(EpgOptions.GetEventInfoFont());
	Epg.ProgramGuide.SetEventInfoFont(EpgOptions.GetEventInfoFont());
	CProgramInfoStatusItem *pProgramInfo = dynamic_cast<CProgramInfoStatusItem*>(StatusView.GetItemByID(STATUS_ITEM_PROGRAMINFO));
	if (pProgramInfo != nullptr)
		pProgramInfo->SetEventInfoFont(EpgOptions.GetEventInfoFont());
}


bool CAppMain::GetAbsolutePath(LPCTSTR pszPath, LPTSTR pszAbsolutePath) const
{
	if (pszAbsolutePath == nullptr)
		return false;

	pszAbsolutePath[0] = _T('\0');

	if (IsStringEmpty(pszPath))
		return false;

	if (::PathIsRelative(pszPath)) {
		TCHAR szDir[MAX_PATH], szTemp[MAX_PATH];
		GetAppDirectory(szDir);
		if (::PathCombine(szTemp, szDir, pszPath) == nullptr
				|| !::PathCanonicalize(pszAbsolutePath, szTemp))
			return false;
	} else {
		if (::lstrlen(pszPath) >= MAX_PATH)
			return false;
		StringCopy(pszAbsolutePath, pszPath);
	}

	return true;
}


bool CAppMain::ProcessCommandLine(LPCTSTR pszCmdLine)
{
	AddLog(GetUIStringCached(60640, TEXT("新しいコマンドラインオプションを受信しました。")));
	AddLog(GetUIStringCached(60615, TEXT("コマンドラインオプション : {}")), pszCmdLine);

	CCommandLineOptions CmdLine;

	AppEventManager.OnExecute(pszCmdLine);

	CmdLine.Parse(pszCmdLine);

	if (!CmdLine.m_fMinimize
			&& !CmdLine.m_fStandby
			&& !CmdLine.m_fNoView
			&& !CmdLine.m_fNoDirectShow
			&& !CmdLine.m_fTray
			&& !CmdLine.m_fProgramGuideOnly)
		UICore.DoCommand(CM_SHOW);

	if (MainWindow.GetVisible()) {
		if (CmdLine.m_fFullscreen)
			UICore.SetFullscreen(true);
		else if (CmdLine.m_fMaximize)
			MainWindow.SetMaximize(true);
		else if (CmdLine.m_fMinimize)
			::ShowWindow(MainWindow.GetHandle(), SW_MINIMIZE);
	}

	if (CmdLine.m_fSilent || CmdLine.m_TvRockDID >= 0)
		Core.SetSilent(true);
	if (CmdLine.m_fSaveLog)
		CmdLineOptions.m_fSaveLog = true;

	if (!CmdLine.m_DriverName.empty()) {
		if (Core.OpenTuner(CmdLine.m_DriverName.c_str())) {
			if (CmdLine.IsChannelSpecified())
				Core.SetCommandLineChannel(&CmdLine);
			else
				Core.RestoreChannel();
		}
	} else {
		if (CmdLine.IsChannelSpecified())
			Core.SetCommandLineChannel(&CmdLine);
	}

	if (CmdLine.m_fRecord) {
		if (CmdLine.m_fRecordCurServiceOnly)
			CmdLineOptions.m_fRecordCurServiceOnly = true;
		Core.CommandLineRecord(&CmdLine);
	} else if (CmdLine.m_fRecordStop) {
		Core.StopRecord();
	}

	if (CmdLine.m_Volume >= 0)
		UICore.SetVolume(std::min(CmdLine.m_Volume, CCoreEngine::MAX_VOLUME), false);
	if (CmdLine.m_fMute)
		UICore.SetMute(true);

	if (CmdLine.m_fShowProgramGuide || CmdLine.m_fProgramGuideOnly)
		ShowProgramGuideByCommandLine(CmdLine);
	if (CmdLine.m_fHomeDisplay)
		UICore.DoCommandAsync(CM_HOMEDISPLAY);
	else if (CmdLine.m_fChannelDisplay)
		UICore.DoCommandAsync(CM_CHANNELDISPLAY);

	if (!CmdLine.m_Command.empty()) {
		const int Command = CommandManager.ParseIDText(CmdLine.m_Command);
		if (Command != 0) {
			UICore.DoCommand(Command);
		} else {
			AddLog(
				CLogItem::LogType::Error,
				GetUIStringCached(60641, TEXT("指定されたコマンド \"{}\" は無効です。")),
				CmdLine.m_Command);
		}
	}

	return true;
}


void CAppMain::ShowProgramGuideByCommandLine(const CCommandLineOptions &CmdLine)
{
	CMainWindow::ProgramGuideSpaceInfo SpaceInfo;

	if (!CmdLine.m_ProgramGuideTuner.empty())
		SpaceInfo.pszTuner = CmdLine.m_ProgramGuideTuner.c_str();
	else
		SpaceInfo.pszTuner = nullptr;
	if (!CmdLine.m_ProgramGuideSpace.empty())
		SpaceInfo.pszSpace = CmdLine.m_ProgramGuideSpace.c_str();
	else
		SpaceInfo.pszSpace = nullptr;

	MainWindow.ShowProgramGuide(
		true,
		UICore.GetFullscreen() ? CMainWindow::ShowProgramGuideFlag::None : CMainWindow::ShowProgramGuideFlag::Popup,
		&SpaceInfo);
}


HICON CAppMain::GetAppIcon()
{
	if (m_hicoApp == nullptr) {
		m_hicoApp = LoadIconStandardSize(
			::GetModuleHandle(nullptr), MAKEINTRESOURCE(IDI_ICON), IconSizeType::Normal);
	}
	return m_hicoApp;
}


HICON CAppMain::GetAppIconSmall()
{
	if (m_hicoAppSmall == nullptr) {
		m_hicoAppSmall = LoadIconStandardSize(
			::GetModuleHandle(nullptr), MAKEINTRESOURCE(IDI_ICON), IconSizeType::Small);
	}
	return m_hicoAppSmall;
}


CAppMain::CEngineEventListener::CEngineEventListener(CAppMain &App)
	: m_App(App)
{
}

void CAppMain::CEngineEventListener::OnServiceChanged(uint16_t ServiceID)
{
	m_App.MainWindow.PostMessage(WM_APP_SERVICECHANGED, ServiceID, 0);
	if (m_App.AudioManager.OnServiceUpdated())
		m_App.MainWindow.PostMessage(WM_APP_AUDIOLISTCHANGED, 0, 0);
	if (m_App.AudioOptions.GetResetAudioDelayOnChannelChange()) {
		LibISDB::ViewerFilter *pViewer = m_App.CoreEngine.GetFilter<LibISDB::ViewerFilter>();
		if (pViewer != nullptr)
			pViewer->SetAudioDelay(0);
	}
}

void CAppMain::CEngineEventListener::OnPATUpdated(
	LibISDB::AnalyzerFilter *pAnalyzer, bool StreamChanged)
{
	if (StreamChanged)
		ResetEmergencyInformation();
	OnServiceUpdated(pAnalyzer, true, StreamChanged);
	if (m_App.AudioManager.OnServiceUpdated())
		m_App.MainWindow.PostMessage(WM_APP_AUDIOLISTCHANGED, 0, 0);
}

namespace {

// Philippine area code bits: zone 11-9, region 8-5, city 4-0.
bool IsEwbsZoneCode(uint16_t Code)
{
	return (Code & 0x1FF) == 0;
}

bool IsEwbsRegionCode(uint16_t Code)
{
	return (Code & 0x01F) == 0;
}

bool ContainsEwbsArea(const std::vector<uint16_t> &Areas, uint16_t Code)
{
	for (const uint16_t Area : Areas) {
		if (Area == Code)
			return true;
	}
	return false;
}

// Philippine codes only: a Philippine location must not hide Japan's warnings.
bool IsPhilippineAreaCode(uint16_t Code)
{
	int TableSize = 0;
	const EwbsAreaName *pTable = GetEwbsAreaNameTable(&TableSize);

	for (int i = 0; i < TableSize; i++) {
		if (pTable[i].Code == Code)
			return true;
	}
	return false;
}

bool DoesEwbsAreaCover(uint16_t AlertArea, uint16_t Location)
{
	constexpr uint16_t AREA_NATIONWIDE        = 0x200;
	constexpr uint16_t AREA_ZONE_MASK         = 0xE00;
	constexpr uint16_t AREA_ZONE_REGION_MASK  = 0xFE0;

	if (AlertArea == Location
			|| AlertArea == AREA_NATIONWIDE || Location == AREA_NATIONWIDE)
		return true;
	if ((AlertArea & AREA_ZONE_MASK) != (Location & AREA_ZONE_MASK))
		return false;
	if (IsEwbsZoneCode(AlertArea) || IsEwbsZoneCode(Location))
		return true;
	if ((AlertArea & AREA_ZONE_REGION_MASK) != (Location & AREA_ZONE_REGION_MASK))
		return false;
	if (IsEwbsRegionCode(AlertArea) || IsEwbsRegionCode(Location))
		return true;
	return false;
}

const wchar_t *FindEwbsTranslatedName(const EwbsTranslatedName *(*pfnGetTable)(int *), uint16_t Code)
{
	int TableSize = 0;
	const EwbsTranslatedName *pTable = pfnGetTable(&TableSize);

	for (int i = 0; i < TableSize; i++) {
		if (pTable[i].Code == Code)
			return pTable[i].pName;
	}
	return nullptr;
}

uint16_t GetActiveLocationCode()
{
	return GetAppClass().RegionOptions.GetRegion() == CRegionOptions::Region::Japan
		? GetAppClass().JapanRegionOptions.GetLocationCode()
		: GetAppClass().RegionOptions.GetLocationCode();
}


const wchar_t *FindEwbsAreaNameImpl(uint16_t Code)
{
	const bool fEnglish =
		GetAppClass().GeneralOptions.GetLanguage() == CGeneralOptions::LANGUAGE_ENGLISH;
	int TableSize = 0;
	const EwbsAreaName *pTable = GetEwbsAreaNameTable(&TableSize);

	for (int i = 0; i < TableSize; i++) {
		if (pTable[i].Code == Code) {
			if (fEnglish)
				return pTable[i].pName;
			const wchar_t *pJapanese = FindEwbsTranslatedName(GetEwbsAreaNameJaTable, Code);
			return pJapanese != nullptr ? pJapanese : pTable[i].pName;
		}
	}
	const LibISDB::CharType *pszJapanese = LibISDB::GetAreaText_ja(Code);
	if (pszJapanese != nullptr && *pszJapanese != 0) {
		if (fEnglish) {
			const wchar_t *pEnglish =
				FindEwbsTranslatedName(GetEwbsJapaneseAreaNameEnTable, Code);
			if (pEnglish != nullptr)
				return pEnglish;
		}
		return pszJapanese;
	}
	// 0x34D: ARIB STD-B10 Table D-2, nationwide; missing from LibISDB's table.
	if (Code == 0x34D)
		return fEnglish ? L"Nationwide" : L"全国";
	return nullptr;
}

bool IsEwbsPhZone(uint16_t Code)
{
	return Code != 0x200 && (Code & 0x1FF) == 0 && IsPhilippineAreaCode(Code);
}

bool IsEwbsPhRegion(uint16_t Code)
{
	return (Code & 0x01F) == 0 && (Code & 0x1FF) != 0 && IsPhilippineAreaCode(Code);
}

bool IsEwbsPhEntry(uint16_t Code)
{
	return Code != 0x200 && !IsEwbsPhZone(Code) && !IsEwbsPhRegion(Code)
		&& IsPhilippineAreaCode(Code);
}

bool EwbsAreaAbsorbs(uint16_t Parent, uint16_t Child)
{
	if (Parent == Child || !IsPhilippineAreaCode(Parent) || !IsPhilippineAreaCode(Child))
		return false;
	if (Parent == 0x200)
		return true;
	if (IsEwbsPhZone(Parent))
		return (Child & 0x0E00) == (Parent & 0x0E00);
	if (IsEwbsPhRegion(Parent))
		return IsEwbsPhEntry(Child) && (Child & 0x0FE0) == (Parent & 0x0FE0);
	return false;
}

// The same grouping as EWBS Alert's band (EwbsBandText.cpp): all places of a
// region = the region, all regions of a zone = the zone, nested codes absorbed.
std::vector<uint16_t> GroupEwbsPhAreas(const std::vector<uint16_t> &Codes)
{
	std::vector<uint16_t> Units;

	for (size_t i = 0; i < Codes.size(); i++) {
		bool fNested = false;
		for (size_t j = 0; j < Codes.size(); j++) {
			if (i != j && EwbsAreaAbsorbs(Codes[j], Codes[i])) {
				fNested = true;
				break;
			}
		}
		if (!fNested)
			Units.push_back(Codes[i]);
	}
	for (uint16_t Region = 0; Region < 0x1000; Region++) {
		if (!IsEwbsPhRegion(Region))
			continue;
		std::vector<uint16_t> Children;
		for (uint16_t Code = 0; Code < 0x1000; Code++) {
			if (IsEwbsPhEntry(Code) && (Code & 0x0FE0) == Region)
				Children.push_back(Code);
		}
		if (Children.empty())
			continue;
		bool fComplete = true;
		for (const uint16_t Child : Children) {
			if (std::find(Units.begin(), Units.end(), Child) == Units.end()) {
				fComplete = false;
				break;
			}
		}
		if (!fComplete)
			continue;
		std::vector<uint16_t> Next;
		bool fPlaced = false;
		for (const uint16_t Unit : Units) {
			if (std::find(Children.begin(), Children.end(), Unit) != Children.end()) {
				if (!fPlaced)
					Next.push_back(Region);
				fPlaced = true;
			} else {
				Next.push_back(Unit);
			}
		}
		Units = std::move(Next);
	}
	static const uint16_t Zones[] = {0x400, 0x600, 0x800};
	for (const uint16_t Zone : Zones) {
		std::vector<uint16_t> Regions;
		for (uint16_t Code = 0; Code < 0x1000; Code++) {
			if (IsEwbsPhRegion(Code) && (Code & 0x0E00) == Zone)
				Regions.push_back(Code);
		}
		if (Regions.empty())
			continue;
		bool fComplete = true;
		for (const uint16_t Region : Regions) {
			if (std::find(Units.begin(), Units.end(), Region) == Units.end()) {
				fComplete = false;
				break;
			}
		}
		if (!fComplete)
			continue;
		std::vector<uint16_t> Next;
		bool fPlaced = false;
		for (const uint16_t Unit : Units) {
			if (std::find(Regions.begin(), Regions.end(), Unit) != Regions.end()) {
				if (!fPlaced)
					Next.push_back(Zone);
				fPlaced = true;
			} else {
				Next.push_back(Unit);
			}
		}
		Units = std::move(Next);
	}
	return Units;
}

int CountEwbsRegionPlaces(uint16_t Region)
{
	int Count = 0;
	for (uint16_t Code = 0; Code < 0x1000; Code++) {
		if (IsEwbsPhEntry(Code) && (Code & 0x0FE0) == Region)
			Count++;
	}
	return Count;
}

String FormatEwbsAreaCount(int Count)
{
	if (Count == 1
			&& GetAppClass().GeneralOptions.GetLanguage() == CGeneralOptions::LANGUAGE_ENGLISH)
		return TEXT("1 area");
	return FormatLocationCount(Count);
}

String FormatEwbsAreas(const std::vector<uint16_t> &Areas)
{
	String Text;

	if (Areas.empty())
		return Text;

	std::vector<uint16_t> Codes;
	for (const uint16_t Area : Areas) {
		const uint16_t Code = Area & 0x0FFF;
		if (std::find(Codes.begin(), Codes.end(), Code) == Codes.end())
			Codes.push_back(Code);
	}
	if (Codes.empty())
		return Text;

	auto AppendName = [&](uint16_t Code) {
		const wchar_t *pName = FindEwbsAreaNameImpl(Code);
		if (pName != nullptr) {
			Text += pName;
		} else {
			TCHAR szCode[16];
			::_sntprintf_s(szCode, lengthof(szCode), _TRUNCATE, TEXT("[%03X]"), Code);
			Text += szCode;
		}
	};

	if (!IsPhilippineAreaCode(Codes.front())) {
		// Japan and other allocations: names only, as before.
		if (Codes.size() == 1) {
			Text += TEXT(" ");
			AppendName(Codes.front());
			return Text;
		}
		int Shown = 0;
		for (const uint16_t Code : Codes) {
			if (Shown >= 3)
				break;
			Text += Shown == 0 ? TEXT(" ") : TEXT(", ");
			AppendName(Code);
			Shown++;
		}
		Text += TEXT(" + ");
		Text += FormatEwbsAreaCount(static_cast<int>(Codes.size()));
		return Text;
	}

	const std::vector<uint16_t> Units = GroupEwbsPhAreas(Codes);
	if (Units.empty())
		return Text;

	const uint16_t Viewer = GetActiveLocationCode() & 0x0FFF;
	size_t FirstIndex = 0;
	if (Viewer != 0) {
		for (size_t i = 0; i < Units.size(); i++) {
			if (DoesEwbsAreaCover(Units[i], Viewer)) {
				FirstIndex = i;
				break;
			}
		}
	}

	const uint16_t Focus = Units[FirstIndex];
	String Name;
	{
		const wchar_t *pName = FindEwbsAreaNameImpl(Focus);
		if (pName != nullptr) {
			Name = pName;
		} else {
			TCHAR szCode[16];
			::_sntprintf_s(szCode, lengthof(szCode), _TRUNCATE, TEXT("[%03X]"), Focus);
			Name = szCode;
		}
	}

	const wchar_t *pViewerName =
		Viewer != 0 && IsPhilippineAreaCode(Viewer) ? FindEwbsAreaNameImpl(Viewer) : nullptr;
	const bool fGrouped = IsEwbsPhRegion(Focus) || IsEwbsPhZone(Focus);
	if (Units.size() == 1 && IsEwbsPhRegion(Focus) && Viewer == 0) {
		Name += TEXT(" (");
		Name += FormatEwbsAreaCount(CountEwbsRegionPlaces(Focus));
		Name += TEXT(")");
	} else if (fGrouped && Focus != 0x200 && Viewer != 0 && Focus != Viewer
			&& pViewerName != nullptr && DoesEwbsAreaCover(Focus, Viewer)) {
		Name += TEXT(", including ");
		Name += pViewerName;
	}

	Text = TEXT(" ");
	Text += Name;
	if (Units.size() > 1) {
		Text += TEXT(" + ");
		Text += FormatEwbsAreaCount(static_cast<int>(Units.size() - 1));
	}
	return Text;
}



// The alert record keeps the transmitter's name, whatever the UI language.
const EwbsAreaName *FindEwbsAreaTableEntry(uint16_t Code)
{
	int TableSize = 0;
	const EwbsAreaName *pTable = GetEwbsAreaNameTable(&TableSize);

	for (int i = 0; i < TableSize; i++) {
		if (pTable[i].Code == Code)
			return &pTable[i];
	}
	return nullptr;
}


String FormatEwbsBannerText(const std::vector<uint16_t> &Areas)
{
	String Text = GetUIString(IDS_UI_EWBS_ALERT, TEXT("緊急警報："));
	String AreaText = FormatEwbsAreas(Areas);

	if (GetAppClass().GeneralOptions.GetLanguage() != CGeneralOptions::LANGUAGE_ENGLISH) {
		if (!AreaText.empty() && AreaText.front() == TEXT(' '))
			AreaText.erase(0, 1);
		for (size_t Pos = AreaText.find(TEXT(", ")); Pos != String::npos;
				Pos = AreaText.find(TEXT(", "), Pos))
			AreaText.replace(Pos, 2, GetUIStringCached(60642, TEXT("、")));
	}

	return Text + AreaText;
}


void BuildEwbsAlertAreas(const std::vector<uint16_t> &Areas, std::vector<CEwbsAlertBus::Area> *pAreas)
{
	for (const uint16_t Code : Areas) {
		CEwbsAlertBus::Area Area;
		const EwbsAreaName *pEntry = FindEwbsAreaTableEntry(Code);

		Area.Code = Code;
		if (IsPhilippineAreaCode(Code)) {
			Area.Allocation = TEXT("philippines");
			if (IsEwbsZoneCode(Code)) {
				Area.Kind = TEXT("zone");
			} else if (IsEwbsRegionCode(Code)) {
				Area.Kind = TEXT("region");
				const EwbsAreaName *pZone = FindEwbsAreaTableEntry(Code & 0xE00);
				if (pZone != nullptr)
					Area.Zone = pZone->pName;
			} else {
				Area.Kind = TEXT("city");
				const EwbsAreaName *pZone = FindEwbsAreaTableEntry(Code & 0xE00);
				const EwbsAreaName *pRegion = FindEwbsAreaTableEntry(Code & 0xFE0);
				if (pZone != nullptr)
					Area.Zone = pZone->pName;
				if (pRegion != nullptr)
					Area.Region = pRegion->pName;
			}
			if (pEntry != nullptr)
				Area.Name = pEntry->pName;
		} else {
			const wchar_t *pName =
				Code == 0x34D ? L"全国" : LibISDB::GetAreaText_ja(Code);

			Area.Allocation = pName != nullptr ? TEXT("japan") : TEXT("unknown");
			Area.Kind = TEXT("unknown");
			if (pName != nullptr)
				Area.Name = pName;
		}

		pAreas->push_back(std::move(Area));
	}
}


// Shared by the analyzer thread (PMT events) and the notification-bar recheck timer.
std::mutex EwbsMutex;
std::map<uint16_t, uint32_t> ServiceSignatures;
uint16_t AnnouncedServiceID = 0;
uint16_t AnnouncedNetworkID = 0;
uint16_t AnnouncedTransportStreamID = 0;
uint16_t LastLocation = 0;
std::set<uint16_t> BusActiveServices;
uint16_t BusActiveNetworkID = 0;
uint16_t BusActiveTransportStreamID = 0;
DWORD MuxChangeSince = 0;
uint16_t MuxChangeNetworkID = 0;
uint16_t MuxChangeTransportStreamID = 0;
std::atomic<DWORD> EwbsRecheckDue{0};


void ScheduleEmergencyRecheck(DWORD Delay)
{
	EwbsRecheckDue.store(::GetTickCount() + Delay);
}


void PublishEndedForActiveServices()
{
	for (const uint16_t ActiveServiceID : BusActiveServices) {
		CEwbsAlertBus::Alert Ended;
		Ended.State = CEwbsAlertBus::State::Ended;
		Ended.NetworkID = BusActiveNetworkID;
		Ended.TransportStreamID = BusActiveTransportStreamID;
		Ended.ServiceID = ActiveServiceID;
		CEwbsAlertBus::Publish(Ended);
	}
}


void NotifyEmergencyInformation(LibISDB::AnalyzerFilter *pAnalyzer, uint16_t ServiceID)
{
	std::lock_guard<std::mutex> Lock(EwbsMutex);

	// Playback off (Stop): no warning bar or bus announcement while the viewer is off.
	if (!GetAppClass().MainWindow.IsPlaybackEnabled())
		return;

	LibISDB::AnalyzerFilter::ServiceInfo Info;

	if (pAnalyzer == nullptr)
		return;

	const uint16_t NetworkID = pAnalyzer->GetNetworkID();
	const uint16_t TransportStreamID = pAnalyzer->GetTransportStreamID();

	// The network number is unknown until the SDT or NIT arrives: never treat that as a change.
	const bool fNetworkKnown = NetworkID != 0;
	if (fNetworkKnown) {
		if (AnnouncedServiceID != 0 && AnnouncedNetworkID == 0)
			AnnouncedNetworkID = NetworkID;
		if (!BusActiveServices.empty() && BusActiveNetworkID == 0)
			BusActiveNetworkID = NetworkID;
	}

	// SDT and NIT can disagree on the network id, so a change must hold before it counts.
	const bool fAnnouncedOnOtherStream = AnnouncedServiceID != 0
		&& fNetworkKnown && AnnouncedNetworkID != 0 && AnnouncedTransportStreamID != 0
		&& (NetworkID != AnnouncedNetworkID
			|| TransportStreamID != AnnouncedTransportStreamID);
	const bool fBusIdentityDiffers = !BusActiveServices.empty()
		&& fNetworkKnown && BusActiveNetworkID != 0 && BusActiveTransportStreamID != 0
			&& (NetworkID != BusActiveNetworkID
				|| TransportStreamID != BusActiveTransportStreamID);
	const bool fMuxIdentityDiffers = fAnnouncedOnOtherStream || fBusIdentityDiffers;
	const bool fMuxChangeCandidate = fMuxIdentityDiffers
		&& MuxChangeSince != 0
		&& MuxChangeNetworkID == NetworkID
		&& MuxChangeTransportStreamID == TransportStreamID;
	constexpr DWORD MUX_CHANGE_HOLD_MS = 1500;
	if (!fMuxIdentityDiffers)
		MuxChangeSince = 0;	
	if (fMuxIdentityDiffers
			&& (!fMuxChangeCandidate
				|| ::GetTickCount() - MuxChangeSince < MUX_CHANGE_HOLD_MS))
	{
		if (!fMuxChangeCandidate) {
			MuxChangeSince = ::GetTickCount();
			MuxChangeNetworkID = NetworkID;
			MuxChangeTransportStreamID = TransportStreamID;
		}
		// The PMT may never change again, so look again when the wait is over.
		const DWORD Elapsed = ::GetTickCount() - MuxChangeSince;
		const DWORD Delay = Elapsed < MUX_CHANGE_HOLD_MS ? MUX_CHANGE_HOLD_MS - Elapsed + 100 : 100;
		ScheduleEmergencyRecheck(Delay);
		return;
	}
	MuxChangeSince = 0;	
	if (fMuxIdentityDiffers)
	{
		PublishEndedForActiveServices();
		BusActiveServices.clear();
		ServiceSignatures.clear();
		AnnouncedServiceID = 0;
		AnnouncedNetworkID = 0;
		AnnouncedTransportStreamID = 0;
		GetAppClass().MainWindow.PostClearNotificationBar();
		BusActiveNetworkID = NetworkID;
		BusActiveTransportStreamID = TransportStreamID;
	}

	if (!pAnalyzer->GetServiceInfoByID(ServiceID, &Info))
		return;

	// Area codes and start/end state only: the service list changes while an alert stands.
	uint32_t Signature = ServiceID;
	bool fActiveNow = false;
	bool fSignalLevel = false;

	for (const auto &Emergency : Info.EmergencyInfoList) {
		if (Emergency.StartEndFlag)
			fActiveNow = true;
		if (Emergency.SignalLevel)
			fSignalLevel = true;
		Signature = Signature * 31 + (Emergency.StartEndFlag ? 7 : 3);
		for (const uint16_t AreaCode : Emergency.AreaCodeList)
			Signature = Signature * 31 + AreaCode;
	}

	std::vector<uint16_t> Areas;

	for (const auto &Emergency : Info.EmergencyInfoList) {
		if (!Emergency.StartEndFlag)
			continue;
		for (const uint16_t AreaCode : Emergency.AreaCodeList) {
			if (!ContainsEwbsArea(Areas, AreaCode))
				Areas.push_back(AreaCode);
		}
	}

	std::vector<uint16_t> AllAreas;

	for (const auto &Emergency : Info.EmergencyInfoList) {
		for (const uint16_t AreaCode : Emergency.AreaCodeList) {
			if (!ContainsEwbsArea(AllAreas, AreaCode))
				AllAreas.push_back(AreaCode);
		}
	}

	// An alert without an area list cannot be checked, so it is announced.
	const uint16_t Location = GetActiveLocationCode();
	bool fCovers = Location == 0 || Areas.empty();
	bool fPhilippineAlert = false;

	for (const uint16_t Area : Areas) {
		if (!IsPhilippineAreaCode(Area))
			continue;
		fPhilippineAlert = true;
		if (DoesEwbsAreaCover(Area, Location)) {
			fCovers = true;
			break;
		}
	}

	if (!fPhilippineAlert)
		fCovers = true;

	const bool fRelevant = fActiveNow && fCovers;

	const std::map<uint16_t, uint32_t>::const_iterator SignatureIt =
		ServiceSignatures.find(ServiceID);
	const bool fStateChanged = SignatureIt == ServiceSignatures.end()
		|| SignatureIt->second != Signature || Location != LastLocation;
	const bool fTakeOver = fRelevant && AnnouncedServiceID == 0;
	if (!fStateChanged && !fTakeOver)
		return;

	ServiceSignatures[ServiceID] = Signature;
	LastLocation = Location;

	const bool fBusMine = BusActiveServices.count(ServiceID) != 0;
	if (fStateChanged && (!Info.EmergencyInfoList.empty() || fBusMine)) {
		CEwbsAlertBus::Alert BusAlert;

		BusAlert.State = fActiveNow
			? CEwbsAlertBus::State::Active : CEwbsAlertBus::State::Ended;
		BusAlert.fStartEndFlag = fActiveNow;
		BusAlert.fSignalLevel = fSignalLevel;
		BusAlert.NetworkID = pAnalyzer->GetNetworkID();
		BusAlert.TransportStreamID = pAnalyzer->GetTransportStreamID();
		BusAlert.ServiceID = ServiceID;
		BusAlert.ServiceName = Info.ServiceName;
		BusAlert.ProviderName = Info.ProviderName;
		BuildEwbsAlertAreas(AllAreas, &BusAlert.Areas);
		BusAlert.AreaText = FormatEwbsAreas(AllAreas);
		if (!BusAlert.AreaText.empty() && BusAlert.AreaText.front() == TEXT(' '))
			BusAlert.AreaText.erase(0, 1);
		if (fActiveNow)
			BusAlert.BannerText = FormatEwbsBannerText(Areas);
		BusAlert.LocationCode = Location;
		BusAlert.fCoversLocation = fCovers;
		BusAlert.fRelevant = fRelevant;

		if (CEwbsAlertBus::Publish(BusAlert))
		{
			if (fActiveNow)
			{
				BusActiveServices.insert(ServiceID);
				BusActiveNetworkID = NetworkID;
				BusActiveTransportStreamID = TransportStreamID;
			}
			else if (fBusMine)
			{
				BusActiveServices.erase(ServiceID);
			}
		}
		else
			GetAppClass().AddLog(GetUIStringCached(60643, TEXT("緊急警報のアラートバスに書き込めませんでした。")));
	}

	// Only the service that announced an alert can end it.
	if (!fRelevant && AnnouncedServiceID != ServiceID)
		return;

	if (!fRelevant) {
		if (AnnouncedServiceID == ServiceID) {
			AnnouncedServiceID = 0;
			// A persistent warning has no hide timer: clear the bar before the "ended" notice.
			GetAppClass().MainWindow.PostClearNotificationBar();
			GetAppClass().AddLog(GetUIStringCached(60644, TEXT("緊急警報放送が終了しました。")));
			GetAppClass().MainWindow.PostNotification(
				GetUIString(IDS_UI_EWBS_ENDED, TEXT("緊急警報は終了しました")).c_str(),
				CNotificationBarOptions::NOTIFY_EWBS,
				CNotificationBar::MessageType::Info,
				false, true);
		}
		return;
	}

	if (AnnouncedServiceID != 0 && AnnouncedServiceID != ServiceID)
		return;

	AnnouncedServiceID = ServiceID;
	AnnouncedNetworkID = NetworkID;
	AnnouncedTransportStreamID = TransportStreamID;

	String Text = FormatEwbsBannerText(Areas);

	GetAppClass().AddLog(GetUIStringCached(60645, TEXT("緊急警報放送を受信しました: {}")), Text.c_str());
	GetAppClass().MainWindow.PostNotification(
		Text.c_str(), CNotificationBarOptions::NOTIFY_EWBS,
		CNotificationBar::MessageType::Warning,
		false, true,
		GetAppClass().RegionOptions.GetKeepAlertVisible());
}

} // namespace


void ResetEmergencyInformation()
{
	std::lock_guard<std::mutex> Lock(EwbsMutex);

	PublishEndedForActiveServices();
	BusActiveServices.clear();
	ServiceSignatures.clear();
	AnnouncedServiceID = 0;
	AnnouncedNetworkID = 0;
	AnnouncedTransportStreamID = 0;
	BusActiveNetworkID = 0;
	BusActiveTransportStreamID = 0;
	MuxChangeSince = 0;
	MuxChangeNetworkID = 0;
	MuxChangeTransportStreamID = 0;
	EwbsRecheckDue.store(0);
	LastLocation = 0;
	GetAppClass().MainWindow.PostClearNotificationBar();
}


void RecheckEmergencyInformation()
{
	LibISDB::AnalyzerFilter *pAnalyzer =
		GetAppClass().CoreEngine.GetFilter<LibISDB::AnalyzerFilter>();
	if (pAnalyzer == nullptr)
		return;

	const int ServiceCount = pAnalyzer->GetServiceCount();
	for (int i = 0; i < ServiceCount; i++) {
		const uint16_t ServiceID = pAnalyzer->GetServiceID(i);
		if (ServiceID != 0)
			NotifyEmergencyInformation(pAnalyzer, ServiceID);
	}
}


void PollEmergencyRecheck()
{
	const DWORD Due = EwbsRecheckDue.load();
	if (Due != 0 && static_cast<LONG>(::GetTickCount() - Due) >= 0) {
		EwbsRecheckDue.store(0);
		RecheckEmergencyInformation();
	}
}


void RequestEmergencyRecheck(DWORD Delay)
{
	ScheduleEmergencyRecheck(Delay);
}


void CAppMain::CEngineEventListener::OnPMTUpdated(LibISDB::AnalyzerFilter *pAnalyzer, uint16_t ServiceID)
{
	OnServiceInfoUpdated(pAnalyzer);
	NotifyEmergencyInformation(pAnalyzer, ServiceID);
}

void CAppMain::CEngineEventListener::OnSDTUpdated(LibISDB::AnalyzerFilter *pAnalyzer)
{
	// サービスとロゴを関連付ける
	LibISDB::AnalyzerFilter::SDTServiceList ServiceList;
	if (pAnalyzer->GetSDTServiceList(&ServiceList)) {
		const uint16_t NetworkID = pAnalyzer->GetNetworkID();
		for (auto const &e : ServiceList) {
			if (e.LogoID != LibISDB::AnalyzerFilter::LOGO_ID_INVALID)
				m_App.LogoManager.AssociateLogoID(NetworkID, e.ServiceID, e.LogoID);
		}
	}

	OnServiceInfoUpdated(pAnalyzer);
}

void CAppMain::CEngineEventListener::OnWriteError(LibISDB::RecorderFilter *pRecorder)
{
	m_App.MainWindow.PostMessage(WM_APP_FILEWRITEERROR, 0, 0);
}

void CAppMain::CEngineEventListener::OnVideoStreamTypeChanged(uint8_t VideoStreamType)
{
	m_App.MainWindow.PostMessage(WM_APP_VIDEOSTREAMTYPECHANGED, VideoStreamType, 0);
}

void CAppMain::CEngineEventListener::OnVideoSizeChanged(LibISDB::ViewerFilter *pViewer)
{
	/*
		この通知が送られた段階ではまだレンダラの映像サイズは変わっていないため、
		後でパンスキャンの設定を行う必要がある
	*/
	m_App.MainWindow.PostMessage(WM_APP_VIDEOSIZECHANGED, 0, 0);
}

void CAppMain::CEngineEventListener::OnEventChanged(LibISDB::AnalyzerFilter *pAnalyzer, uint16_t EventID)
{
	TRACE(TEXT("CEngineEventListener::OnEventChanged() : event_id {:#04x}\n"), EventID);
	if (EventID != LibISDB::EVENT_ID_INVALID) {
		m_App.CoreEngine.SetAsyncStatusUpdatedFlag(CCoreEngine::StatusFlag::EventID);
		if (m_App.AudioManager.OnEventUpdated())
			m_App.MainWindow.PostMessage(WM_APP_AUDIOLISTCHANGED, 0, 0);
	}
}

void CAppMain::CEngineEventListener::OnEventUpdated(LibISDB::AnalyzerFilter *pAnalyzer)
{
	m_App.CoreEngine.SetAsyncStatusUpdatedFlag(CCoreEngine::StatusFlag::EventInfo);
	if (m_App.AudioManager.OnEventUpdated())
		m_App.MainWindow.PostMessage(WM_APP_AUDIOLISTCHANGED, 0, 0);
}

void CAppMain::CEngineEventListener::OnTOTUpdated(LibISDB::AnalyzerFilter *pAnalyzer)
{
	m_App.CoreEngine.SetAsyncStatusUpdatedFlag(CCoreEngine::StatusFlag::TOT);
}

void CAppMain::CEngineEventListener::OnFilterGraphInitialize(
	LibISDB::ViewerFilter *pViewer, IGraphBuilder *pGraphBuilder)
{
	m_App.PluginManager.SendFilterGraphInitializeEvent(pViewer, pGraphBuilder);
}

void CAppMain::CEngineEventListener::OnFilterGraphInitialized(
	LibISDB::ViewerFilter *pViewer, IGraphBuilder *pGraphBuilder)
{
	m_App.PluginManager.SendFilterGraphInitializedEvent(pViewer, pGraphBuilder);
}

void CAppMain::CEngineEventListener::OnFilterGraphFinalize(
	LibISDB::ViewerFilter *pViewer, IGraphBuilder *pGraphBuilder)
{
	m_App.PluginManager.SendFilterGraphFinalizeEvent(pViewer, pGraphBuilder);
}

void CAppMain::CEngineEventListener::OnFilterGraphFinalized(
	LibISDB::ViewerFilter *pViewer, IGraphBuilder *pGraphBuilder)
{
	m_App.PluginManager.SendFilterGraphFinalizedEvent(pViewer, pGraphBuilder);
}

void CAppMain::CEngineEventListener::OnSPDIFPassthroughError(LibISDB::ViewerFilter *pViewer, HRESULT hr)
{
	m_App.MainWindow.PostMessage(WM_APP_SPDIFPASSTHROUGHERROR, hr, 0);
}

void CAppMain::CEngineEventListener::OnServiceUpdated(
	LibISDB::AnalyzerFilter *pAnalyzer, bool fListUpdated, bool fStreamChanged)
{
	CServiceUpdateInfo *pInfo = new CServiceUpdateInfo(&m_App.CoreEngine, pAnalyzer);

	pInfo->m_fStreamChanged = fStreamChanged;
	m_App.MainWindow.PostMessage(WM_APP_SERVICEUPDATE, fListUpdated, reinterpret_cast<LPARAM>(pInfo));
}

void CAppMain::CEngineEventListener::OnServiceInfoUpdated(LibISDB::AnalyzerFilter *pAnalyzer)
{
	OnServiceUpdated(pAnalyzer, false, false);
	m_App.MainWindow.PostMessage(
		WM_APP_SERVICEINFOUPDATED, 0,
		MAKELPARAM(pAnalyzer->GetNetworkID(), pAnalyzer->GetTransportStreamID()));
}


CAppMain::CStreamInfoEventHandler::CStreamInfoEventHandler(CAppMain &App)
	: m_App(App)
{
}

void CAppMain::CStreamInfoEventHandler::OnRestoreSettings()
{
#if 0
	CSettings Settings;

	if (Settings.Open(m_App.Core.GetIniFileName(), CSettings::OPEN_READ)
			&& Settings.SetSection(TEXT("Settings"))) {
		int Left, Top, Width, Height;

		m_App.StreamInfo.GetPosition(&Left, &Top, &Width, &Height);
		Settings.Read(TEXT("StreamInfoLeft"), &Left);
		Settings.Read(TEXT("StreamInfoTop"), &Top);
		Settings.Read(TEXT("StreamInfoWidth"), &Width);
		Settings.Read(TEXT("StreamInfoHeight"), &Height);
		m_App.StreamInfo.SetPosition(Left, Top, Width, Height);
		//m_App.StreamInfo.MoveToMonitorInside();
	}
#endif
}

void CAppMain::CStreamInfoEventHandler::OnClose()
{
	m_App.UICore.SetCommandCheckedState(CM_STREAMINFO, false);
}


CAppMain::CCaptureWindowEventHandler::CCaptureWindowEventHandler(CAppMain &App)
	: m_App(App)
{
}

void CAppMain::CCaptureWindowEventHandler::OnRestoreSettings()
{
#if 0
	CSettings Settings;

	if (Settings.Open(m_App.Core.GetIniFileName(), CSettings::OPEN_READ)
			&& Settings.SetSection(TEXT("Settings"))) {
		int Left, Top, Width, Height;
		m_pCaptureWindow->GetPosition(&Left, &Top, &Width, &Height);
		Settings.Read(TEXT("CapturePreviewLeft"), &Left);
		Settings.Read(TEXT("CapturePreviewTop"), &Top);
		Settings.Read(TEXT("CapturePreviewWidth"), &Width);
		Settings.Read(TEXT("CapturePreviewHeight"), &Height);
		m_pCaptureWindow->SetPosition(Left, Top, Width, Height);
		m_pCaptureWindow->MoveToMonitorInside();

		bool fStatusBar;
		if (Settings.Read(TEXT("CaptureStatusBar"), &fStatusBar))
			m_pCaptureWindow->ShowStatusBar(fStatusBar);
	}
#endif
}

bool CAppMain::CCaptureWindowEventHandler::OnClose()
{
	m_App.UICore.SetCommandCheckedState(CM_CAPTUREPREVIEW, false);
	m_pCaptureWindow->ClearImage();
	return true;
}

bool CAppMain::CCaptureWindowEventHandler::OnSave(CCaptureImage *pImage)
{
	return m_App.CaptureOptions.SaveImage(pImage);
}

bool CAppMain::CCaptureWindowEventHandler::OnKeyDown(UINT KeyCode, UINT Flags)
{
	m_App.MainWindow.SendMessage(WM_KEYDOWN, KeyCode, Flags);
	return true;
}


const wchar_t *FindEwbsAreaName(uint16_t Code)
{
	return FindEwbsAreaNameImpl(Code);
}


} // namespace TVTest

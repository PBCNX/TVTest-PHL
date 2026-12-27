/*
  TVTest-PHL
  Copyright (C) 2026 PBCNX
  SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "stdafx.h"
#include "TVTest.h"
#include "AppMain.h"
#include "Localization.h"
#include <map>
#include <mutex>


namespace TVTest {

static CAppMain *g_pUIStringHostApp = nullptr;

void SetUIStringHostApp(CAppMain *pApp)
{
	g_pUIStringHostApp = pApp;
}

String GetUIString(UINT ID, LPCTSTR pszFallback)
{
	return GetUIStringWithLength(
		ID, pszFallback, pszFallback != nullptr ? static_cast<size_t>(::lstrlen(pszFallback)) : 0);
}


String GetUIStringWithLength(UINT ID, LPCTSTR pszFallback, size_t Length)
{
	if (g_pUIStringHostApp == nullptr)
		return pszFallback != nullptr ? String(pszFallback, Length) : String();

	const HINSTANCE hInst = g_pUIStringHostApp->GetResourceInstance();

	if (hInst != nullptr) {
		TCHAR szText[1024];
		const int Loaded = ::LoadString(hInst, ID, szText, lengthof(szText));
		if (Loaded > 0)
			return String(szText, static_cast<size_t>(Loaded));
	}

	return pszFallback != nullptr ? String(pszFallback, Length) : String();
}


LPCTSTR GetUIStringCached(UINT ID, LPCTSTR pszFallback)
{
	return GetUIStringCachedWithLength(
		ID, pszFallback, pszFallback != nullptr ? static_cast<size_t>(::lstrlen(pszFallback)) : 0);
}


LPCTSTR GetUIStringCachedWithLength(UINT ID, LPCTSTR pszFallback, size_t Length)
{
	// No lookup before the app exists: re-entering GetAppClass()'s static deadlocks. No host: return the fallback uncached.
	if (g_pUIStringHostApp == nullptr)
		return pszFallback;

	static std::mutex CacheLock;
	static std::map<UINT, String> Cache;
	std::lock_guard<std::mutex> Lock(CacheLock);
	auto it = Cache.find(ID);
	if (it == Cache.end())
		it = Cache.emplace(ID, GetUIStringWithLength(ID, pszFallback, Length)).first;
	return it->second.c_str();
}


LPCTSTR GetUIStringFilterCachedWithLength(UINT ID, LPCTSTR pszFallback, size_t Length)
{
	// OPENFILENAME reads the filter until two NULs; keep a trailing NUL of our own
	// because LoadString's count does not include one (and rc.exe drops the last \0).
	static std::mutex CacheLock;
	static std::map<UINT, String> Cache;
	std::lock_guard<std::mutex> Lock(CacheLock);
	auto it = Cache.find(ID);
	if (it == Cache.end()) {
		String Text = GetUIStringWithLength(ID, pszFallback, Length);
		if (Text.empty() || Text.back() != TEXT('\0'))
			Text.push_back(TEXT('\0'));
		it = Cache.emplace(ID, std::move(Text)).first;
	}
	return it->second.c_str();
}


String GetUIStringFor(bool fEnglish, UINT ID, LPCTSTR pszFallback)
{
	HINSTANCE hInst;
	bool fLoaded = false;

	if (fEnglish) {
		TCHAR szPath[MAX_PATH];
		::GetModuleFileName(nullptr, szPath, MAX_PATH);
		::PathRemoveFileSpec(szPath);

		String Path = szPath;
		Path += TEXT("\\TVTest.en-US.dll");

		hInst = ::LoadLibraryEx(Path.c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE);
		fLoaded = hInst != nullptr;
	} else {
		hInst = ::GetModuleHandle(nullptr);
	}

	TCHAR szText[512];
	String Result;

	if (hInst != nullptr && ::LoadString(hInst, ID, szText, lengthof(szText)) > 0)
		Result = szText;
	else
		Result = pszFallback != nullptr ? pszFallback : TEXT("");

	if (fLoaded)
		::FreeLibrary(hInst);

	return Result;
}


String FormatLocationCount(int Count)
{
	TCHAR szCount[64];

	::_sntprintf_s(
		szCount, lengthof(szCount), _TRUNCATE,
		GetUIString(IDS_UI_EWBS_LOCATIONS, TEXT("%d 地域")).c_str(), Count);

	return String(szCount);
}


String FormatUIString(UINT ID, LPCTSTR pszFallback, int Number)
{
	TCHAR szText[256];

	::_sntprintf_s(
		szText, lengthof(szText), _TRUNCATE,
		GetUIString(ID, pszFallback).c_str(), Number);

	return String(szText);
}


String FormatServiceName(int Number)
{
	return FormatUIString(IDS_UI_SERVICE_NAME, GetUIStringCached(60862, TEXT("サービス%d")), Number);
}


size_t FormatServiceName(LPTSTR pszText, size_t MaxText, int Number)
{
	if (pszText == nullptr || MaxText < 1)
		return 0;

	const int Length = ::_sntprintf_s(
		pszText, MaxText, _TRUNCATE,
		GetUIString(IDS_UI_SERVICE_NAME, TEXT("サービス%d")).c_str(), Number);

	return Length > 0 ? static_cast<size_t>(Length) : 0;
}

}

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


#ifndef TVTEST_VERSION_H
#define TVTEST_VERSION_H


#define VERSION_MAJOR    0
#define VERSION_MINOR    10
#define VERSION_BUILD    0
#define VERSION_REVISION 0

#define VERSION_TEXT_A "0.10.0"

// 上流の番号 (VERSION_TEXT_A) はプラグインが数値と "0.10.0" の文字列を見ているため残す。
#define PHL_VERSION_MAJOR 0
#define PHL_VERSION_MINOR 1

#define PHL_UPSTREAM_BASE_A "53a17dde"

#ifndef RC_INVOKED
#if __has_include("TVTestVersionHash.h")
#include "TVTestVersionHash.h"
#define VERSION_HASH_W   LTEXT(VERSION_HASH_A)
#endif
#if __has_include("TVTestBuildNumber.h")
#include "TVTestBuildNumber.h"
#endif
#endif

#define VERSION_TEXT_W   LTEXT(VERSION_TEXT_A)
#define PHL_UPSTREAM_BASE_W LTEXT(PHL_UPSTREAM_BASE_A)

#define PHL_STRINGIZE_(text) #text
#define PHL_STRINGIZE(text)  PHL_STRINGIZE_(text)
#ifndef TVTEST_BUILD_NUMBER
#define TVTEST_BUILD_NUMBER 0
#endif
#define PHL_VERSION_TEXT_A \
	PHL_STRINGIZE(PHL_VERSION_MAJOR) "." PHL_STRINGIZE(PHL_VERSION_MINOR) "." PHL_STRINGIZE(TVTEST_BUILD_NUMBER)
#define PHL_VERSION_TEXT_W LTEXT(PHL_VERSION_TEXT_A)

#ifndef UNICODE
#define VERSION_TEXT     VERSION_TEXT_A
#ifdef VERSION_HASH_A
#define VERSION_HASH     VERSION_HASH_A
#endif
#define PHL_VERSION_TEXT PHL_VERSION_TEXT_A
#define PHL_UPSTREAM_BASE PHL_UPSTREAM_BASE_A
#else
#define VERSION_TEXT     VERSION_TEXT_W
#ifdef VERSION_HASH_W
#define VERSION_HASH     VERSION_HASH_W
#endif
#define PHL_VERSION_TEXT PHL_VERSION_TEXT_W
#define PHL_UPSTREAM_BASE PHL_UPSTREAM_BASE_W
#endif

#if defined(_M_IX86)
#define VERSION_PLATFORM TEXT("x86")
#elif defined(_M_X64)
#define VERSION_PLATFORM TEXT("x64")
#endif

#ifdef VERSION_HASH
#define BUILD_ID_TEXT TEXT("[") VERSION_HASH TEXT("]")
#else
#define BUILD_ID_TEXT TEXT("")
#endif

#define ABOUT_VERSION_TEXT APP_NAME TEXT(" ver.") PHL_VERSION_TEXT TEXT(" ") BUILD_ID_TEXT

#define ABOUT_BASE_TEXT TEXT("Based on TVTest ") VERSION_TEXT TEXT(" develop (upstream ") PHL_UPSTREAM_BASE TEXT(")")


#endif

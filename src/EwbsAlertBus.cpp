/*
  TVTest
  Copyright(c) 2008-2020 DBCTRADO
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
#include <atomic>
#include "TVTest.h"
#include "EwbsAlertBus.h"
#include "LibISDB/LibISDB/Base/FileStream.hpp"
#include "Common/DebugDef.h"


namespace TVTest
{

namespace
{

constexpr LPCTSTR HISTORY_FILE_EXTENSION = TEXT(".ewbs.jsonl");
constexpr LPCTSTR LATEST_FILE_EXTENSION = TEXT(".ewbs.latest.json");

// Atomic: Publish() can run on any analyser-filter thread; file writes below are unlocked only with a single producer.
std::atomic<unsigned int> g_Sequence{0};


std::string ToUTF8(const String &Text)
{
	if (Text.empty())
		return std::string();

	const int Length = ::WideCharToMultiByte(
		CP_UTF8, 0, Text.c_str(), static_cast<int>(Text.size()),
		nullptr, 0, nullptr, nullptr);
	if (Length <= 0)
		return std::string();

	std::string Utf8(static_cast<size_t>(Length), '\0');
	::WideCharToMultiByte(
		CP_UTF8, 0, Text.c_str(), static_cast<int>(Text.size()),
		Utf8.data(), Length, nullptr, nullptr);

	return Utf8;
}


void AppendJSONString(std::string *pJSON, const String &Text)
{
	pJSON->push_back('"');

	for (const char Ch : ToUTF8(Text)) {
		switch (Ch) {
		case '"':  *pJSON += "\\\""; break;
		case '\\': *pJSON += "\\\\"; break;
		case '\b': *pJSON += "\\b"; break;
		case '\f': *pJSON += "\\f"; break;
		case '\n': *pJSON += "\\n"; break;
		case '\r': *pJSON += "\\r"; break;
		case '\t': *pJSON += "\\t"; break;
		default:
			if (static_cast<unsigned char>(Ch) < 0x20) {
				char szEscape[8];
				::sprintf_s(szEscape, "\\u%04X", static_cast<unsigned char>(Ch));
				*pJSON += szEscape;
			} else {
				pJSON->push_back(Ch);
			}
			break;
		}
	}

	pJSON->push_back('"');
}


String AreaCodeHex(uint16_t Code)
{
	TCHAR szCode[8];

	::_sntprintf_s(szCode, _countof(szCode), _TRUNCATE, TEXT("%03X"), Code);

	return szCode;
}


class CJSONArray;

class CJSONWriter
{
public:
	explicit CJSONWriter(std::string *pJSON)
		: m_pJSON(pJSON)
	{
		m_pJSON->push_back('{');
	}

	~CJSONWriter()
	{
		m_pJSON->push_back('}');
	}

	CJSONWriter Object(const char *pszName)
	{
		Name(pszName);
		return CJSONWriter(m_pJSON);
	}

	CJSONArray Array(const char *pszName);

	void String(const char *pszName, const String &Text)
	{
		Name(pszName);
		AppendJSONString(m_pJSON, Text);
	}

	void Bool(const char *pszName, bool fValue)
	{
		Name(pszName);
		*m_pJSON += fValue ? "true" : "false";
	}

	void Int(const char *pszName, int Value)
	{
		char szValue[16];

		Name(pszName);
		::sprintf_s(szValue, "%d", Value);
		*m_pJSON += szValue;
	}

private:
	void Name(const char *pszName)
	{
		if (!m_fFirst)
			m_pJSON->push_back(',');
		m_fFirst = false;

		m_pJSON->push_back('"');
		*m_pJSON += pszName;
		*m_pJSON += "\":";
	}

	std::string *m_pJSON;
	bool m_fFirst = true;
};


class CJSONArray
{
public:
	explicit CJSONArray(std::string *pJSON)
		: m_pJSON(pJSON)
	{
		m_pJSON->push_back('[');
	}

	~CJSONArray()
	{
		m_pJSON->push_back(']');
	}

	CJSONWriter Object()
	{
		Separate();
		return CJSONWriter(m_pJSON);
	}

private:
	void Separate()
	{
		if (!m_fFirst)
			m_pJSON->push_back(',');
		m_fFirst = false;
	}

	std::string *m_pJSON;
	bool m_fFirst = true;
};


CJSONArray CJSONWriter::Array(const char *pszName)
{
	Name(pszName);
	return CJSONArray(m_pJSON);
}


void GetTimeTexts(String *pLocal, String *pUTC)
{
	SYSTEMTIME stLocal, stUTC;
	TIME_ZONE_INFORMATION tzi = {};
	TCHAR szText[64];

	::GetLocalTime(&stLocal);
	::GetSystemTime(&stUTC);

	const DWORD Zone = ::GetTimeZoneInformation(&tzi);
	LONG Bias = tzi.Bias;
	if (Zone == TIME_ZONE_ID_DAYLIGHT)
		Bias += tzi.DaylightBias;
	else if (Zone == TIME_ZONE_ID_STANDARD)
		Bias += tzi.StandardBias;
	const int Offset = -static_cast<int>(Bias);
	const int AbsOffset = Offset < 0 ? -Offset : Offset;

	::_sntprintf_s(
		szText, _countof(szText), _TRUNCATE,
		TEXT("%04d-%02d-%02dT%02d:%02d:%02d%s%02d:%02d"),
		stLocal.wYear, stLocal.wMonth, stLocal.wDay,
		stLocal.wHour, stLocal.wMinute, stLocal.wSecond,
		Offset < 0 ? TEXT("-") : TEXT("+"),
		AbsOffset / 60, AbsOffset % 60);
	*pLocal = szText;

	::_sntprintf_s(
		szText, _countof(szText), _TRUNCATE,
		TEXT("%04d-%02d-%02dT%02d:%02d:%02dZ"),
		stUTC.wYear, stUTC.wMonth, stUTC.wDay,
		stUTC.wHour, stUTC.wMinute, stUTC.wSecond);
	*pUTC = szText;
}


std::string BuildRecord(const CEwbsAlertBus::Alert &Alert, unsigned int Sequence)
{
	String LocalText, UTCText;
	std::string JSON;

	GetTimeTexts(&LocalText, &UTCText);

	{
		String Id = TEXT("tvtest-phl-");

		for (const TCHAR Ch : LocalText) {
			if (Ch != TEXT(':'))
				Id.push_back(Ch);
		}
		Id += TEXT("-");
		Id += std::to_wstring(Sequence);

		JSON.reserve(1024);

		const String Sender =
			!Alert.ServiceName.empty() ? Alert.ServiceName
			: !Alert.ProviderName.empty() ? Alert.ProviderName
			: String(TEXT("TVTest-PHL"));

		CJSONWriter Record(&JSON);
		Record.String("contract", CEwbsAlertBus::CONTRACT_NAME);
		Record.Int("version", CEwbsAlertBus::CONTRACT_VERSION);
		Record.Int("sequence", static_cast<int>(Sequence));
		Record.String(
			"state",
			Alert.State == CEwbsAlertBus::State::Active ? TEXT("active") : TEXT("ended"));
		Record.String("received_at", LocalText);
		Record.String("received_at_utc", UTCText);

		{
			CJSONWriter Transport = Record.Object("transport");

			Transport.Int("network_id", Alert.NetworkID);
			Transport.Int("transport_stream_id", Alert.TransportStreamID);
			Transport.Int("service_id", Alert.ServiceID);
			Transport.String("service_name", Alert.ServiceName);
			Transport.String("provider_name", Alert.ProviderName);
		}

		{
			CJSONWriter Descriptor = Record.Object("descriptor");

			Descriptor.Bool("start_end_flag", Alert.fStartEndFlag);
			Descriptor.Bool("signal_level", Alert.fSignalLevel);
		}

		{
			CJSONArray Areas = Record.Array("areas");

			for (const CEwbsAlertBus::Area &Area : Alert.Areas) {
				CJSONWriter AreaObject = Areas.Object();

				AreaObject.Int("code", Area.Code);
				AreaObject.String("code_hex", AreaCodeHex(Area.Code));
				AreaObject.String("allocation", Area.Allocation);
				AreaObject.String("kind", Area.Kind);
				AreaObject.String("name", Area.Name);
				if (!Area.Zone.empty())
					AreaObject.String("zone", Area.Zone);
				if (!Area.Region.empty())
					AreaObject.String("region", Area.Region);
			}
		}

		Record.String("area_text", Alert.AreaText);
		Record.String("banner_text", Alert.BannerText);

		{
			CJSONWriter Viewer = Record.Object("viewer");

			Viewer.Bool("location_set", Alert.LocationCode != 0);
			Viewer.Int("location_code", Alert.LocationCode);
			Viewer.String("location_code_hex", AreaCodeHex(Alert.LocationCode));
			// covers_location is for now: an ended alert covers nothing; the historical answer is covers_location_at_alert.
			Viewer.Bool(
				"covers_location",
				Alert.State == CEwbsAlertBus::State::Active && Alert.fCoversLocation);
			Viewer.Bool("covers_location_at_alert", Alert.fCoversLocation);
			Viewer.Bool("relevant", Alert.fRelevant);
		}

		{
			CJSONWriter Cap = Record.Object("cap");

			Cap.String("identifier", Id);
			Cap.String("sender", Sender);
			Cap.String("sent", LocalText);
			Cap.String(
				"msgType",
				Alert.State == CEwbsAlertBus::State::Active ? TEXT("Alert") : TEXT("Cancel"));
			Cap.String("scope", TEXT("Public"));

			{
				CJSONWriter Info = Cap.Object("info");

				Info.String("event", TEXT("EWBS"));
				Info.String("eventCode", TEXT("EWBS"));

				{
					CJSONArray CapAreas = Info.Array("area");

					for (const CEwbsAlertBus::Area &Area : Alert.Areas) {
						CJSONWriter CapArea = CapAreas.Object();

						CapArea.String(
							"areaDesc",
							Area.Name.empty()
								? String(TEXT("[")) + AreaCodeHex(Area.Code) + TEXT("]")
								: Area.Name);
						{
							CJSONWriter Geocode = CapArea.Object("geocode");

							Geocode.String("valueName", TEXT("ISDB-T area code"));
							Geocode.String("value", AreaCodeHex(Area.Code));
						}
					}
				}
			}
		}
	}

	return JSON;
}


bool MakeFilePath(LPCTSTR pszExtension, String *pPath)
{
	TCHAR szFileName[MAX_PATH];
	const DWORD Length = ::GetModuleFileName(nullptr, szFileName, _countof(szFileName));

	if (Length == 0 || Length >= _countof(szFileName))
		return false;
	if (!::PathRenameExtension(szFileName, pszExtension))
		return false;

	*pPath = szFileName;

	return true;
}


bool WriteFileContents(const String &FileName, const std::string &Contents, bool fAppend)
{
	LibISDB::FileStream Stream;
	LibISDB::FileStream::OpenFlag Flags =
		LibISDB::FileStream::OpenFlag::Write |
		LibISDB::FileStream::OpenFlag::Create |
		LibISDB::FileStream::OpenFlag::ShareRead;

	// The history is append-only; the latest record is written to a sibling and atomically
	// renamed, so a reader starting late never sees the file empty or half written.
	const String TargetName = fAppend ? FileName : FileName + TEXT(".tmp");

	if (fAppend)
		Flags |= LibISDB::FileStream::OpenFlag::Append;
	else
		Flags |= LibISDB::FileStream::OpenFlag::Truncate;

	if (!Stream.Open(TargetName, Flags))
		return false;

	const bool fOK =
		Contents.empty()
		|| Stream.Write(Contents.data(), Contents.size()) == Contents.size();

	Stream.Close();

	if (!fOK) {
		if (!fAppend)
			::DeleteFile(TargetName.c_str());
		return false;
	}

	if (!fAppend) {
		if (!::MoveFileEx(
				TargetName.c_str(), FileName.c_str(),
				MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
			::DeleteFile(TargetName.c_str());
			return false;
		}
	}

	return true;
}

}


bool CEwbsAlertBus::Publish(const Alert &Alert)
{
	String HistoryPath, LatestPath;

	if (!GetHistoryFilePath(&HistoryPath) || !GetLatestFilePath(&LatestPath))
		return false;

	const unsigned int Sequence = ++g_Sequence;
	std::string Record = BuildRecord(Alert, Sequence);

	Record.push_back('\n');

	if (!WriteFileContents(LatestPath, Record, false))
		return false;

	WriteFileContents(HistoryPath, Record, true);

	const UINT Message = GetNotifyMessage();

	if (Message != 0)
		::PostMessage(HWND_BROADCAST, Message, static_cast<WPARAM>(Sequence), 0);

	return true;
}


UINT CEwbsAlertBus::GetNotifyMessage()
{
	static const UINT Message = ::RegisterWindowMessage(NOTIFY_MESSAGE_NAME);

	return Message;
}


bool CEwbsAlertBus::GetHistoryFilePath(String *pPath)
{
	return MakeFilePath(HISTORY_FILE_EXTENSION, pPath);
}


bool CEwbsAlertBus::GetLatestFilePath(String *pPath)
{
	return MakeFilePath(LATEST_FILE_EXTENSION, pPath);
}

}

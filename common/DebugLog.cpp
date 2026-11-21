#ifdef _KERNEL_MODE
#include "pch.h"
#include "kstl_common.h"
#include "kstl_queue.h"

static WCHAR* g_wszLogPath = NULL;
static BOOLEAN			g_bCanMakeLogFile = FALSE;	// Can Make Log File
static HANDLE			g_hDebugLogWrite = NULL;
static HANDLE			g_hLogThread = NULL;

static KSTL_QUEUE		g_LogQueue;					// CHAR* (UTF-8, 스레드가 해제)
static KEVENT			g_LogEvent;
static EX_RUNDOWN_REF	g_LogMutex;
static volatile LONG	g_bLogStop = FALSE;

#else
#include <Windows.h>
#include <string>
#include <stdarg.h>
#include "UserUtil.h"

static std::wstring     g_wstrLogPath;
static BOOL             g_bInitialized = FALSE;
static CRITICAL_SECTION g_csDebugWrite;

#endif

#include "DebugLog.h"


// Log level -> string
static const wchar_t* GetLevelStr(DBG_LEVEL level)
{
	const wchar_t* pwszLevel = L"???";

	switch (level)
	{
	case DBG_LEVEL_LOG:   pwszLevel = L"LOG";   break;
	case DBG_LEVEL_WARN:  pwszLevel = L"WARN";  break;
	case DBG_LEVEL_ERROR: pwszLevel = L"ERROR"; break;
	case DBG_LEVEL_DEBUG: pwszLevel = L"DEBUG"; break;
	default:              break;
	}
	return pwszLevel;
}

void ReleaseDebugLog(_In_ VOID)
{
#ifdef _KERNEL_MODE
	if (g_bCanMakeLogFile)
	{
		g_bCanMakeLogFile = FALSE;
		ExWaitForRundownProtectionRelease(&g_LogMutex);	// 진행 중인 Push 완료 대기

		InterlockedExchange(&g_bLogStop, TRUE);

		KeSetEvent(&g_LogEvent, IO_NO_INCREMENT, FALSE);
		NTSTATUS status= ZwWaitForSingleObject(g_hLogThread, FALSE, NULL);	// 남은 로그 기록 + 파일 닫기까지 대기
		DBG_DEBUG("%s, ZwWaitForSingleObject status(0x%08X)", __FUNCTIONW__, status);

		ZwClose(g_hLogThread);
		g_hLogThread = NULL;

		KstlQueueUninit(&g_LogQueue);
	}

	// 스레드가 경로를 사용하므로 스레드 종료 후 해제
	if (g_wszLogPath)
	{
		ExFreePoolWithTag(g_wszLogPath, KSTL_TAG_DBG);
		g_wszLogPath = NULL;
	}
#else
	if (g_bInitialized)
	{
		DeleteCriticalSection(&g_csDebugWrite);
		g_bInitialized = FALSE;
	}
#endif
}

// ================================================================
//  KERNEL MODE
// ================================================================
#ifdef _KERNEL_MODE

static NTSTATUS QueryRegistryValue(PUNICODE_STRING RegistryPath, PCWSTR pwszValueName, PKEY_VALUE_PARTIAL_INFORMATION* Info)
{
	NTSTATUS status;
	OBJECT_ATTRIBUTES objAttr;
	UNICODE_STRING valueName;
	HANDLE hKey;
	PKEY_VALUE_PARTIAL_INFORMATION KeyValueInformation;
	ULONG KeyValueInformationLen;
	ULONG resultLen;

	InitializeObjectAttributes(&objAttr, RegistryPath, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);

	status = ZwOpenKey(&hKey, KEY_READ, &objAttr);
	if (status == STATUS_SUCCESS)
	{
		RtlInitUnicodeString(&valueName, pwszValueName);
		KeyValueInformationLen = sizeof(KEY_VALUE_PARTIAL_INFORMATION) + MAX_PATH * sizeof(WCHAR);
		KeyValueInformation = (PKEY_VALUE_PARTIAL_INFORMATION)ExAllocatePool2(POOL_FLAG_NON_PAGED, KeyValueInformationLen, KSTL_TAG_DBG);
		if (KeyValueInformation == 0)
		{
			ZwClose(hKey);
			return STATUS_NO_MEMORY;
		}

		status = ZwQueryValueKey(hKey, &valueName,
			KeyValuePartialInformation,
			KeyValueInformation,
			KeyValueInformationLen,
			&resultLen);

		if (status == STATUS_BUFFER_TOO_SMALL || status == STATUS_BUFFER_OVERFLOW)
		{
			ExFreePoolWithTag(KeyValueInformation, KSTL_TAG_DBG);
			KeyValueInformationLen = resultLen;
			KeyValueInformation = (PKEY_VALUE_PARTIAL_INFORMATION)ExAllocatePool2(POOL_FLAG_NON_PAGED, KeyValueInformationLen, KSTL_TAG_DBG);
			if (KeyValueInformation == 0)
			{
				ZwClose(hKey);
				return STATUS_NO_MEMORY;
			}

			status = ZwQueryValueKey(hKey, &valueName,
				KeyValuePartialInformation,
				KeyValueInformation,
				KeyValueInformationLen,
				&resultLen);
		}

		if (status == STATUS_SUCCESS)
		{
			if (Info)
			{
				PKEY_VALUE_PARTIAL_INFORMATION pOut =
					(PKEY_VALUE_PARTIAL_INFORMATION)ExAllocatePool2(POOL_FLAG_NON_PAGED, KeyValueInformationLen, KSTL_TAG_DBG);

				if (pOut)
				{
					RtlCopyMemory(pOut, KeyValueInformation, KeyValueInformationLen);
					*Info = pOut;
				}
				else
				{
					*Info = NULL;
					status = STATUS_INSUFFICIENT_RESOURCES;
				}
			}
		}

		ExFreePoolWithTag(KeyValueInformation, KSTL_TAG_DBG);
		ZwClose(hKey);
	}

	return status;
}

// "YYYY-MM-DD HH:MM:SS"
static void GetTimeStr(_In_ const LARGE_INTEGER* pSysTime, WCHAR* wszBuf, size_t nBufSize)
{
	LARGE_INTEGER localTime;
	TIME_FIELDS   tf;

	ExSystemTimeToLocalTime((PLARGE_INTEGER)pSysTime, &localTime);
	RtlTimeToTimeFields(&localTime, &tf);

	RtlStringCchPrintfExW(
		wszBuf, nBufSize,       
		NULL,                    
		NULL,                    
		0,                      
		L"%02d-%02d-%02d %02d_%02d_%02d",
		(int)tf.Year, (int)tf.Month, (int)tf.Day,
		(int)tf.Hour, (int)tf.Minute, (int)tf.Second);
}

// Create the directory or Log File
static NTSTATUS CreateFileObject(
	_In_      PCWSTR      pwszLogFilePath,
	_In_      ACCESS_MASK DesiredAccess,
	_In_      ULONG       CreateOptions,
	_Out_opt_ PHANDLE     phHandle = NULL)
{
	NTSTATUS          status;
	UNICODE_STRING    path;
	OBJECT_ATTRIBUTES objAttr;
	IO_STATUS_BLOCK   ioStatus;
	HANDLE            hFile = NULL;

	if (phHandle)
		*phHandle = NULL;

	RtlInitUnicodeString(&path, pwszLogFilePath);
	InitializeObjectAttributes(&objAttr, &path,
		OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);

	status = ZwCreateFile(&hFile,
		DesiredAccess | SYNCHRONIZE,
		&objAttr,
		&ioStatus,
		NULL,
		FILE_ATTRIBUTE_NORMAL,
		FILE_SHARE_READ | FILE_SHARE_WRITE,
		FILE_OPEN_IF,
		CreateOptions | FILE_SYNCHRONOUS_IO_NONALERT,
		NULL,
		0);

	if (NT_SUCCESS(status))
	{
		if (phHandle)
		{
			*phHandle = hFile;
		}
		else
		{
			ZwClose(hFile);
		}
	}

	return status;
}

// Append to end of file
static NTSTATUS WriteLog(_In_ HANDLE hFile, _In_reads_bytes_(cbData) PVOID pData, _In_ ULONG cbData)
{
	IO_STATUS_BLOCK ioStatus;
	LARGE_INTEGER   offset;

	offset.HighPart = -1;
	offset.LowPart = FILE_WRITE_TO_END_OF_FILE;

	return ZwWriteFile(hFile, NULL, NULL, NULL, &ioStatus, pData, cbData, &offset, NULL);
}

typedef struct _LOG_ENTRY
{
	DBG_LEVEL		level;
	LARGE_INTEGER	sysTime;
	WCHAR*	pwszFmt;
} LOG_ENTRY;

static VOID OutputLogEntry(_In_ const LOG_ENTRY* pLogEntry)
{
	WCHAR	wszTime[32] = { 0 };
	SIZE_T	cchFmt = 0;
	SIZE_T	cchFull = 0;
	SIZE_T	cchTotal = 0;
	ULONG	nUtf8Len = 0;
	WCHAR*	pwszFull = NULL;
	CHAR*	pszUtf8 = NULL;

	RtlStringCchLengthW(pLogEntry->pwszFmt, NTSTRSAFE_MAX_CCH, &cchFmt);
	cchTotal = cchFmt + 128;

	pwszFull = (WCHAR*)ExAllocatePool2(POOL_FLAG_NON_PAGED, cchTotal * sizeof(WCHAR), KSTL_TAG_DBG);
	pszUtf8 = (CHAR*)ExAllocatePool2(POOL_FLAG_NON_PAGED, cchTotal * 3, KSTL_TAG_DBG);

	if (pwszFull && pszUtf8)
	{
		// [LEVEL][Module][Time] msg
		GetTimeStr(&pLogEntry->sysTime, wszTime, RTL_NUMBER_OF(wszTime));

		RtlStringCchPrintfW(pwszFull, cchTotal, L"[%s][%s][%s] %s",
			GetLevelStr(pLogEntry->level), DBG_MODULE_NAME, wszTime, pLogEntry->pwszFmt);

		RtlStringCchCatW(pwszFull, cchTotal, L"\n");	// 남겨 둔 1칸에 줄바꿈

		RtlStringCchLengthW(pwszFull, cchTotal, &cchFull);
		RtlUnicodeToUTF8N(pszUtf8, (ULONG)(cchTotal * 3) - 1, &nUtf8Len,
			pwszFull, (ULONG)(cchFull * sizeof(WCHAR)));

		DbgPrint("%s", pszUtf8);

		if (pLogEntry->level == DBG_LEVEL::DBG_LEVEL_DEBUG || pLogEntry->level == DBG_LEVEL::DBG_LEVEL_ERROR)
		{
			if (g_hDebugLogWrite)	// 파일 열기가 실패했을 수 있음
			{
				WriteLog(g_hDebugLogWrite, pszUtf8, nUtf8Len);
			}
		}
	}

	if (pLogEntry->pwszFmt)
	{
		ExFreePoolWithTag(pLogEntry->pwszFmt, KSTL_TAG_DBG);
	}

	if (pszUtf8)
	{
		ExFreePoolWithTag(pszUtf8, KSTL_TAG_DBG);
	}
	if (pwszFull)
	{
		ExFreePoolWithTag(pwszFull, KSTL_TAG_DBG);
	}
}

static VOID DrainLogQueue(VOID)
{
	LOG_ENTRY entry;

	while (KstlQueuePop(&g_LogQueue, &entry))
	{
		OutputLogEntry(&entry);
	}
}

VOID DebugLogWriteThreadRoutine(_In_ PVOID Context)
{
	UNREFERENCED_PARAMETER(Context);

	CreateFileObject(g_wszLogPath, FILE_APPEND_DATA, FILE_NON_DIRECTORY_FILE, &g_hDebugLogWrite);

	for (;;)
	{
		KeWaitForSingleObject(&g_LogEvent, Executive, KernelMode, FALSE, NULL);
		DrainLogQueue();
		if (InterlockedCompareExchange(&g_bLogStop, 0, 0))
			break;
	}
	DrainLogQueue();	// 종료 신호 직전에 들어온 로그까지 기록

	if (g_hDebugLogWrite)
	{
		ZwClose(g_hDebugLogWrite);
		g_hDebugLogWrite = NULL;
	}

	DBG_DEBUG("%s, Thread Finished", __FUNCTIONW__);
	return;
}

// Set log path based on registry ImagePath
NTSTATUS DebugLogInit(_In_ PDRIVER_OBJECT DriverObject, _In_ PUNICODE_STRING RegistryPath)
{
	NTSTATUS                       status;
	SIZE_T                         nKeyValueInformationLen = 0;
	PKEY_VALUE_PARTIAL_INFORMATION KeyValueInformation = NULL;
	OBJECT_ATTRIBUTES              threadAttr;

	status = QueryRegistryValue(RegistryPath, L"ImagePath", &KeyValueInformation);
	if (status == STATUS_SUCCESS && KeyValueInformation)
	{
		if ((KeyValueInformation->Type == REG_SZ || KeyValueInformation->Type == REG_EXPAND_SZ))
		{
			nKeyValueInformationLen = KeyValueInformation->DataLength + DOS_DEVICE_PREFIX_LENGTH;
			g_wszLogPath = (WCHAR*)ExAllocatePool2(POOL_FLAG_NON_PAGED, nKeyValueInformationLen, KSTL_TAG_DBG);
			if (g_wszLogPath != NULL)
			{
				if (KeyValueInformation->Type == REG_SZ)
				{
					RtlStringCbCopyW(g_wszLogPath, nKeyValueInformationLen, L"\\??\\");
				}

				RtlStringCbCatNW(g_wszLogPath, nKeyValueInformationLen,
					(PCWSTR)KeyValueInformation->Data, KeyValueInformation->DataLength);

				WCHAR* pLastSlash = wcsrchr(g_wszLogPath, L'\\');
				if (pLastSlash != NULL) *pLastSlash = L'\0';

				RtlStringCbCatW(g_wszLogPath, nKeyValueInformationLen, L"\\log");
				status = CreateFileObject(g_wszLogPath, FILE_LIST_DIRECTORY, FILE_DIRECTORY_FILE);
				if (status == STATUS_SUCCESS)
				{
					RtlStringCbCatW(g_wszLogPath, nKeyValueInformationLen, L"\\" DBG_MODULE_NAME L".log");

					status = KstlQueueInit(&g_LogQueue, sizeof(LOG_ENTRY));
					if (status == STATUS_SUCCESS)
					{
						KeInitializeEvent(&g_LogEvent, SynchronizationEvent, FALSE);
						ExInitializeRundownProtection(&g_LogMutex);
						g_bLogStop = FALSE;

						InitializeObjectAttributes(&threadAttr, NULL, OBJ_KERNEL_HANDLE, NULL, NULL);
						status = IoCreateSystemThread(DriverObject, &g_hLogThread, THREAD_ALL_ACCESS,
							&threadAttr, NULL, NULL, DebugLogWriteThreadRoutine, NULL);

						if (status == STATUS_SUCCESS)
						{
							g_bCanMakeLogFile = TRUE;
						}
						else
						{
							KstlQueueUninit(&g_LogQueue);
						}
					}
				}
			}
			else
			{
				status = STATUS_INSUFFICIENT_RESOURCES;
			}
		}
		ExFreePoolWithTag(KeyValueInformation, KSTL_TAG_DBG);
	}

	return status;
}

void ShowDebugLog(_In_ DBG_LEVEL level, _In_ const wchar_t* fmt, ...)
{
	NTSTATUS	status;
	LOG_ENTRY	Logentry = { level };
	BOOLEAN		bQueued = FALSE;
	SIZE_T		nArgsSize = wcslen(fmt) + 1024;
	va_list		args;

	KeQuerySystemTime(&Logentry.sysTime);

	Logentry.pwszFmt = (WCHAR*)ExAllocatePool2(POOL_FLAG_NON_PAGED, nArgsSize * sizeof(WCHAR), KSTL_TAG_DBG);
	if (Logentry.pwszFmt != NULL)
	{
		va_start(args, fmt);
		status = RtlStringCchVPrintfW(Logentry.pwszFmt, nArgsSize, fmt, args);
		va_end(args);

		if (status == STATUS_SUCCESS)
		{
			if (g_bCanMakeLogFile && ExAcquireRundownProtection(&g_LogMutex))
			{
				if (KstlQueuePush(&g_LogQueue, &Logentry) == STATUS_SUCCESS)
				{
					KeSetEvent(&g_LogEvent, IO_NO_INCREMENT, FALSE);
					bQueued = TRUE;
				}
				ExReleaseRundownProtection(&g_LogMutex);
			}

			if (!bQueued)
			{
				if (KeGetCurrentIrql() == PASSIVE_LEVEL)
				{
					OutputLogEntry(&Logentry);
				}
				else
				{
					ExFreePoolWithTag(Logentry.pwszFmt, KSTL_TAG_DBG);
				}
			}
		}
		else
		{
			ExFreePoolWithTag(Logentry.pwszFmt, KSTL_TAG_DBG);
		}
	}
}


// ================================================================
//  USER MODE
// ================================================================
#else

void DebugLogInit()
{
	if (!g_bInitialized)
	{
		std::wstring wstrExeDir = CUserUtil::GetCurrentProcessDir();
		if (!wstrExeDir.empty())
		{
			std::wstring wstrLogDir = wstrExeDir + L"\\log";
			if (CUserUtil::CreateDir(wstrLogDir))
			{
				g_wstrLogPath = wstrLogDir + L"\\" + DBG_MODULE_NAME + L".log";
				InitializeCriticalSection(&g_csDebugWrite);
				g_bInitialized = TRUE;
			}
		}
	}
}


// Convert WCHAR -> UTF-8 and append to file
static void WriteToFile(const std::wstring& wstrMsg)
{
	if (g_bInitialized)
	{
		// UTF-8 conversion (length includes null terminator)
		int nUtf8Len = WideCharToMultiByte(CP_UTF8, 0, wstrMsg.c_str(), -1, NULL, NULL, NULL, NULL);
		if (nUtf8Len > 0)
		{
			std::string strUtf8Buf(nUtf8Len, '\0');
			WideCharToMultiByte(CP_UTF8, 0, wstrMsg.c_str(), -1, strUtf8Buf.data(), nUtf8Len, NULL, NULL);

			// Open in append mode
			HANDLE hFile = CreateFileW(g_wstrLogPath.c_str(),
				FILE_APPEND_DATA,
				FILE_SHARE_READ | FILE_SHARE_WRITE,
				NULL,
				OPEN_ALWAYS,
				FILE_ATTRIBUTE_NORMAL,
				NULL);

			if (hFile != INVALID_HANDLE_VALUE)
			{
				// Write excluding null terminator
				DWORD dwWritten = 0;
				EnterCriticalSection(&g_csDebugWrite);
				WriteFile(hFile, strUtf8Buf.c_str(), static_cast<DWORD>(nUtf8Len - 1), &dwWritten, NULL);
				LeaveCriticalSection(&g_csDebugWrite);

				CloseHandle(hFile);
			}
		}
	}
}


void ShowDebugLog(DBG_LEVEL level, const wchar_t* pwszFmt, ...)
{
	wchar_t wszMsgBuf[1024 * 3] = { 0 };

	// User message
	va_list args;
	va_start(args, pwszFmt);
	_vsnwprintf_s(wszMsgBuf, _countof(wszMsgBuf), _TRUNCATE, pwszFmt, args);
	va_end(args);

	// [Module][Time][LEVEL] msg
	std::wstring wstrTime = CUserUtil::GetLocalTimeStr();
	std::wstring wstrFullMsg(
		L"[" + std::wstring(GetLevelStr(level)) +
		L"][" + DBG_MODULE_NAME +
		L"][" + wstrTime +
		L"] " + wszMsgBuf + L"\n");

	OutputDebugStringW(wstrFullMsg.c_str());

	if (level == DBG_LEVEL::DBG_LEVEL_ERROR)
	{
		WriteToFile(wstrFullMsg);
	}
}

#endif
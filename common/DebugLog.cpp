#ifdef _KERNEL_MODE
#include "pch.h"
#include "kstl_common.h"
#include "kstl_queue.h"

static WCHAR*			g_wszLogPath = NULL;		// 로그 파일 경로
static BOOLEAN			g_bCanMakeLogFile = FALSE;	// 로그 파일 사용 가능 여부
static HANDLE			g_hDebugLogWrite = NULL;	// 로그 파일 핸들
static HANDLE			g_hLogThread = NULL;		// 로그 스레드 핸들

static KSTL_QUEUE		g_LogQueue;					// 로그 큐 (LOG_ENTRY)
static KEVENT			g_LogEvent;					// 로그 스레드 깨우는 이벤트
static EX_RUNDOWN_REF	g_LogMutex;					// 종료 시 진행 중인 Push 대기용
static volatile LONG	g_bLogStop = FALSE;			// 로그 스레드 종료 신호

#else
#include <Windows.h>
#include <string>
#include <stdarg.h>
#include "UserUtil.h"

static std::wstring     g_wstrLogPath;				// 로그 파일 경로
static BOOL             g_bInitialized = FALSE;		// DebugLogInit 성공 여부
static CRITICAL_SECTION g_csDebugWrite;				// 파일 쓰기 동기화

#endif

#include "DebugLog.h"


/**
 * @details 로그 레벨 값을 출력용 문자열로 바꿉니다.
 * @param[in] level 로그 레벨
 * @return const wchar_t* 레벨 문자열 ("LOG", "WARN", "ERROR", "DEBUG"), 모르는 값이면 "???"
 * @see ShowDebugLog()
 * @author 이관호 (2026-10-17) 최초 작성
 */
static const wchar_t* GetLevelStr(_In_ DBG_LEVEL level)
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

/**
 * @details 로그를 종료합니다.
 *          [커널] 새 로그를 막고, 로그 스레드가 남은 로그를 모두 기록할 때까지 기다린 뒤 큐와 경로를 해제합니다.
 *          [유저] 파일 기록용 크리티컬 섹션을 해제합니다.
 * @warning [커널] DriverUnload 마지막에 호출해야 합니다. 이후 로그는 DbgPrint로만 출력됩니다.
 * @see DebugLogInit()
 * @author 이관호 (2026-10-17) 최초 작성
 * @author 이관호 (2026-11-08) 수정 - 로그 스레드 종료 처리 추가
 */
void ReleaseDebugLog(_In_ VOID)
{
#ifdef _KERNEL_MODE
	if (g_bCanMakeLogFile)
	{
		g_bCanMakeLogFile = FALSE;						// 새 로그 큐 진입 차단
		ExWaitForRundownProtectionRelease(&g_LogMutex);	// 진행 중인 Push 완료 대기

		// 스레드에 종료 신호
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

/**
 * @details 레지스트리 키에서 값 하나를 읽어 복사본으로 돌려줍니다.
 * @param[in] RegistryPath 레지스트리 키 경로
 * @param[in] pwszValueName 읽을 값 이름
 * @param[out] Info 읽은 값 (호출자가 ExFreePoolWithTag로 해제)
 * @return NTSTATUS 성공 시 STATUS_SUCCESS
 * @see DebugLogInit()
 * @author 이관호 (2026-10-17) 최초 작성
 */
static NTSTATUS QueryRegistryValue(_In_ PUNICODE_STRING RegistryPath, _In_ PCWSTR pwszValueName, _Out_ PKEY_VALUE_PARTIAL_INFORMATION* Info)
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
		// MAX_PATH 크기로 먼저 조회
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

		// 버퍼가 작으면 필요한 크기로 다시 할당 후 재조회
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
			// 호출자에게 넘길 복사본 생성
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

/**
 * @details 시스템 시간(UTC)을 로컬 시간 문자열로 바꿉니다.
 *          형식은 "YYYY-MM-DD HH_MM_SS"입니다.
 * @param[in] pSysTime 시스템 시간 (KeQuerySystemTime 값)
 * @param[out] wszBuf 결과 문자열 버퍼
 * @param[in] nBufSize 버퍼 크기 (문자 수)
 * @see OutputLogEntry()
 * @author 이관호 (2026-10-17) 최초 작성
 */
static void GetTimeStr(_In_ const LARGE_INTEGER* pSysTime, _Out_writes_(nBufSize) WCHAR* wszBuf, _In_ size_t nBufSize)
{
	LARGE_INTEGER localTime;
	TIME_FIELDS   tf;

	// 로컬 시간으로 변환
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

/**
 * @details 파일이나 폴더를 엽니다. 없으면 새로 만듭니다.
 * @param[in] pwszLogFilePath 경로 (\??\ 형식)
 * @param[in] DesiredAccess 접근 권한
 * @param[in] CreateOptions FILE_DIRECTORY_FILE(폴더) 또는 FILE_NON_DIRECTORY_FILE(파일)
 * @param[out] phHandle 열린 핸들, NULL이면 열고 바로 닫음 (폴더 생성용)
 * @return NTSTATUS 성공 시 STATUS_SUCCESS
 * @see DebugLogInit(), DebugLogWriteThreadRoutine()
 * @author 이관호 (2026-10-17) 최초 작성
 */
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

	// 없으면 새로 만듦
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

/**
 * @details 데이터를 파일 끝에 이어서 씁니다.
 * @param[in] hFile 로그 파일 핸들
 * @param[in] pData 쓸 데이터 (UTF-8)
 * @param[in] cbData 데이터 크기 (바이트)
 * @return NTSTATUS ZwWriteFile 결과
 * @see OutputLogEntry()
 * @author 이관호 (2026-10-17) 최초 작성
 */
static NTSTATUS WriteLog(_In_ HANDLE hFile, _In_reads_bytes_(cbData) PVOID pData, _In_ ULONG cbData)
{
	IO_STATUS_BLOCK ioStatus;
	LARGE_INTEGER   offset;

	// 파일 끝에 쓰기
	offset.HighPart = -1;
	offset.LowPart = FILE_WRITE_TO_END_OF_FILE;

	return ZwWriteFile(hFile, NULL, NULL, NULL, &ioStatus, pData, cbData, &offset, NULL);
}

// 로그 큐 항목 (ShowDebugLog에서 만들고 로그 스레드에서 출력)
typedef struct _LOG_ENTRY
{
	DBG_LEVEL		level;		// 로그 레벨
	LARGE_INTEGER	sysTime;	// 로그 발생 시간 (UTC)
	WCHAR*	pwszFmt;			// 완성된 메시지 (출력 후 해제)
} LOG_ENTRY;

/**
 * @details 로그 하나를 "[레벨][모듈][시간] 메시지" 형식으로 만들어 DbgPrint로 출력하고,
 *          DEBUG/ERROR 레벨은 로그 파일에도 기록합니다.
 * @param[in] pLogEntry 출력할 로그 항목
 * @warning pLogEntry->pwszFmt는 이 함수에서 해제합니다.
 * @see DrainLogQueue(), ShowDebugLog()
 * @author 이관호 (2026-11-08) 최초 작성
 */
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
	cchTotal = cchFmt + 128;	// 앞에 붙는 [레벨][모듈][시간] 자리

	pwszFull = (WCHAR*)ExAllocatePool2(POOL_FLAG_NON_PAGED, cchTotal * sizeof(WCHAR), KSTL_TAG_DBG);
	pszUtf8 = (CHAR*)ExAllocatePool2(POOL_FLAG_NON_PAGED, cchTotal * 3, KSTL_TAG_DBG);	// UTF-8 변환용 버퍼

	if (pwszFull && pszUtf8)
	{
		// 형식: [레벨][모듈][시간] 메시지
		GetTimeStr(&pLogEntry->sysTime, wszTime, RTL_NUMBER_OF(wszTime));

		RtlStringCchPrintfW(pwszFull, cchTotal, L"[%s][%s][%s] %s",
			GetLevelStr(pLogEntry->level), DBG_MODULE_NAME, wszTime, pLogEntry->pwszFmt);

		RtlStringCchCatW(pwszFull, cchTotal, L"\n");	// 남겨 둔 1칸에 줄바꿈

		// UTF-8로 변환 (파일 인코딩)
		RtlStringCchLengthW(pwszFull, cchTotal, &cchFull);
		RtlUnicodeToUTF8N(pszUtf8, (ULONG)(cchTotal * 3) - 1, &nUtf8Len,
			pwszFull, (ULONG)(cchFull * sizeof(WCHAR)));

		DbgPrint("%s", pszUtf8);

		// DEBUG/ERROR만 파일에 기록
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

/**
 * @details 로그 큐에 쌓인 항목을 모두 꺼내 출력합니다.
 * @warning 로그 스레드에서만 호출합니다.
 * @see DebugLogWriteThreadRoutine()
 * @author 이관호 (2026-11-08) 최초 작성
 */
static VOID DrainLogQueue(VOID)
{
	LOG_ENTRY entry;

	while (KstlQueuePop(&g_LogQueue, &entry))
	{
		OutputLogEntry(&entry);
	}
}

/**
 * @details 로그 출력과 저장을 전담하는 스레드입니다.
 *          이벤트를 받으면 큐를 비우고, 종료 신호를 받으면 남은 로그까지 기록한 뒤 파일을 닫고 끝냅니다.
 * @param[in] Context 사용 안 함
 * @warning 로그 파일은 이 스레드에서만 열고 닫습니다.
 * @remark 콜백에서 로그를 버리지 않으려고 출력/저장을 이 스레드로 옮김
 * @see ShowDebugLog(), ReleaseDebugLog()
 * @author 이관호 (2026-11-08) 최초 작성
 * @author 이관호 (2026-11-21) 수정 - 로그 출력도 이 스레드에서 처리
 */
VOID DebugLogWriteThreadRoutine(_In_ PVOID Context)
{
	UNREFERENCED_PARAMETER(Context);

	// 로그 파일 열기
	CreateFileObject(g_wszLogPath, FILE_APPEND_DATA, FILE_NON_DIRECTORY_FILE, &g_hDebugLogWrite);

	// 이벤트 오면 큐 비우고, 종료 신호면 탈출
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

/**
 * @details 드라이버 서비스 레지스트리의 ImagePath로 드라이버 폴더를 찾아
 *          "{드라이버 폴더}\log\{DBG_MODULE_NAME}.log" 경로를 정하고, 로그 큐와 로그 스레드를 시작합니다.
 * @param[in] DriverObject 드라이버 객체 (로그 스레드 생성용)
 * @param[in] RegistryPath 드라이버 서비스 레지스트리 경로 (DriverEntry 인자)
 * @return NTSTATUS 성공 시 STATUS_SUCCESS
 * @warning DriverEntry에서 가장 먼저 호출해야 합니다.
 * @see ReleaseDebugLog()
 * @author 이관호 (2026-10-17) 최초 작성
 * @author 이관호 (2026-11-08) 수정 - 로그 큐, 로그 스레드 시작 추가
 */
NTSTATUS DebugLogInit(_In_ PDRIVER_OBJECT DriverObject, _In_ PUNICODE_STRING RegistryPath)
{
	NTSTATUS                       status;
	SIZE_T                         nKeyValueInformationLen = 0;
	PKEY_VALUE_PARTIAL_INFORMATION KeyValueInformation = NULL;
	OBJECT_ATTRIBUTES              threadAttr;

	// 드라이버 경로(ImagePath) 조회
	status = QueryRegistryValue(RegistryPath, L"ImagePath", &KeyValueInformation);
	if (status == STATUS_SUCCESS && KeyValueInformation)
	{
		if ((KeyValueInformation->Type == REG_SZ || KeyValueInformation->Type == REG_EXPAND_SZ))
		{
			nKeyValueInformationLen = KeyValueInformation->DataLength + DOS_DEVICE_PREFIX_LENGTH;
			g_wszLogPath = (WCHAR*)ExAllocatePool2(POOL_FLAG_NON_PAGED, nKeyValueInformationLen, KSTL_TAG_DBG);
			if (g_wszLogPath != NULL)
			{
				// REG_SZ면 \??\ 접두어 추가
				if (KeyValueInformation->Type == REG_SZ)
				{
					RtlStringCbCopyW(g_wszLogPath, nKeyValueInformationLen, L"\\??\\");
				}

				RtlStringCbCatNW(g_wszLogPath, nKeyValueInformationLen,
					(PCWSTR)KeyValueInformation->Data, KeyValueInformation->DataLength);

				// 파일명 빼고 폴더 경로만 남김
				WCHAR* pLastSlash = wcsrchr(g_wszLogPath, L'\\');
				if (pLastSlash != NULL) *pLastSlash = L'\0';

				// log 폴더 생성
				RtlStringCbCatW(g_wszLogPath, nKeyValueInformationLen, L"\\log");
				status = CreateFileObject(g_wszLogPath, FILE_LIST_DIRECTORY, FILE_DIRECTORY_FILE);
				if (status == STATUS_SUCCESS)
				{
					// 로그 파일 경로 완성
					RtlStringCbCatW(g_wszLogPath, nKeyValueInformationLen, L"\\" DBG_MODULE_NAME L".log");

					// 로그 큐, 이벤트, 스레드 준비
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

/**
 * @details 로그 메시지를 만들어 로그 큐에 넣고 로그 스레드를 깨웁니다.
 *          실제 출력과 파일 저장은 로그 스레드가 합니다.
 * @param[in] level 로그 레벨
 * @param[in] fmt 포맷 문자열 (DBG_* 매크로로 호출)
 * @warning 큐에 넣지 못하면 PASSIVE_LEVEL일 때만 바로 출력하고, 그 외 IRQL에서는 버립니다.
 * @see DebugLogWriteThreadRoutine(), OutputLogEntry()
 * @author 이관호 (2026-10-17) 최초 작성
 * @author 이관호 (2026-11-08) 수정 - DebugLogWrite에서 이름 변경, 로그를 큐에 넣도록 변경
 * @author 이관호 (2026-11-21) 수정 - 출력도 로그 스레드로 넘김
 */
void ShowDebugLog(_In_ DBG_LEVEL level, _In_ const wchar_t* fmt, ...)
{
	NTSTATUS	status;
	LOG_ENTRY	Logentry = { level };
	BOOLEAN		bQueued = FALSE;
	SIZE_T		nArgsSize = wcslen(fmt) + 1024;
	va_list		args;

	KeQuerySystemTime(&Logentry.sysTime);

	// 메시지 포맷 (버퍼는 스레드가 출력 후 해제)
	Logentry.pwszFmt = (WCHAR*)ExAllocatePool2(POOL_FLAG_NON_PAGED, nArgsSize * sizeof(WCHAR), KSTL_TAG_DBG);
	if (Logentry.pwszFmt != NULL)
	{
		va_start(args, fmt);
		status = RtlStringCchVPrintfW(Logentry.pwszFmt, nArgsSize, fmt, args);
		va_end(args);

		if (status == STATUS_SUCCESS)
		{
			// 큐에 넣고 로그 스레드 깨우기
			if (g_bCanMakeLogFile && ExAcquireRundownProtection(&g_LogMutex))
			{
				if (KstlQueuePush(&g_LogQueue, &Logentry) == STATUS_SUCCESS)
				{
					KeSetEvent(&g_LogEvent, IO_NO_INCREMENT, FALSE);
					bQueued = TRUE;
				}
				ExReleaseRundownProtection(&g_LogMutex);
			}

			// 큐에 못 넣었으면: PASSIVE면 바로 출력, 아니면 버림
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

/**
 * @details "{exe 폴더}\log" 폴더를 만들고 로그 파일 경로를 정합니다.
 * @warning 실패하면 파일 기록 없이 OutputDebugString으로만 출력합니다.
 * @see ReleaseDebugLog()
 * @author 이관호 (2026-10-17) 최초 작성
 */
void DebugLogInit()
{
	if (!g_bInitialized)
	{
		// 로그 폴더 생성 후 파일 경로 설정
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


/**
 * @details 메시지를 UTF-8로 바꿔 로그 파일 끝에 기록합니다.
 * @param[in] wstrMsg 기록할 메시지
 * @warning DebugLogInit()이 성공하기 전에는 기록하지 않습니다.
 * @see ShowDebugLog()
 * @author 이관호 (2026-10-17) 최초 작성
 */
static void WriteToFile(_In_ const std::wstring& wstrMsg)
{
	if (g_bInitialized)
	{
		// UTF-8 변환 (길이에 NULL 포함)
		int nUtf8Len = WideCharToMultiByte(CP_UTF8, 0, wstrMsg.c_str(), -1, NULL, NULL, NULL, NULL);
		if (nUtf8Len > 0)
		{
			std::string strUtf8Buf(nUtf8Len, '\0');
			WideCharToMultiByte(CP_UTF8, 0, wstrMsg.c_str(), -1, strUtf8Buf.data(), nUtf8Len, NULL, NULL);

			// 이어쓰기 모드로 열기
			HANDLE hFile = CreateFileW(g_wstrLogPath.c_str(),
				FILE_APPEND_DATA,
				FILE_SHARE_READ | FILE_SHARE_WRITE,
				NULL,
				OPEN_ALWAYS,
				FILE_ATTRIBUTE_NORMAL,
				NULL);

			if (hFile != INVALID_HANDLE_VALUE)
			{
				// NULL 제외하고 기록 (여러 스레드 동시 기록 방지)
				DWORD dwWritten = 0;
				EnterCriticalSection(&g_csDebugWrite);
				WriteFile(hFile, strUtf8Buf.c_str(), static_cast<DWORD>(nUtf8Len - 1), &dwWritten, NULL);
				LeaveCriticalSection(&g_csDebugWrite);

				CloseHandle(hFile);
			}
		}
	}
}


/**
 * @details 로그 메시지를 "[레벨][모듈][시간] 메시지" 형식으로 만들어 OutputDebugString으로 출력하고,
 *          ERROR 레벨은 파일에도 기록합니다.
 * @param[in] level 로그 레벨
 * @param[in] pwszFmt 포맷 문자열 (DBG_* 매크로로 호출)
 * @warning 메시지가 3071자를 넘으면 잘립니다.
 * @see WriteToFile()
 * @author 이관호 (2026-10-17) 최초 작성
 */
void ShowDebugLog(_In_ DBG_LEVEL level, _In_ const wchar_t* pwszFmt, ...)
{
	wchar_t wszMsgBuf[1024 * 3] = { 0 };

	// 메시지 포맷 (넘치면 잘림)
	va_list args;
	va_start(args, pwszFmt);
	_vsnwprintf_s(wszMsgBuf, _countof(wszMsgBuf), _TRUNCATE, pwszFmt, args);
	va_end(args);

	// 형식: [레벨][모듈][시간] 메시지
	std::wstring wstrTime = CUserUtil::GetLocalTimeStr();
	std::wstring wstrFullMsg(
		L"[" + std::wstring(GetLevelStr(level)) +
		L"][" + DBG_MODULE_NAME +
		L"][" + wstrTime +
		L"] " + wszMsgBuf + L"\n");

	OutputDebugStringW(wstrFullMsg.c_str());

	// ERROR만 파일에 기록
	if (level == DBG_LEVEL::DBG_LEVEL_ERROR)
	{
		WriteToFile(wstrFullMsg);
	}
}

#endif
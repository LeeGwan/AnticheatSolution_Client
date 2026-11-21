#pragma once

typedef enum _AC_EVENT_TYPE
{
	AC_EVT_NONE = 0,
	AC_EVT_HANDLE,
	AC_EVT_THREAD,
	AC_EVT_IMAGE,
	AC_EVT_PROCESS,
	AC_EVT_REGISTRY,
	AC_EVT_NET,
	AC_EVT_FILE,
	AC_EVT_PNP,
	AC_EVT_EPT,
	AC_EVT_MAX
}AC_EVENT_TYPE;

typedef struct _AC_EVENT
{
	UINT16	Type;		// AC_EVENT_TYPE -> decides what Data points to
	UINT32	DataSize;	// size of *Data
	PVOID	Event;		// AC_EVENT_HANDLE*, AC_EVENT_PROCESS*, ...
}AC_EVENT, *PAC_EVENT;

typedef struct _AC_EVENT_NET
{
	UINT64  Pid;
	UINT8	Protocol;

	UINT32	LocalIp;
	UINT16	LocalPort;

	UINT32	RemoteIp;
	UINT16	RemotePort;

	UNICODE_STRING	ProcessPath;		// Path\0
}AC_EVENT_NET, *PAC_EVENT_NET;

typedef struct _AC_EVENT_PROCESS
{
	BOOLEAN bIsCreate;
	HANDLE	hProcessId;
	HANDLE  hParentProcessId;

	CLIENT_ID CreatingThreadId;
	LARGE_INTEGER CreateTimeUTC;

	UNICODE_STRING	ProcessPath;
	UNICODE_STRING CommandLine;
}AC_EVENT_PROCESS, *PAC_EVENT_PROCESS;

AC_EVENT* AcAllocEvent(AC_EVENT_TYPE Type);
BOOLEAN DeepCopyUnicodeString(_Inout_ PUNICODE_STRING Dest, _In_opt_ PCUNICODE_STRING Source);
VOID FreeUnicodeString(_Inout_ PWCH pwszBuffer);
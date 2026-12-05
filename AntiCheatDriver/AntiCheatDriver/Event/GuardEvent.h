#pragma once

/**
 * @details 드라이버 이벤트 종류입니다.
 * @warning 새 타입을 추가하면 GuardEvent.c의 g_EventDataSize에도 크기를 등록해야 합니다.
 * @author 이관호 (2026-10-17) 최초 작성
 */
typedef enum _AC_EVENT_TYPE
{
	AC_EVT_NONE = 0,	///< 없음
	AC_EVT_HANDLE,		///< 핸들
	AC_EVT_THREAD,		///< 스레드
	AC_EVT_IMAGE,		///< 이미지 로드
	AC_EVT_PROCESS,		///< 프로세스 생성/종료 (AC_EVENT_PROCESS)
	AC_EVT_REGISTRY,	///< 레지스트리
	AC_EVT_NET,			///< 네트워크 연결 (AC_EVENT_NET)
	AC_EVT_FILE,		///< 파일
	AC_EVT_PNP,			///< PNP
	AC_EVT_EPT,			///< EPT
	AC_EVT_MAX			///< 타입 개수 (항상 마지막)
}AC_EVENT_TYPE;

/**
 * @details 디스패처로 보내는 이벤트입니다.
 * @see AcAllocEvent(), SendEventToDispatcher()
 * @author 이관호 (2026-10-17) 최초 작성
 */
typedef struct _AC_EVENT
{
	UINT16	Type;		///< 이벤트 종류 (AC_EVENT_TYPE)
	UINT32	DataSize;	///< Event 데이터 크기
	PVOID	Event;		///< 이벤트 데이터 (AC_EVENT_NET*, AC_EVENT_PROCESS*)
}AC_EVENT, *PAC_EVENT;

/**
 * @details 네트워크 연결 이벤트 데이터입니다 (AC_EVT_NET).
 * @see FwpsCalloutClassifyFn3(), NetEvent()
 * @author 이관호 (2026-10-17) 최초 작성
 */
typedef struct _AC_EVENT_NET
{
	UINT64  Pid;					///< 프로세스 ID
	UINT8	Protocol;				///< 프로토콜 번호

	UINT32	LocalIp;				///< 로컬 IP
	UINT16	LocalPort;				///< 로컬 포트

	UINT32	RemoteIp;				///< 원격 IP
	UINT16	RemotePort;				///< 원격 포트

	UNICODE_STRING	ProcessPath;	///< 프로세스 경로
}AC_EVENT_NET, *PAC_EVENT_NET;

/**
 * @details 프로세스 생성/종료 이벤트 데이터입니다 (AC_EVT_PROCESS).
 * @see CreateProcessNotifyRoutineEx(), ProcessEvent()
 * @author 이관호 (2026-10-17) 최초 작성
 */
typedef struct _AC_EVENT_PROCESS
{
	BOOLEAN bIsCreate;				///< 생성이면 TRUE, 종료면 FALSE
	HANDLE	hProcessId;				///< 프로세스 ID
	HANDLE  hParentProcessId;		///< 부모 프로세스 ID

	CLIENT_ID CreatingThreadId;		///< 생성한 PID, TID
	LARGE_INTEGER CreateTimeUTC;	///< 프로세스 생성 시간 (UTC)

	UNICODE_STRING	ProcessPath;	///< 프로세스 경로
	UNICODE_STRING CommandLine;		///< 명령줄 (생성 시에만)
}AC_EVENT_PROCESS, *PAC_EVENT_PROCESS;

// 이벤트 할당
AC_EVENT* AcAllocEvent(AC_EVENT_TYPE Type);
// UNICODE_STRING 깊은 복사
BOOLEAN DeepCopyUnicodeString(_Out_ PUNICODE_STRING Dest, _In_opt_ PCUNICODE_STRING Source);
// 문자열 버퍼 해제
VOID FreeUnicodeString(_In_ PWCH pwszBuffer);
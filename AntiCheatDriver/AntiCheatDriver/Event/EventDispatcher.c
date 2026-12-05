#include <ntifs.h>
#include <ntstrsafe.h>
#include "kstl_common.h"
#include "kstl_queue.h"
#include "EventDispatcher.h"
#include "../../common/DebugLog.h"

static HANDLE				g_hEventDispatcherThread	= NULL;		// 디스패처 스레드 핸들
static KSTL_QUEUE			g_EventDispatcherQueue;					// 이벤트 큐 (PAC_EVENT)
static KEVENT				g_EventDispatcherEvent;					// 디스패처 스레드 깨우는 이벤트
static EX_RUNDOWN_REF		g_EventDispatcherMutex;					// 종료 시 진행 중인 Push 대기용
static volatile LONG		g_bEventDispatcherStop		= FALSE;	// 디스패처 스레드 종료 신호

#define MAX_IPV4_ADDRESS_LENGTH 16	// "255.255.255.255" + NULL

/**
 * @details 네트워크 이벤트를 로그로 출력하고 이벤트 데이터를 해제합니다.
 * @param[in] pac_event 처리할 이벤트 (AC_EVT_NET)
 * @return NTSTATUS IP 문자열 변환 결과
 * @see DispatchEvent()
 * @author 이관호 (2026-11-21) 최초 작성
 */
static NTSTATUS NetEvent(_In_ PAC_EVENT pac_event)
{
	NTSTATUS status;
	PAC_EVENT_NET pac_event_net = (PAC_EVENT_NET)pac_event->Event;

	DBG_DEBUG("%s, Type(%d) DataSize(%d) PID(%llx) Protocol(%d)", __FUNCTIONW__, pac_event->Type, pac_event->DataSize, pac_event_net->Pid);
	if (pac_event_net->ProcessPath.Buffer != 0)
	{
		DBG_DEBUG("%s, wszProcessPath(%s)", __FUNCTIONW__, pac_event_net->ProcessPath.Buffer);
	}

	WCHAR LOCALIP[MAX_IPV4_ADDRESS_LENGTH] = { 0, };
	WCHAR RemoteIP[MAX_IPV4_ADDRESS_LENGTH] = { 0, };

	status = RtlStringCchPrintfExW(
		LOCALIP,
		MAX_IPV4_ADDRESS_LENGTH,
		NULL,
		NULL,
		0,
		L"%u.%u.%u.%u",
		(pac_event_net->LocalIp >> 24) & 0xFF,
		(pac_event_net->LocalIp >> 16) & 0xFF,
		(pac_event_net->LocalIp >> 8) & 0xFF,
		pac_event_net->LocalIp & 0xFF
	);
	status = RtlStringCchPrintfExW(
		RemoteIP,
		MAX_IPV4_ADDRESS_LENGTH,
		NULL,
		NULL,
		0,
		L"%u.%u.%u.%u",
		(pac_event_net->RemoteIp >> 24) & 0xFF,
		(pac_event_net->RemoteIp >> 16) & 0xFF,
		(pac_event_net->RemoteIp >> 8) & 0xFF,
		pac_event_net->RemoteIp & 0xFF
	);
	DBG_DEBUG("%s, LocalIP(%s) localPort(%d)", __FUNCTIONW__, LOCALIP, pac_event_net->LocalPort);
	DBG_DEBUG("%s, RemoteIP(%s) RemotePort(%d)", __FUNCTIONW__, RemoteIP, pac_event_net->RemotePort);

	if (pac_event_net->ProcessPath.Buffer != 0) FreeUnicodeString(pac_event_net->ProcessPath.Buffer);

	ExFreePoolWithTag(pac_event_net, KSTL_TAG_EVENT);

	return status;
}
/**
 * @details 프로세스 이벤트를 로그로 출력하고 이벤트 데이터를 해제합니다.
 * @param[in] pac_event 처리할 이벤트 (AC_EVT_PROCESS)
 * @return NTSTATUS 항상 STATUS_SUCCESS
 * @see DispatchEvent()
 * @author 이관호 (2026-11-21) 최초 작성
 */
static NTSTATUS ProcessEvent(_In_ PAC_EVENT pac_event)
{
	NTSTATUS status = STATUS_SUCCESS;
	PAC_EVENT_PROCESS pac_event_pro = (PAC_EVENT_PROCESS)pac_event->Event;

	DBG_DEBUG("%s, Type(%d) DataSize(%d) bIsCreate(%d)", __FUNCTIONW__, pac_event->Type, pac_event->DataSize, pac_event_pro->bIsCreate);
	DBG_DEBUG("%s, PID(%p) ParentPID(%p)", __FUNCTIONW__, pac_event_pro->hProcessId, pac_event_pro->hParentProcessId);
	DBG_DEBUG("%s, CreatingThread PID(%p) TID(%p)", __FUNCTIONW__, pac_event_pro->CreatingThreadId.UniqueProcess, pac_event_pro->CreatingThreadId.UniqueThread);
	DBG_DEBUG("%s, CreateTimeUTC(0x%llx)", __FUNCTIONW__, pac_event_pro->CreateTimeUTC.QuadPart);

	if (pac_event_pro->ProcessPath.Buffer != 0)
	{
		DBG_DEBUG("%s, ProcessPath(%s)", __FUNCTIONW__, pac_event_pro->ProcessPath.Buffer);
		FreeUnicodeString(pac_event_pro->ProcessPath.Buffer);
	}
	if (pac_event_pro->CommandLine.Buffer != 0)
	{
		DBG_DEBUG("%s, CommandLine(%s)", __FUNCTIONW__, pac_event_pro->CommandLine.Buffer);
		FreeUnicodeString(pac_event_pro->CommandLine.Buffer);
	}

	ExFreePoolWithTag(pac_event_pro, KSTL_TAG_EVENT);
	return status;
}
/**
 * @details 이벤트 타입에 맞는 처리 함수를 호출합니다.
 * @param[in] pac_event 처리할 이벤트
 * @return NTSTATUS 처리 함수 결과
 * @warning 이벤트 데이터(Event)는 처리 함수에서 해제하고, pac_event는 호출자가 해제합니다.
 * @see EventDispatcherThread()
 * @author 이관호 (2026-11-21) 최초 작성
 */
NTSTATUS DispatchEvent(_In_ PAC_EVENT pac_event)
{
	NTSTATUS status = STATUS_SUCCESS;
	if (pac_event->Event != 0)
	{
		switch (pac_event->Type)
		{
		case AC_EVT_PROCESS:
		{
			status = ProcessEvent(pac_event);
			break;
		}
		case AC_EVT_NET:
		{
			status = NetEvent(pac_event);
			break;
		}
		default:
			break;
		}
	}
	else
	{
		DBG_ERROR("%s, Event data is NULL Type(%d)", __FUNCTIONW__, pac_event->Type);
	}
	return status;
}
/**
 * @details 이벤트 처리 스레드입니다. 이벤트가 오면 큐를 비우며 처리하고, 종료 신호를 받으면 끝냅니다.
 * @param[in] Context 사용 안 함
 * @see SendEventToDispatcher(), DispatchEvent()
 * @author 이관호 (2026-11-21) 최초 작성
 */
// 테스트 코드
static VOID EventDispatcherThread(_In_ PVOID Context)
{
	UNREFERENCED_PARAMETER(Context);
	PAC_EVENT pac_event;

	// 이벤트 대기 후 큐 처리, 종료 신호면 탈출
	for (;;)
	{
		KeWaitForSingleObject(&g_EventDispatcherEvent, Executive, KernelMode, FALSE, NULL);
		while (KstlQueuePop(&g_EventDispatcherQueue, &pac_event))
		{
			if (pac_event != 0)
			{
				DispatchEvent(pac_event);

				if(pac_event) ExFreePoolWithTag(pac_event, KSTL_TAG_EVENT);
			}
		}
		if (InterlockedCompareExchange(&g_bEventDispatcherStop, 0, 0))
			break;
	}

	DBG_DEBUG("%s, Thread Finished", __FUNCTIONW__);
	return;
}

/**
 * @details 이벤트 큐와 이벤트 처리 스레드를 준비합니다.
 * @param[in] DriverObject 드라이버 객체 (스레드 생성용)
 * @return NTSTATUS 성공 시 STATUS_SUCCESS
 * @see ReleaseEventDispatcher()
 * @author 이관호 (2026-11-21) 최초 작성
 */
NTSTATUS EventDispatcherInit(_In_ PDRIVER_OBJECT DriverObject)
{
	NTSTATUS status = STATUS_SUCCESS;
	OBJECT_ATTRIBUTES EventDispatcherAttr;

	// 큐 원소는 PAC_EVENT 포인터
	status = KstlQueueInit(&g_EventDispatcherQueue, sizeof(PVOID));
	if (status == STATUS_SUCCESS)
	{
		KeInitializeEvent(&g_EventDispatcherEvent, SynchronizationEvent, FALSE);
		ExInitializeRundownProtection(&g_EventDispatcherMutex);
		g_bEventDispatcherStop = FALSE;

		InitializeObjectAttributes(&EventDispatcherAttr, NULL, OBJ_KERNEL_HANDLE, NULL, NULL);
		status = IoCreateSystemThread(DriverObject, &g_hEventDispatcherThread, THREAD_ALL_ACCESS,
			&EventDispatcherAttr, NULL, NULL, EventDispatcherThread, NULL);
	}

	return status;
}

/**
 * @details 진행 중인 Push가 끝나길 기다린 뒤 스레드를 종료하고 큐를 해제합니다.
 * @return NTSTATUS 스레드 종료 대기 결과
 * @see EventDispatcherInit()
 * @author 이관호 (2026-11-21) 최초 작성
 */
NTSTATUS ReleaseEventDispatcher(_In_ VOID)
{
	NTSTATUS status;
	// 진행 중인 Push 완료 대기
	ExWaitForRundownProtectionRelease(&g_EventDispatcherMutex);

	// 스레드에 종료 신호
	InterlockedExchange(&g_bEventDispatcherStop, TRUE);
	KeSetEvent(&g_EventDispatcherEvent, IO_NO_INCREMENT, FALSE);

	// 남은 이벤트 처리 + 스레드 종료까지 대기
	status = ZwWaitForSingleObject(g_hEventDispatcherThread, FALSE, NULL);
	DBG_DEBUG("%s, ZwWaitForSingleObject status(0x%08X)", __FUNCTIONW__, status);

	ZwClose(g_hEventDispatcherThread);
	g_hEventDispatcherThread = NULL;

	KstlQueueUninit(&g_EventDispatcherQueue);
	
	return status;
}
/**
 * @details 이벤트를 큐에 넣고 이벤트 처리 스레드를 깨웁니다.
 * @param[in] pac_event 보낼 이벤트 (처리 후 디스패처 스레드가 해제)
 * @see EventDispatcherThread()
 * @author 이관호 (2026-11-21) 최초 작성
 */
VOID SendEventToDispatcher(_In_ PAC_EVENT pac_event)
{
	ExAcquireRundownProtection(&g_EventDispatcherMutex);

	if (KstlQueuePush(&g_EventDispatcherQueue, &pac_event) == STATUS_SUCCESS)
	{
		KeSetEvent(&g_EventDispatcherEvent, IO_NO_INCREMENT, FALSE);
	}

	ExReleaseRundownProtection(&g_EventDispatcherMutex);
}
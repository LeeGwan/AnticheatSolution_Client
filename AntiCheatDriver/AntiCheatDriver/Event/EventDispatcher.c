#include <ntifs.h>
#include <ntstrsafe.h>
#include "kstl_common.h"
#include "kstl_queue.h"
#include "EventDispatcher.h"
#include "../../common/DebugLog.h"

static HANDLE g_hEventDispatcherThread = NULL;
static KSTL_QUEUE g_EventDispatcherQueue;
static KEVENT g_EventDispatcherEvent;
static EX_RUNDOWN_REF	g_EventDispatcherMutex;
static volatile LONG	g_bEventDispatcherStop = FALSE;

#define MAX_IPV4_ADDRESS_LENGTH 16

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
// Test Code
static VOID EventDispatcherThread(_In_ PVOID Context)
{
	UNREFERENCED_PARAMETER(Context);
	PAC_EVENT pac_event;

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

NTSTATUS EventDispatcherInit(_In_ PDRIVER_OBJECT DriverObject)
{
	NTSTATUS status = STATUS_SUCCESS;
	OBJECT_ATTRIBUTES EventDispatcherAttr;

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

NTSTATUS ReleaseEventDispatcher(_In_ VOID)
{
	NTSTATUS status;
	// 진행 중인 Push 완료 대기
	ExWaitForRundownProtectionRelease(&g_EventDispatcherMutex);

	InterlockedExchange(&g_bEventDispatcherStop, TRUE);
	KeSetEvent(&g_EventDispatcherEvent, IO_NO_INCREMENT, FALSE);

	// 남은 로그 기록 + 파일 닫기까지 대기
	status = ZwWaitForSingleObject(g_hEventDispatcherThread, FALSE, NULL);
	DBG_DEBUG("%s, ZwWaitForSingleObject status(0x%08X)", __FUNCTIONW__, status);

	ZwClose(g_hEventDispatcherThread);
	g_hEventDispatcherThread = NULL;

	KstlQueueUninit(&g_EventDispatcherQueue);
	
	return status;
}
VOID SendEventToDispatcher(_In_ PAC_EVENT pac_event)
{
	ExAcquireRundownProtection(&g_EventDispatcherMutex);

	if (KstlQueuePush(&g_EventDispatcherQueue, &pac_event) == STATUS_SUCCESS)
	{
		KeSetEvent(&g_EventDispatcherEvent, IO_NO_INCREMENT, FALSE);
	}

	ExReleaseRundownProtection(&g_EventDispatcherMutex);
}
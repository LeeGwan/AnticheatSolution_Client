#include "pch.h"

#include "Event/GuardEvent.h"
#include "kstl_common.h"
#include "EventDispatcher.h"

static BOOLEAN g_bProcessExRegistered = FALSE;	// 프로세스 콜백 등록 여부

static VOID CreateProcessNotifyRoutineEx(_Inout_ PEPROCESS Process, _In_ HANDLE ProcessId, _Inout_opt_ PPS_CREATE_NOTIFY_INFO CreateInfo)
{
	PAC_EVENT_PROCESS pac_event_process = (PAC_EVENT_PROCESS)ExAllocatePool2(POOL_FLAG_NON_PAGED, sizeof(AC_EVENT_PROCESS), KSTL_TAG_EVENT);
	if (pac_event_process != 0)
	{
		pac_event_process->hProcessId = ProcessId;
		pac_event_process->CreateTimeUTC.QuadPart = PsGetProcessCreateTimeQuadPart(Process);
		if (CreateInfo != NULL)
		{
			// 프로세스 생성
			pac_event_process->bIsCreate = TRUE;
			pac_event_process->hParentProcessId = CreateInfo->ParentProcessId;

			pac_event_process->CreatingThreadId.UniqueProcess = CreateInfo->CreatingThreadId.UniqueProcess;
			pac_event_process->CreatingThreadId.UniqueThread = CreateInfo->CreatingThreadId.UniqueThread;

			DeepCopyUnicodeString(&pac_event_process->ProcessPath, CreateInfo->ImageFileName);
			DeepCopyUnicodeString(&pac_event_process->CommandLine, CreateInfo->CommandLine);
		}
		else
		{
			// 프로세스 종료
			PUNICODE_STRING processImageName = NULL;
			pac_event_process->bIsCreate = FALSE;
			NTSTATUS status = SeLocateProcessImageName(Process, &processImageName);
			if (status == STATUS_SUCCESS && processImageName != NULL)
			{
				DeepCopyUnicodeString(&pac_event_process->ProcessPath, processImageName);
				ExFreePool(processImageName);
			}
			else
			{
				DBG_ERROR("%s, SeLocateProcessImageName Failed(0x%08X)", __FUNCTIONW__, status);
			}
		}

		// 해당 콜백 정보 이벤트 스레드에게 전달
		PAC_EVENT pac_event = AcAllocEvent(AC_EVT_PROCESS);
		if (pac_event)
		{
			pac_event->Event = pac_event_process;
			SendEventToDispatcher(pac_event);
		}
		else
		{
			DBG_ERROR("%s, AcAllocEvent Failed pac_event_process", __FUNCTIONW__);
			if (pac_event_process->ProcessPath.Buffer != 0)
			{
				FreeUnicodeString(pac_event_process->ProcessPath.Buffer);
			}
			if (pac_event_process->CommandLine.Buffer != 0)
			{
				FreeUnicodeString(pac_event_process->CommandLine.Buffer);
			}
			ExFreePoolWithTag(pac_event_process, KSTL_TAG_EVENT);
		}
	}
	else
	{
		DBG_ERROR("%s, ExAllocatePool2 Failed pac_event_process", __FUNCTIONW__);
	}
}

/**
 * @details PsSetCreateProcessNotifyRoutineEx로 프로세스 생성/종료 콜백을 등록합니다.
 * @return NTSTATUS 성공 시 STATUS_SUCCESS
 * @warning /INTEGRITYCHECK 옵션 없으면 실패
 * @see GuardProcessUninit()
 * @author 이관호 (2026-10-17) 최초 작성
 */
NTSTATUS GuardProcessInit(VOID)
{
	NTSTATUS status = g_fpPsSetCreateProcessNotifyRoutineEx(CreateProcessNotifyRoutineEx, FALSE);
	if (status == STATUS_SUCCESS)
	{
		g_bProcessExRegistered = TRUE;
	}
	else
	{
		DBG_ERROR("%s, PsSetCreateProcessNotifyRoutineEx Failed(0x%08X)", __FUNCTIONW__, status);
	}

	return status;
}
/**
 * @details 프로세스 생성/종료 콜백을 해제합니다.
 * @see GuardProcessInit()
 * @author 이관호 (2026-10-17) 최초 작성
 */
VOID GuardProcessUninit(VOID)
{
	if (g_bProcessExRegistered)
	{
		NTSTATUS status = g_fpPsSetCreateProcessNotifyRoutineEx(CreateProcessNotifyRoutineEx, TRUE);
		if (status == STATUS_SUCCESS)
		{
			g_bProcessExRegistered = FALSE;
		}
		else
		{
			DBG_ERROR("%s, PsSetCreateProcessNotifyRoutineEx Failed(0x%08X)", __FUNCTIONW__, status);
		}
	}
}


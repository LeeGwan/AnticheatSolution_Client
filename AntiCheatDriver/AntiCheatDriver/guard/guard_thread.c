#include "pch.h"


static BOOLEAN g_bThreadRegistered = FALSE;	// 스레드 콜백 등록 여부

static VOID ThreadNotifyRoutine(_In_ HANDLE TargetPid, _In_ HANDLE Tid, _In_ BOOLEAN Create)
{
	// TMP CODE
	UNREFERENCED_PARAMETER(TargetPid);
	UNREFERENCED_PARAMETER(Tid);
	UNREFERENCED_PARAMETER(Create);
}

/**
 * @details PsSetCreateThreadNotifyRoutine으로 스레드 생성/종료 콜백을 등록합니다.
 * @return NTSTATUS 성공 시 STATUS_SUCCESS
 * @see GuardThreadUninit()
 * @author 이관호 (2026-10-17) 최초 작성
 */
NTSTATUS GuardThreadInit(VOID)
{
	NTSTATUS status = g_fpPsSetCreateThreadNotifyRoutine(ThreadNotifyRoutine);
	if (status == STATUS_SUCCESS)
	{
		g_bThreadRegistered = TRUE;
	}
	else
	{
		DBG_ERROR("%s, PsSetCreateThreadNotifyRoutine Failed(0x%08X)", __FUNCTIONW__, status);
	}

	return status;
}
/**
 * @details 스레드 생성/종료 콜백을 해제합니다.
 * @see GuardThreadInit()
 * @author 이관호 (2026-10-17) 최초 작성
 */
VOID GuardThreadUninit(VOID)
{
	if (g_bThreadRegistered)
	{
		NTSTATUS status = g_fpPsRemoveCreateThreadNotifyRoutine(ThreadNotifyRoutine);
		if (status == STATUS_SUCCESS)
		{
			g_bThreadRegistered = FALSE;
		}
		else
		{
			DBG_ERROR("%s, PsRemoveCreateThreadNotifyRoutine Failed(0x%08X)", __FUNCTIONW__, status);
		}
	}
}


#include "pch.h"


static BOOLEAN g_bThreadRegistered = FALSE;

static VOID ThreadNotifyRoutine(_In_ HANDLE TargetPid, _In_ HANDLE Tid, _In_ BOOLEAN Create);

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

static VOID ThreadNotifyRoutine(_In_ HANDLE TargetPid, _In_ HANDLE Tid, _In_ BOOLEAN Create)
{
	// TMP CODE
	UNREFERENCED_PARAMETER(TargetPid);
	UNREFERENCED_PARAMETER(Tid);
	UNREFERENCED_PARAMETER(Create);
}

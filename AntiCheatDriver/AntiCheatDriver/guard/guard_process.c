#include "pch.h"

static BOOLEAN g_bProcessExRegistered = FALSE;

static VOID CreateProcessNotifyRoutineEx(_Inout_ PEPROCESS Process, _In_ HANDLE ProcessId, _Inout_opt_ PPS_CREATE_NOTIFY_INFO CreateInfo);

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
VOID GuardProcessUninit(VOID)
{
	if (g_bProcessExRegistered)
	{
		NTSTATUS status = g_fpPsSetCreateProcessNotifyRoutineEx(CreateProcessNotifyRoutineEx, TRUE);
		if (status != STATUS_SUCCESS)
		{
			DBG_ERROR("%s, PsSetCreateProcessNotifyRoutineEx Failed(0x%08X)", __FUNCTIONW__, status);
		}
		else
		{
			g_bProcessExRegistered = FALSE;
		}
	}
}

static VOID CreateProcessNotifyRoutineEx(_Inout_ PEPROCESS Process, _In_ HANDLE ProcessId, _Inout_opt_ PPS_CREATE_NOTIFY_INFO CreateInfo)
{
	// TMP CODE
	UNREFERENCED_PARAMETER(Process);
	UNREFERENCED_PARAMETER(ProcessId);
	UNREFERENCED_PARAMETER(CreateInfo);
}

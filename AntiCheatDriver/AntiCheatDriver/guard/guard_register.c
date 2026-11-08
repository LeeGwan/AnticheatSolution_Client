#include "pch.h"

static BOOLEAN g_bRegistryCallbackRegistered = FALSE;
static LARGE_INTEGER g_RegistryCookie = { 0 };

static NTSTATUS RegistryCallback(_In_ PVOID CallbackContext, _In_opt_ PVOID Argument1, _In_opt_ PVOID Argument2);

NTSTATUS GuardRegisterInit(_In_ PDRIVER_OBJECT DriverObject)
{
	NTSTATUS status;
	UNICODE_STRING altitude;

	g_fpRtlInitUnicodeString(&altitude, L"321234");

	status = g_fpCmRegisterCallbackEx(RegistryCallback, &altitude, DriverObject, NULL, &g_RegistryCookie, NULL);
	if (status == STATUS_SUCCESS)
	{
		g_bRegistryCallbackRegistered = TRUE;
	}
	else
	{
		DBG_ERROR("%s, CmRegisterCallbackEx Failed(0x%08X)", __FUNCTIONW__, status);
	}
	return status;
}

VOID GuardRegisterUninit(VOID)
{
	if (g_bRegistryCallbackRegistered)
	{
		NTSTATUS status = g_fpCmUnRegisterCallback(g_RegistryCookie);
		if (status == STATUS_SUCCESS)
		{
			DBG_ERROR("%s, CmUnRegisterCallback Failed(0x%08X)", __FUNCTIONW__, status);
		}
		else
		{
			g_bRegistryCallbackRegistered = FALSE;
		}
	}
}

static NTSTATUS RegistryCallback(_In_ PVOID CallbackContext, _In_opt_ PVOID Argument1, _In_opt_ PVOID Argument2)
{
	UNREFERENCED_PARAMETER(CallbackContext);
	UNREFERENCED_PARAMETER(Argument1);
	UNREFERENCED_PARAMETER(Argument2);

	return STATUS_SUCCESS;
}

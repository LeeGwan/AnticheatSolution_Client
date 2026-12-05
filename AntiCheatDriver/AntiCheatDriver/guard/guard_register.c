#include "pch.h"

static BOOLEAN g_bRegistryCallbackRegistered = FALSE;	// 레지스트리 콜백 등록 여부
static LARGE_INTEGER g_RegistryCookie = { 0 };			// 콜백 해제용 쿠키

static NTSTATUS RegistryCallback(_In_ PVOID CallbackContext, _In_opt_ PVOID Argument1, _In_opt_ PVOID Argument2)
{
	UNREFERENCED_PARAMETER(CallbackContext);
	UNREFERENCED_PARAMETER(Argument1);
	UNREFERENCED_PARAMETER(Argument2);

	return STATUS_SUCCESS;
}

/**
 * @details CmRegisterCallbackEx로 레지스트리 콜백을 등록합니다 (Altitude 321234).
 * @param[in] DriverObject 드라이버 객체
 * @return NTSTATUS 성공 시 STATUS_SUCCESS
 * @warning 아직 사용 안 함
 * @see GuardRegisterUninit()
 * @author 이관호 (2026-10-17) 최초 작성
 */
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

/**
 * @details 레지스트리 콜백을 해제합니다.
 * @see GuardRegisterInit()
 * @author 이관호 (2026-10-17) 최초 작성
 */
VOID GuardRegisterUninit(VOID)
{
	if (g_bRegistryCallbackRegistered)
	{
		NTSTATUS status = g_fpCmUnRegisterCallback(g_RegistryCookie);
		if (status == STATUS_SUCCESS)
		{
			g_bRegistryCallbackRegistered = FALSE;
		}
		else
		{
			DBG_ERROR("%s, CmUnRegisterCallback Failed(0x%08X)", __FUNCTIONW__, status);
		}
	}
}


#include "pch.h"

static PVOID g_ObCallbackHandle = NULL;	// 핸들 콜백 등록 핸들 (해제용)

// 핸들 생성/복제 전 콜백
static OB_PREOP_CALLBACK_STATUS PobPreOperationCallback(_In_ PVOID RegistrationContext, _In_ POB_PRE_OPERATION_INFORMATION OperationInformation)
{
	UNREFERENCED_PARAMETER(RegistrationContext);

	PEPROCESS targetProcess = NULL;
	if (OperationInformation->ObjectType == *PsProcessType)
	{
		targetProcess = (PEPROCESS)OperationInformation->Object;
	}
	else if (OperationInformation->ObjectType == *PsThreadType)
	{
		targetProcess = g_fpPsGetThreadProcess((PETHREAD)OperationInformation->Object);
	}

	// 커널 핸들은 제외
	if (targetProcess && !OperationInformation->KernelHandle)
	{
		// TMP CODE
		//PEPROCESS currentProcess = g_fpPsGetCurrentProcess();

		//PUCHAR currentName = g_fpPsGetProcessImageFileName(currentProcess);
		//PUCHAR targetName = g_fpPsGetProcessImageFileName(targetProcess);

		/*DBG_DEBUG("PobPreOperationCallback, %hs(%llu) -> %hs(%llu)",
			currentName, (ULONG64)g_fpPsGetProcessId(currentProcess),
			targetName, (ULONG64)g_fpPsGetProcessId(targetProcess));*/
	}

	return OB_PREOP_SUCCESS;
}

static VOID PobPostOperationCallback(_In_ PVOID RegistrationContext, _In_ POB_POST_OPERATION_INFORMATION OperationInformation
)
{
	UNREFERENCED_PARAMETER(RegistrationContext);
	UNREFERENCED_PARAMETER(OperationInformation);
}

/**
 * @details ObRegisterCallbacks로 프로세스/스레드 핸들 생성·복제 콜백을 등록합니다.
 * @return NTSTATUS 성공 시 STATUS_SUCCESS
 * @warning Altitude 321234가 겹치면 321235로 한 번 더 시도합니다.
 * @see GuardHandleUninit()
 * @author 이관호 (2026-10-17) 최초 작성
 */
NTSTATUS GuardHandleInit(VOID)
{
	NTSTATUS status;
	OB_CALLBACK_REGISTRATION OB_CALLBACK_INFO;
	OB_OPERATION_REGISTRATION OB_OPERATION_INFO[2];

	RtlZeroMemory(&OB_CALLBACK_INFO, sizeof(OB_CALLBACK_INFO));
	RtlZeroMemory(OB_OPERATION_INFO, sizeof(OB_OPERATION_INFO));

	OB_OPERATION_INFO[0].ObjectType = PsProcessType;
	OB_OPERATION_INFO[0].Operations = OB_OPERATION_HANDLE_CREATE | OB_OPERATION_HANDLE_DUPLICATE;
	OB_OPERATION_INFO[0].PreOperation = PobPreOperationCallback;
	OB_OPERATION_INFO[0].PostOperation = PobPostOperationCallback;

	OB_OPERATION_INFO[1].ObjectType = PsThreadType;
	OB_OPERATION_INFO[1].Operations = OB_OPERATION_HANDLE_CREATE | OB_OPERATION_HANDLE_DUPLICATE;
	OB_OPERATION_INFO[1].PreOperation = PobPreOperationCallback;
	OB_OPERATION_INFO[1].PostOperation = PobPostOperationCallback;

	OB_CALLBACK_INFO.Version = OB_FLT_REGISTRATION_VERSION;
	OB_CALLBACK_INFO.OperationRegistrationCount = 2;
	g_fpRtlInitUnicodeString(&OB_CALLBACK_INFO.Altitude, L"321234");
	OB_CALLBACK_INFO.RegistrationContext = NULL;
	OB_CALLBACK_INFO.OperationRegistration = OB_OPERATION_INFO;

	status = g_fpObRegisterCallbacks(&OB_CALLBACK_INFO, &g_ObCallbackHandle);
	if (status == STATUS_FLT_INSTANCE_ALTITUDE_COLLISION)
	{
		// 중복 여부를 확인하고 이에 대한 방어 로직 수행 필요
		g_fpRtlInitUnicodeString(&OB_CALLBACK_INFO.Altitude, L"321235");
		status = g_fpObRegisterCallbacks(&OB_CALLBACK_INFO, &g_ObCallbackHandle);
	}
	if (status != STATUS_SUCCESS)
	{
		DBG_ERROR("%s, ObRegisterCallbacks Failed(0x%08X)", __FUNCTIONW__, status);
		g_ObCallbackHandle = NULL;
	}
	return status;
}

/**
 * @details 등록한 핸들 콜백을 해제합니다.
 * @see GuardHandleInit()
 * @author 이관호 (2026-10-17) 최초 작성
 */
VOID GuardHandleUninit(VOID)
{
	if (g_ObCallbackHandle)
	{
		g_fpObUnRegisterCallbacks(g_ObCallbackHandle);
		g_ObCallbackHandle = NULL;
		DBG_DEBUG("%s, Success", __FUNCTIONW__);
	}
}



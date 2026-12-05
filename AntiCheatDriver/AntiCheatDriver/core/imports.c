#include "pch.h"

// 커널 함수 포인터
// 추후 전체적으로 쓸 함수들 정리되면 나머지 함수들도 등록 예정
FP_IoCreateDevice						g_fpIoCreateDevice						= NULL;
FP_IoDeleteDevice						g_fpIoDeleteDevice						= NULL;
FP_IoCreateSymbolicLink					g_fpIoCreateSymbolicLink				= NULL;
FP_IoDeleteSymbolicLink					g_fpIoDeleteSymbolicLink				= NULL;
FP_PsGetVersion							g_fpPsGetVersion						= NULL;

FP_PsGetProcessImageFileName			g_fpPsGetProcessImageFileName			= NULL;
FP_PsGetThreadProcessId					g_fpPsGetThreadProcessId				= NULL;
FP_PsGetThreadProcess					g_fpPsGetThreadProcess					= NULL;
FP_PsGetProcessId						g_fpPsGetProcessId						= NULL;
FP_PsGetCurrentProcess					g_fpPsGetCurrentProcess					= NULL;
FP_ObRegisterCallbacks					g_fpObRegisterCallbacks					= NULL;
FP_ObUnRegisterCallbacks				g_fpObUnRegisterCallbacks				= NULL;
FP_PsSetLoadImageNotifyRoutine			g_fpPsSetLoadImageNotifyRoutine			= NULL;
FP_PsRemoveLoadImageNotifyRoutine		g_fpPsRemoveLoadImageNotifyRoutine		= NULL;
FP_PsSetCreateProcessNotifyRoutineEx	g_fpPsSetCreateProcessNotifyRoutineEx	= NULL;
FP_PsSetCreateThreadNotifyRoutine		g_fpPsSetCreateThreadNotifyRoutine		= NULL;
FP_PsRemoveCreateThreadNotifyRoutine	g_fpPsRemoveCreateThreadNotifyRoutine	= NULL;
FP_CmRegisterCallbackEx					g_fpCmRegisterCallbackEx				= NULL;
FP_CmUnRegisterCallback					g_fpCmUnRegisterCallback				= NULL;
FP_RtlInitUnicodeString					g_fpRtlInitUnicodeString				= NULL;

// 함수 이름, 저장할 포인터
typedef struct _IMPORTSETFUNC
{
	PCWSTR  FuncName;
	PVOID*  FuncAddr;
}IMPORTSETFUNC;


// 가져올 함수 목록 (함수 포인터 추가 시 여기도 등록)
static const IMPORTSETFUNC g_Imports[] =
{
	{ L"IoCreateDevice",                    (PVOID*)&g_fpIoCreateDevice                 },
	{ L"IoDeleteDevice",                    (PVOID*)&g_fpIoDeleteDevice                 },
	{ L"IoCreateSymbolicLink",              (PVOID*)&g_fpIoCreateSymbolicLink           },
	{ L"IoDeleteSymbolicLink",              (PVOID*)&g_fpIoDeleteSymbolicLink           },
	{ L"PsGetVersion",                      (PVOID*)&g_fpPsGetVersion                   },
	{ L"PsGetProcessImageFileName",         (PVOID*)&g_fpPsGetProcessImageFileName      },
	{ L"PsGetThreadProcessId",              (PVOID*)&g_fpPsGetThreadProcessId           },
	{ L"PsGetThreadProcess",                (PVOID*)&g_fpPsGetThreadProcess             },
	{ L"PsGetProcessId",                    (PVOID*)&g_fpPsGetProcessId                 },
	{ L"PsGetCurrentProcess",               (PVOID*)&g_fpPsGetCurrentProcess            },
	{ L"ObRegisterCallbacks",               (PVOID*)&g_fpObRegisterCallbacks            },
	{ L"ObUnRegisterCallbacks",             (PVOID*)&g_fpObUnRegisterCallbacks          },
	{ L"PsSetLoadImageNotifyRoutine",       (PVOID*)&g_fpPsSetLoadImageNotifyRoutine    },
	{ L"PsRemoveLoadImageNotifyRoutine",    (PVOID*)&g_fpPsRemoveLoadImageNotifyRoutine },
	{ L"PsSetCreateProcessNotifyRoutineEx", (PVOID*)&g_fpPsSetCreateProcessNotifyRoutineEx},
	{ L"PsSetCreateThreadNotifyRoutine",    (PVOID*)&g_fpPsSetCreateThreadNotifyRoutine },
	{ L"PsRemoveCreateThreadNotifyRoutine", (PVOID*)&g_fpPsRemoveCreateThreadNotifyRoutine},
	{ L"CmRegisterCallbackEx",              (PVOID*)&g_fpCmRegisterCallbackEx           },
	{ L"CmUnRegisterCallback",              (PVOID*)&g_fpCmUnRegisterCallback           },
	{ L"RtlInitUnicodeString",              (PVOID*)&g_fpRtlInitUnicodeString           },
};

/**
 * @details 커널 함수 주소를 가져와 함수 포인터에 넣습니다.
 * @return NTSTATUS 성공 시 STATUS_SUCCESS, 하나라도 못 찾으면 STATUS_PROCEDURE_NOT_FOUND
 * @author 이관호 (2026-10-17) 최초 작성
 */
NTSTATUS GetImportFunction(VOID)
{
	NTSTATUS status = STATUS_SUCCESS;
	UNICODE_STRING u;
	PVOID pAddr = NULL;

	for (ULONG i = 0; i < RTL_NUMBER_OF(g_Imports); ++i)
	{
		RtlInitUnicodeString(&u, g_Imports[i].FuncName);

		pAddr = MmGetSystemRoutineAddress(&u);
		if (pAddr)
		{
			*g_Imports[i].FuncAddr = pAddr;
		}
		else
		{
			DBG_ERROR("GetImportFunction, Get Failed(%s)", g_Imports[i].FuncName);
			status = STATUS_PROCEDURE_NOT_FOUND;
			break;
		}
	}
	return status;
}

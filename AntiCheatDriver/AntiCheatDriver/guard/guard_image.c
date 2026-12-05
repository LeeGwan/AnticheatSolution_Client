#include "pch.h"

static BOOLEAN g_bImageNotifyRegistered = FALSE;	// 이미지 콜백 등록 여부

/**
 * @details 이미지 서명 레벨 값을 로그용 문자열로 바꿉니다.
 * @param[in] level 서명 레벨 (SE_SIGNING_LEVEL_*)
 * @return const char* 레벨 이름, 모르는 값이면 "UNKNOWN"
 * @see LoadImageNotifyRoutine()
 * @author 이관호 (2026-10-17) 최초 작성
 */
static const char* SigLevelToStr(_In_ UCHAR level)
{
	const char* pszName = "UNKNOWN";

	switch (level)
	{
		case SE_SIGNING_LEVEL_UNCHECKED:       pszName = "UNCHECKED";       break;
		case SE_SIGNING_LEVEL_UNSIGNED:        pszName = "UNSIGNED";        break;
		case SE_SIGNING_LEVEL_ENTERPRISE:      pszName = "ENTERPRISE";      break;
		case SE_SIGNING_LEVEL_CUSTOM_1:        pszName = "CUSTOM_1";        break;
		case SE_SIGNING_LEVEL_AUTHENTICODE:    pszName = "AUTHENTICODE";    break;
		case SE_SIGNING_LEVEL_CUSTOM_2:        pszName = "CUSTOM_2";        break;
		case SE_SIGNING_LEVEL_STORE:           pszName = "STORE";           break;
		case SE_SIGNING_LEVEL_ANTIMALWARE:     pszName = "ANTIMALWARE";     break;
		case SE_SIGNING_LEVEL_MICROSOFT:       pszName = "MICROSOFT";       break;
		case SE_SIGNING_LEVEL_CUSTOM_4:        pszName = "CUSTOM_4";        break;
		case SE_SIGNING_LEVEL_CUSTOM_5:        pszName = "CUSTOM_5";        break;
		case SE_SIGNING_LEVEL_DYNAMIC_CODEGEN: pszName = "DYNAMIC_CODEGEN"; break;
		case SE_SIGNING_LEVEL_WINDOWS:         pszName = "WINDOWS";         break;
		case SE_SIGNING_LEVEL_CUSTOM_7:        pszName = "CUSTOM_7";        break;
		case SE_SIGNING_LEVEL_WINDOWS_TCB:     pszName = "WINDOWS_TCB";     break;
		case SE_SIGNING_LEVEL_CUSTOM_6:        pszName = "CUSTOM_6";        break;
		default:                               break;
	}
	return pszName;
}

/**
 * @details 이미지 서명 타입 값을 로그용 문자열로 바꿉니다.
 * @param[in] type 서명 타입 (SeImageSignature*)
 * @return const char* 타입 이름, 모르는 값이면 "Unknown"
 * @see LoadImageNotifyRoutine()
 * @author 이관호 (2026-10-17) 최초 작성
 */
static const char* SigTypeToStr(_In_ UCHAR type)
{
	const char* pszName = "Unknown";

	switch (type)
	{
		case SeImageSignatureNone:              pszName = "None";             break;
		case SeImageSignatureEmbedded:          pszName = "Embedded";         break;
		case SeImageSignatureCache:             pszName = "Cache";            break;
		case SeImageSignatureCatalogCached:     pszName = "CatalogCached";    break;
		case SeImageSignatureCatalogNotCached:  pszName = "CatalogNotCached"; break;
		case SeImageSignatureCatalogHint:       pszName = "CatalogHint";      break;
		case SeImageSignaturePackageCatalog:    pszName = "PackageCatalog";   break;
		case SeImageSignaturePplMitigated:      pszName = "PplMitigated";     break;
		default:                                break;
	}

	return pszName;
}

static VOID LoadImageNotifyRoutine(_In_opt_ PUNICODE_STRING FullImageName, _In_ HANDLE ProcessId, _In_ PIMAGE_INFO ImageInfo)
{
	UNREFERENCED_PARAMETER(FullImageName);
	UNREFERENCED_PARAMETER(ProcessId);
	UNREFERENCED_PARAMETER(ImageInfo);
	UCHAR uszSigLevel = (UCHAR)ImageInfo->ImageSignatureLevel;
	UCHAR uszSigType = (UCHAR)ImageInfo->ImageSignatureType;
	if (ImageInfo->SystemModeImage)
	{
		// 드라이버 감시
		// TMP CODE
		DBG_DEBUG("%s, Kernel %s Base(%p) Size(0x%llX) SigLevel(%u:%hs) SigType(%u:%hs)",
			__FUNCTIONW__,
			FullImageName->Buffer, ImageInfo->ImageBase, (ULONG64)ImageInfo->ImageSize,
			uszSigLevel, SigLevelToStr(uszSigLevel),
			uszSigType, SigTypeToStr(uszSigType));
	}
	else
	{
		// 유저 모드 감시
		// TMP CODE
		DBG_DEBUG("%s, User Pid(%Iu) %s Base(%p) Size(0x%llX) SigLevel(%u:%hs) SigType(%u:%hs)",
			__FUNCTIONW__,
			(ULONG_PTR)ProcessId,
			FullImageName->Buffer, ImageInfo->ImageBase, (ULONG64)ImageInfo->ImageSize,
			uszSigLevel, SigLevelToStr(uszSigLevel),
			uszSigType, SigTypeToStr(uszSigType));
	}
}

/**
 * @details PsSetLoadImageNotifyRoutine으로 이미지 로드 콜백을 등록합니다.
 * @return NTSTATUS 성공 시 STATUS_SUCCESS
 * @see GuardImageUninit()
 * @author 이관호 (2026-10-17) 최초 작성
 */
NTSTATUS GuardImageInit(VOID)
{
	NTSTATUS status = g_fpPsSetLoadImageNotifyRoutine(LoadImageNotifyRoutine);
	if (status == STATUS_SUCCESS)
	{
		g_bImageNotifyRegistered = TRUE;
	}
	else
	{
		DBG_ERROR("%s, PsSetLoadImageNotifyRoutine Failed(0x%08X)", __FUNCTIONW__, status);
	}
	return status;
}

/**
 * @details 이미지 로드 콜백을 해제합니다.
 * @see GuardImageInit()
 * @author 이관호 (2026-10-17) 최초 작성
 */
VOID GuardImageUninit(VOID)
{
	if (g_bImageNotifyRegistered)
	{
		NTSTATUS status = g_fpPsRemoveLoadImageNotifyRoutine(LoadImageNotifyRoutine);
		if (status == STATUS_SUCCESS)
		{
			g_bImageNotifyRegistered = FALSE;
		}
		else
		{
			DBG_ERROR("%s, PsRemoveLoadImageNotifyRoutine Failed(0x%08X)", __FUNCTIONW__, status);
		}
	}
}


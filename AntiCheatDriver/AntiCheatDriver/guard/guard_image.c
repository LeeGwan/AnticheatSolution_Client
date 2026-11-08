#include "pch.h"

static BOOLEAN g_bImageNotifyRegistered = FALSE;

static VOID LoadImageNotifyRoutine(_In_opt_ PUNICODE_STRING FullImageName, _In_ HANDLE ProcessId, _In_ PIMAGE_INFO ImageInfo);
static const char* SigLevelToStr(UCHAR level);
static const char* SigTypeToStr(UCHAR type);

static const char* SigLevelToStr(UCHAR level)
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

static const char* SigTypeToStr(UCHAR type)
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

VOID GuardImageUninit(VOID)
{
	if (g_bImageNotifyRegistered)
	{
		NTSTATUS status = g_fpPsRemoveLoadImageNotifyRoutine(LoadImageNotifyRoutine);
		if (status != STATUS_SUCCESS)
		{
			DBG_ERROR("%s, PsRemoveLoadImageNotifyRoutine Failed(0x%08X)", __FUNCTIONW__, status);
		}
		else
		{
			g_bImageNotifyRegistered = FALSE;
		}
	}
}

static VOID LoadImageNotifyRoutine(_In_opt_ PUNICODE_STRING FullImageName, _In_ HANDLE ProcessId, _In_ PIMAGE_INFO ImageInfo)
{
	 UCHAR uszSigLevel = (UCHAR)ImageInfo->ImageSignatureLevel;
	 UCHAR uszSigType = (UCHAR)ImageInfo->ImageSignatureType;
	if (ImageInfo->SystemModeImage)
	{
	     // Driver Monitoring
	     // TMP CODE
	    DBG_DEBUG("%s, Kernel %wZ Base(%p) Size(0x%llX) SigLevel(%u:%hs) SigType(%u:%hs)",
			__FUNCTIONW__,
	        FullImageName, ImageInfo->ImageBase, (ULONG64)ImageInfo->ImageSize,
	        uszSigLevel, SigLevelToStr(uszSigLevel),
	        uszSigType, SigTypeToStr(uszSigType));
	}
	else
	{
	     // User-Mode Monitoring
	     // TMP CODE
	    DBG_DEBUG("%s, User Pid(%Iu) %wZ Base(%p) Size(0x%llX) SigLevel(%u:%hs) SigType(%u:%hs)",
			__FUNCTIONW__,
	        (ULONG_PTR)ProcessId,
	        FullImageName, ImageInfo->ImageBase, (ULONG64)ImageInfo->ImageSize,
	        uszSigLevel, SigLevelToStr(uszSigLevel),
	        uszSigType, SigTypeToStr(uszSigType));
	}
}

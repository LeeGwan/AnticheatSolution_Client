#include "pch.h"

#define NDIS630 1 // fwpsk.h 는 NDIS 버전 매크로가 필요
#include <ndis.h>
#include <initguid.h> 
#include <fwpsk.h>
#include <fwpmk.h>
#include <ip2string.h> 
#include <wdm.h>
DEFINE_GUID(GUID_CALLOUT_INSPECTION, 0x7a1b2c3d, 0x4e5f, 0x6071, 0x82, 0x93, 0xa4, 0xb5, 0xc6, 0xd7, 0xe8, 0xf9); // 추후 연구 필요 msdn 기준 겹치면 문제 발생

static BOOLEAN g_bNetRegistered = FALSE;
static HANDLE g_hEngine = NULL;
static UINT32 g_CallOutId = 0;

static BOOLEAN IsPrivateIpv4(UINT32 Ip)
{
	return ((Ip & 0xFF000000) == 0x0A000000) ||   // 10.0.0.0/8
		((Ip & 0xFFF00000) == 0xAC100000) ||   // 172.16.0.0/12
		((Ip & 0xFFFF0000) == 0xC0A80000);     // 192.168.0.0/16
}

void FwpsCalloutClassifyFn3(
	const FWPS_INCOMING_VALUES0* inFixedValues,
	const FWPS_INCOMING_METADATA_VALUES0* inMetaValues,
	void* layerData,
	const void* classifyContext,
	const FWPS_FILTER3* filter,
	UINT64 flowContext,
	FWPS_CLASSIFY_OUT0* classifyOut
)
{
	UNREFERENCED_PARAMETER(layerData);
	UNREFERENCED_PARAMETER(classifyContext);
	UNREFERENCED_PARAMETER(filter);
	UNREFERENCED_PARAMETER(flowContext);

	UINT32 Ip = inFixedValues->incomingValue[FWPS_FIELD_ALE_AUTH_CONNECT_V4_IP_REMOTE_ADDRESS].value.uint32;

	if (FALSE == IsPrivateIpv4(Ip))
	{
		//const WCHAR* pwszProcessName = L"";
		UINT64 pid = 0;
		//WCHAR    wszIP[32] = { 0, };
		//IN_ADDR addr;

		//addr.S_un.S_addr = RtlUlongByteSwap(Ip);
		//RtlIpv4AddressToStringW(&addr, wszIP);

		if (FWPS_IS_METADATA_FIELD_PRESENT(inMetaValues, FWPS_METADATA_FIELD_PROCESS_PATH) && inMetaValues->processPath != NULL)
		{
			const FWP_BYTE_BLOB* path = inMetaValues->processPath;
			DBG_DEBUG("FwpsCalloutClassifyFn3, path(%s)", (PCWCH)path->data);
			//const WCHAR* pwszSlash = wcsrchr(wszProcessPath, L'\\');
			//pwszProcessName = pwszSlash ? pwszSlash + 1 : wszProcessPath;
		}
		if (FWPS_IS_METADATA_FIELD_PRESENT(inMetaValues, FWPS_METADATA_FIELD_PROCESS_ID) && inMetaValues->processId != 0)
		{
			pid = inMetaValues->processId;
			DBG_DEBUG("FwpsCalloutClassifyFn3, IP(%u.%u.%u.%u) \n", (Ip >> 24) & 0xFF,
				(Ip >> 16) & 0xFF,
				(Ip >> 8) & 0xFF,
				Ip & 0xFF);
		}
		//DBG_DEBUG("FwpsCalloutClassifyFn3, IP(%ws) wszProcessPath(%ws)\n", wszIP, wszProcessPath);
	}

	classifyOut->actionType = FWP_ACTION_CONTINUE;
}

NTSTATUS FwpsCalloutNotifyFn3(
	FWPS_CALLOUT_NOTIFY_TYPE notifyType,
	const GUID* filterKey,
	FWPS_FILTER3* filter)
{
	UNREFERENCED_PARAMETER(notifyType);
	UNREFERENCED_PARAMETER(filterKey);
	UNREFERENCED_PARAMETER(filter);
	return STATUS_SUCCESS;
}

NTSTATUS GuardNetInit(_In_ PDEVICE_OBJECT DeviceObject)
{
	NTSTATUS status;
	FWPS_CALLOUT3 CallOut3 = { 0, };
	FWPM_CALLOUT0 CallOut0 = { 0, };
	FWPM_FILTER0  filter = { 0 };
	FWPM_SESSION0 session = { 0, };
	WCHAR wszName[] = L"IP Blocklist";
	WCHAR description[] = L"AntiCheat Block the IP";

	CallOut3.calloutKey = GUID_CALLOUT_INSPECTION;
	CallOut3.classifyFn = FwpsCalloutClassifyFn3;
	CallOut3.notifyFn = FwpsCalloutNotifyFn3;

	status = FwpsCalloutRegister3(DeviceObject, &CallOut3, &g_CallOutId);
	if (status == STATUS_SUCCESS)
	{
		g_bNetRegistered = TRUE;

		session.displayData.name = wszName;
		session.displayData.description = description;
		session.flags = FWPM_SESSION_FLAG_DYNAMIC;

		status = FwpmEngineOpen0(NULL, RPC_C_AUTHN_WINNT, NULL, &session, &g_hEngine);
		if (status == STATUS_SUCCESS)
		{
			CallOut0.calloutKey = GUID_CALLOUT_INSPECTION;
			CallOut0.displayData.name = wszName;
			CallOut0.displayData.description = description;
			CallOut0.applicableLayer = FWPM_LAYER_ALE_AUTH_CONNECT_V4;

			status = FwpmCalloutAdd0(g_hEngine, &CallOut0, NULL, NULL);
			if (status == STATUS_SUCCESS)
			{
				filter.layerKey = FWPM_LAYER_ALE_AUTH_CONNECT_V4;
				filter.displayData.name = wszName;
				filter.displayData.description = description;
				filter.action.type = FWP_ACTION_CALLOUT_INSPECTION;	
				filter.action.calloutKey = GUID_CALLOUT_INSPECTION;

				status = FwpmFilterAdd0(g_hEngine, &filter, NULL, NULL);
				if (status != STATUS_SUCCESS)
				{
					DBG_ERROR("%s, FwpmFilterAdd0 Failed(0x%08X)",__FUNCTIONW__, status);
				}
			}
			else
			{
				DBG_ERROR("%s, FwpmCalloutAdd0 Failed(0x%08X)", __FUNCTIONW__, status);
			}
		}
		else
		{
			DBG_ERROR("%s, FwpmEngineOpen0 Failed(0x%08X)", __FUNCTIONW__, status);
		}
	}
	else
	{
		DBG_ERROR("%s, FwpsCalloutRegister3 Failed(0x%08X)", __FUNCTIONW__, status);
	}

	if (status != STATUS_SUCCESS)
	{
		GuardNetUninit();
	}
	return status;
}

VOID GuardNetUninit(VOID)
{
	if (g_hEngine)
	{
		FwpmEngineClose0(g_hEngine);	
		g_hEngine = NULL;
	}

	if (g_bNetRegistered)
	{
		NTSTATUS status = FwpsCalloutUnregisterById0(g_CallOutId);
		if (status != STATUS_SUCCESS)
		{
			DBG_ERROR("%s, FwpsCalloutUnregisterById0 Failed(0x%08X)", __FUNCTIONW__, status);
		}
		g_bNetRegistered = FALSE;
	}
}
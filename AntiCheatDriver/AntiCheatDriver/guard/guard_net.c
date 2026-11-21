#include "pch.h"

#define NDIS630 1 // fwpsk.h 는 NDIS 버전 매크로가 필요
#include <ndis.h>
#include <initguid.h> 
#include <fwpsk.h>
#include <fwpmk.h>
#include <ip2string.h> 
#include <wdm.h>

#include "Event/GuardEvent.h"
#include "kstl_common.h"
#include "EventDispatcher.h"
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


	UINT32 RemoteIp = inFixedValues->incomingValue[FWPS_FIELD_ALE_AUTH_CONNECT_V4_IP_REMOTE_ADDRESS].value.uint32;
	if (IsPrivateIpv4(RemoteIp) == FALSE)
	{
		PAC_EVENT_NET pac_event_net = (PAC_EVENT_NET)ExAllocatePool2(POOL_FLAG_NON_PAGED, sizeof(AC_EVENT_NET), KSTL_TAG_EVENT);
		if (pac_event_net != 0)
		{
			pac_event_net->Pid = inMetaValues->processId;
			pac_event_net->Protocol = inFixedValues->incomingValue[FWPS_FIELD_ALE_AUTH_CONNECT_V4_IP_PROTOCOL].value.uint8; // IPPROTO_TCP(6), IPPROTO_UDP(17) ...
			//IPPROTO_UDP
			pac_event_net->LocalIp = inFixedValues->incomingValue[FWPS_FIELD_ALE_AUTH_CONNECT_V4_IP_LOCAL_ADDRESS].value.uint32;
			pac_event_net->LocalPort = inFixedValues->incomingValue[FWPS_FIELD_ALE_AUTH_CONNECT_V4_IP_LOCAL_PORT].value.uint16;

			pac_event_net->RemoteIp = RemoteIp;
			pac_event_net->RemotePort = inFixedValues->incomingValue[FWPS_FIELD_ALE_AUTH_CONNECT_V4_IP_REMOTE_PORT].value.uint16;
			if (FWPS_IS_METADATA_FIELD_PRESENT(inMetaValues, FWPS_METADATA_FIELD_PROCESS_PATH) && inMetaValues->processPath != NULL)
			{
				pac_event_net->ProcessPath.Length = 0;
				pac_event_net->ProcessPath.MaximumLength = (USHORT)inMetaValues->processPath->size;
				pac_event_net->ProcessPath.Buffer = (PWCH)ExAllocatePool2(POOL_FLAG_NON_PAGED, pac_event_net->ProcessPath.MaximumLength, KSTL_TAG_EVENT);
				if (pac_event_net->ProcessPath.Buffer != 0)
				{
					RtlCopyMemory(pac_event_net->ProcessPath.Buffer, (PWCH)inMetaValues->processPath->data, pac_event_net->ProcessPath.MaximumLength);
				}
				else
				{
					DBG_ERROR("%s, ExAllocatePool2 Failed)", __FUNCTIONW__);
				}
			}

			PAC_EVENT pac_event = AcAllocEvent(AC_EVT_NET);
			if (pac_event)
			{
				pac_event->Event = pac_event_net;
				SendEventToDispatcher(pac_event);
			}
			else
			{
				DBG_ERROR("%s, AcAllocEvent Failed pac_event_net)", __FUNCTIONW__);
				if (pac_event_net->ProcessPath.Buffer != 0)
				{
					FreeUnicodeString(pac_event_net->ProcessPath.Buffer);
				}
				ExFreePoolWithTag(pac_event_net, KSTL_TAG_EVENT);
			}
		}
		else
		{
			DBG_ERROR("%s, ExAllocatePool2 Failed pac_event_net)", __FUNCTIONW__);
		}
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

static NTSTATUS GuardNetRegister(_In_ PDEVICE_OBJECT DeviceObject)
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
					DBG_ERROR("%s, FwpmFilterAdd0 Failed(0x%08X)", __FUNCTIONW__, status);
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

NTSTATUS GuardNetInit(_In_ PDEVICE_OBJECT DeviceObject)
{
	NTSTATUS status;

	status = GuardNetRegister(DeviceObject);
	if (status == STATUS_SUCCESS)
	{
		// Load policy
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
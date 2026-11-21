#include "pch.h"
#include "GuardEvent.h"
#include "kstl_common.h"
static const UINT32 g_EventDataSize[AC_EVT_MAX] =
{
	[AC_EVT_NET] = sizeof(AC_EVENT_NET),
	[AC_EVT_PROCESS] = sizeof(AC_EVENT_PROCESS),
};

AC_EVENT* AcAllocEvent(AC_EVENT_TYPE Type)
{
	UINT32 DataSize = g_EventDataSize[Type];
	PAC_EVENT ac_event = (PAC_EVENT)ExAllocatePool2(POOL_FLAG_NON_PAGED, DataSize, KSTL_TAG_EVENT);
	if (ac_event == 0) return 0;

	ac_event->Type = Type;
	ac_event->DataSize = DataSize;

	return ac_event;
}

BOOLEAN DeepCopyUnicodeString(_Out_ PUNICODE_STRING Dest, _In_ PCUNICODE_STRING Source)
{
	if (Dest == NULL || Source == NULL || Source->Buffer == NULL) return FALSE;

	Dest->Buffer = (PWCH)ExAllocatePool2(POOL_FLAG_NON_PAGED, Source->Length + sizeof(WCHAR), KSTL_TAG_EVENT);
	if (Dest->Buffer == NULL) return FALSE;

	Dest->Length = 0;
	Dest->MaximumLength = (USHORT)(Source->Length + sizeof(WCHAR));
	RtlCopyUnicodeString(Dest, Source);	
	return TRUE;
}

VOID FreeUnicodeString(_In_ PWCH pwszBuffer)
{
	if (pwszBuffer != NULL)
	{
		ExFreePoolWithTag(pwszBuffer, KSTL_TAG_EVENT);
		pwszBuffer = NULL;
	}
}

#include "pch.h"
#include "GuardEvent.h"
#include "kstl_common.h"
// 이벤트 타입별 데이터 크기
static const UINT32 g_EventDataSize[AC_EVT_MAX] =
{
	[AC_EVT_NET] = sizeof(AC_EVENT_NET),
	[AC_EVT_PROCESS] = sizeof(AC_EVENT_PROCESS),
};

/**
 * @details 이벤트를 할당하고 Type, DataSize를 채웁니다. 할당 크기는 g_EventDataSize[Type]입니다.
 * @param[in] Type 이벤트 타입
 * @return AC_EVENT* 할당한 이벤트, 실패 시 NULL
 * @warning Event 필드는 호출자가 채웁니다. 이벤트는 디스패처 스레드가 처리 후 해제합니다.
 * @see SendEventToDispatcher()
 * @author 이관호 (2026-10-17) 최초 작성
 */
AC_EVENT* AcAllocEvent(AC_EVENT_TYPE Type)
{
	UINT32 DataSize = g_EventDataSize[Type];
	PAC_EVENT ac_event = (PAC_EVENT)ExAllocatePool2(POOL_FLAG_NON_PAGED, DataSize, KSTL_TAG_EVENT);
	if (ac_event == 0) return 0;

	ac_event->Type = Type;
	ac_event->DataSize = DataSize;

	return ac_event;
}

/**
 * @details 문자열 버퍼를 새로 할당해 복사합니다 (NULL 종료 포함).
 * @param[out] Dest 복사본 (버퍼는 FreeUnicodeString으로 해제)
 * @param[in] Source 원본 문자열
 * @return BOOLEAN 성공 시 TRUE
 * @see FreeUnicodeString()
 * @author 이관호 (2026-11-21) 최초 작성
 */
BOOLEAN DeepCopyUnicodeString(_Out_ PUNICODE_STRING Dest, _In_opt_ PCUNICODE_STRING Source)
{
	if (Dest == NULL || Source == NULL || Source->Buffer == NULL) return FALSE;

	Dest->Buffer = (PWCH)ExAllocatePool2(POOL_FLAG_NON_PAGED, Source->Length + sizeof(WCHAR), KSTL_TAG_EVENT);
	if (Dest->Buffer == NULL) return FALSE;

	Dest->Length = 0;
	Dest->MaximumLength = (USHORT)(Source->Length + sizeof(WCHAR));
	RtlCopyUnicodeString(Dest, Source);	
	return TRUE;
}

/**
 * @details DeepCopyUnicodeString으로 할당한 버퍼를 해제합니다.
 * @param[in] pwszBuffer 해제할 버퍼
 * @see DeepCopyUnicodeString()
 * @author 이관호 (2026-11-21) 최초 작성
 */
VOID FreeUnicodeString(_In_ PWCH pwszBuffer)
{
	if (pwszBuffer != NULL)
	{
		ExFreePoolWithTag(pwszBuffer, KSTL_TAG_EVENT);
		pwszBuffer = NULL;
	}
}

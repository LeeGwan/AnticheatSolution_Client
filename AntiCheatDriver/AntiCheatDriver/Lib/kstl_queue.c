#include "pch.h"
#include "kstl_common.h"
#include "kstl_queue.h"

// 노드 뒤에 데이터 저장
typedef struct _KSTL_QUEUE_NODE
{
	LIST_ENTRY Link;
}KSTL_QUEUE_NODE;

#define QUEUE_NODE_DATA(Node)	((PUCHAR)((Node) + 1))

/**
 * @details 큐를 초기화합니다.
 * @param[out] Queue 초기화할 큐
 * @param[in] ElemSize 원소 크기 (바이트, 0 불가)
 * @return NTSTATUS 성공 시 STATUS_SUCCESS
 * @see KstlQueueUninit()
 * @author 이관호 (2026-11-08) 최초 작성
 */
NTSTATUS KstlQueueInit(_Out_ KSTL_QUEUE* Queue, _In_ UINT32 ElemSize)
{
	NTSTATUS status = STATUS_INVALID_PARAMETER;

	if (Queue && ElemSize != 0)
	{
		RtlZeroMemory(Queue, sizeof(KSTL_QUEUE));

		status = ExInitializeLookasideListEx(&Queue->Pool, NULL, NULL, NonPagedPoolNx, 0, sizeof(KSTL_QUEUE_NODE) + ElemSize, KSTL_TAG_QUEUE, 0);
		if (status == STATUS_SUCCESS)
		{
			InitializeListHead(&Queue->Head);
			KeInitializeSpinLock(&Queue->Lock);
			Queue->ElemSize = ElemSize;
			Queue->Count = 0;
			Queue->bInitialized = TRUE;
		}
		else
		{
			DBG_ERROR("KstlQueueInit, ExInitializeLookasideListEx Failed(0x%08X)", status);
		}
	}
	return status;
}

/**
 * @details 큐에 남은 원소를 버리고 큐를 해제합니다.
 * @param[in,out] Queue 해제할 큐
 * @warning 원소가 포인터면 가리키는 메모리는 해제하지 않습니다.
 * @see KstlQueueInit(), KstlQueueClear()
 * @author 이관호 (2026-11-08) 최초 작성
 */
VOID KstlQueueUninit(_Inout_ KSTL_QUEUE* Queue)
{
	if (Queue && Queue->bInitialized)
	{
		Queue->bInitialized = FALSE;

		KstlQueueClear(Queue);
		ExDeleteLookasideListEx(&Queue->Pool);
	}
}

/**
 * @details 원소를 복사해서 큐 끝에 넣습니다.
 * @param[in,out] Queue 대상 큐
 * @param[in] Elem 넣을 원소 (ElemSize만큼 복사)
 * @return NTSTATUS 성공 시 STATUS_SUCCESS
 * @see KstlQueuePop()
 * @author 이관호 (2026-11-08) 최초 작성
 */
NTSTATUS KstlQueuePush(_Inout_ KSTL_QUEUE* Queue, _In_ const VOID* Elem)
{
	NTSTATUS status = STATUS_INVALID_PARAMETER;
	KIRQL oldIrql = PASSIVE_LEVEL;
	KSTL_QUEUE_NODE* node = NULL;

	if (Queue && Elem)
	{
		node = (KSTL_QUEUE_NODE*)ExAllocateFromLookasideListEx(&Queue->Pool);
		if (node)
		{
			RtlCopyMemory(QUEUE_NODE_DATA(node), Elem, Queue->ElemSize);

			KeAcquireSpinLock(&Queue->Lock, &oldIrql);
			InsertTailList(&Queue->Head, &node->Link);
			Queue->Count++;
			KeReleaseSpinLock(&Queue->Lock, oldIrql);

			status = STATUS_SUCCESS;
		}
		else
		{
			status = STATUS_INSUFFICIENT_RESOURCES;
		}
	}
	return status;
}

/**
 * @details 큐 맨 앞의 원소를 꺼내서 복사합니다.
 * @param[in,out] Queue 대상 큐
 * @param[out] OutElem 꺼낸 원소를 받을 버퍼 (ElemSize 이상)
 * @return BOOLEAN 꺼냈으면 TRUE, 큐가 비어 있으면 FALSE
 * @see KstlQueuePush()
 * @author 이관호 (2026-11-08) 최초 작성
 */
_Success_(return) BOOLEAN KstlQueuePop(_Inout_ KSTL_QUEUE* Queue, _Out_ PVOID OutElem)
{
	BOOLEAN bPopped = FALSE;
	KIRQL oldIrql = PASSIVE_LEVEL;
	KSTL_QUEUE_NODE* node = NULL;

	if (Queue && OutElem)
	{
		KeAcquireSpinLock(&Queue->Lock, &oldIrql);
		if (!IsListEmpty(&Queue->Head))
		{
			node = CONTAINING_RECORD(RemoveHeadList(&Queue->Head), KSTL_QUEUE_NODE, Link);
			Queue->Count--;
		}
		KeReleaseSpinLock(&Queue->Lock, oldIrql);

		if (node)
		{
			RtlCopyMemory(OutElem, QUEUE_NODE_DATA(node), Queue->ElemSize);
			ExFreeToLookasideListEx(&Queue->Pool, node);
			bPopped = TRUE;
		}
	}
	return bPopped;
}

/**
 * @details 큐에 들어 있는 원소 개수를 돌려줍니다.
 * @param[in] Queue 대상 큐
 * @return LONG 원소 개수
 * @warning 락 없이 읽음
 * @author 이관호 (2026-11-08) 최초 작성
 */
LONG KstlQueueSize(_In_ KSTL_QUEUE* Queue)
{
	LONG count = 0;

	if (Queue)
	{
		count = Queue->Count;
	}
	return count;
}

/**
 * @details 큐의 모든 원소를 버립니다.
 * @param[in,out] Queue 대상 큐
 * @warning 원소가 포인터면 가리키는 메모리는 해제하지 않습니다.
 * @see KstlQueueUninit()
 * @author 이관호 (2026-11-08) 최초 작성
 */
VOID KstlQueueClear(_Inout_ KSTL_QUEUE* Queue)
{
	KIRQL oldIrql = PASSIVE_LEVEL;
	KSTL_QUEUE_NODE* node = NULL;
	BOOLEAN bMore = TRUE;

	if (Queue)
	{
		while (bMore)
		{
			node = NULL;

			KeAcquireSpinLock(&Queue->Lock, &oldIrql);
			if (!IsListEmpty(&Queue->Head))
			{
				node = CONTAINING_RECORD(RemoveHeadList(&Queue->Head), KSTL_QUEUE_NODE, Link);
				Queue->Count--;
			}
			KeReleaseSpinLock(&Queue->Lock, oldIrql);

			if (node)
			{
				ExFreeToLookasideListEx(&Queue->Pool, node);
			}
			else
			{
				bMore = FALSE;
			}
		}
	}
}

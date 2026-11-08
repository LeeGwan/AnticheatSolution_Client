#include "pch.h"
#include "kstl_common.h"
#include "kstl_queue.h"

// Element data follows the node header
typedef struct _KSTL_QUEUE_NODE
{
	LIST_ENTRY Link;
}KSTL_QUEUE_NODE;

#define QUEUE_NODE_DATA(Node)	((PUCHAR)((Node) + 1))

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

VOID KstlQueueUninit(_Inout_ KSTL_QUEUE* Queue)
{
	if (Queue && Queue->bInitialized)
	{
		Queue->bInitialized = FALSE;

		KstlQueueClear(Queue);
		ExDeleteLookasideListEx(&Queue->Pool);
	}
}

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

LONG KstlQueueSize(_In_ KSTL_QUEUE* Queue)
{
	LONG count = 0;

	if (Queue)
	{
		count = Queue->Count;
	}
	return count;
}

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

#pragma once

// FIFO queue, elements are copied in/out, no size limit. Ops: IRQL <= DISPATCH_LEVEL
typedef struct _KSTL_QUEUE
{
	LIST_ENTRY			Head;
	KSPIN_LOCK			Lock;
	LOOKASIDE_LIST_EX	Pool;
	UINT32				ElemSize;
	volatile LONG		Count;
	BOOLEAN				bInitialized;
}KSTL_QUEUE;

#ifdef __cplusplus
extern "C" {
#endif
// PASSIVE_LEVEL
NTSTATUS KstlQueueInit(_Out_ KSTL_QUEUE* Queue, _In_ UINT32 ElemSize);
VOID KstlQueueUninit(_Inout_ KSTL_QUEUE* Queue);

NTSTATUS KstlQueuePush(_Inout_ KSTL_QUEUE* Queue, _In_ const VOID* Elem);
_Success_(return) BOOLEAN KstlQueuePop(_Inout_ KSTL_QUEUE* Queue, _Out_ PVOID OutElem);
LONG KstlQueueSize(_In_ KSTL_QUEUE* Queue);
VOID KstlQueueClear(_Inout_ KSTL_QUEUE* Queue);
#ifdef __cplusplus
}
#endif
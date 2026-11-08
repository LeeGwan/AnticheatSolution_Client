#pragma once

// Returns <0, 0, >0 like memcmp. Receives pointers to two keys
typedef int(*KSTL_COMPARE_FN)(_In_ const VOID* A, _In_ const VOID* B);

// Called under the tree lock: no waiting, no re-entering the tree
typedef VOID(*KSTL_TREE_FOREACH_FN)(_In_ const VOID* Key, _In_ PVOID Value, _In_opt_ PVOID Context);

// Ordered map on the kernel AVL table, one spinlock. Keys/values are copied. Ops: IRQL <= DISPATCH_LEVEL
// Lookups splay the tree, so reads are serialized too
typedef struct _KSTL_TREE
{
	RTL_AVL_TABLE		Table;
	KSPIN_LOCK			Lock;
	UINT32				KeySize;
	UINT32				ValueSize;	// 0 = set
	KSTL_COMPARE_FN		CompareFn;
	BOOLEAN				bInitialized;
}KSTL_TREE;

int KstlCompareU64(_In_ const VOID* A, _In_ const VOID* B);

// PASSIVE_LEVEL
NTSTATUS KstlTreeInit(_Out_ KSTL_TREE* Tree, _In_ UINT32 KeySize, _In_ UINT32 ValueSize, _In_ KSTL_COMPARE_FN CompareFn);
VOID KstlTreeUninit(_Inout_ KSTL_TREE* Tree);

// Insert or overwrite. Value may be NULL only when ValueSize is 0
NTSTATUS KstlTreeSet(_Inout_ KSTL_TREE* Tree, _In_ const VOID* Key, _In_opt_ const VOID* Value);

// OutValue may be NULL (existence check)
_Success_(return) BOOLEAN KstlTreeGet(_Inout_ KSTL_TREE* Tree, _In_ const VOID* Key, _Out_opt_ PVOID OutValue);
BOOLEAN KstlTreeErase(_Inout_ KSTL_TREE* Tree, _In_ const VOID* Key);

// Ascending key order
VOID KstlTreeForEach(_Inout_ KSTL_TREE* Tree, _In_ KSTL_TREE_FOREACH_FN Fn, _In_opt_ PVOID Context);
ULONG KstlTreeSize(_Inout_ KSTL_TREE* Tree);

#include "pch.h"
#include "kstl_common.h"
#include "kstl_tree.h"

static PVOID NTAPI TreeAllocate(_In_ PRTL_AVL_TABLE Table, _In_ CLONG ByteSize);
static VOID NTAPI TreeFree(_In_ PRTL_AVL_TABLE Table, _In_ PVOID Buffer);
static RTL_GENERIC_COMPARE_RESULTS NTAPI TreeCompare(_In_ PRTL_AVL_TABLE Table, _In_ PVOID FirstStruct, _In_ PVOID SecondStruct);

int KstlCompareU64(_In_ const VOID* A, _In_ const VOID* B)
{
	int result = 0;
	UINT64 first = *(const UINT64*)A;
	UINT64 second = *(const UINT64*)B;

	if (first < second)
	{
		result = -1;
	}
	else if (first > second)
	{
		result = 1;
	}
	return result;
}

NTSTATUS KstlTreeInit(_Out_ KSTL_TREE* Tree, _In_ UINT32 KeySize, _In_ UINT32 ValueSize, _In_ KSTL_COMPARE_FN CompareFn)
{
	NTSTATUS status = STATUS_INVALID_PARAMETER;

	if (Tree && CompareFn && KeySize != 0)
	{
		RtlZeroMemory(Tree, sizeof(KSTL_TREE));

		Tree->KeySize = KeySize;
		Tree->ValueSize = ValueSize;
		Tree->CompareFn = CompareFn;
		KeInitializeSpinLock(&Tree->Lock);
		RtlInitializeGenericTableAvl(&Tree->Table, TreeCompare, TreeAllocate, TreeFree, Tree);
		Tree->bInitialized = TRUE;
		status = STATUS_SUCCESS;
	}
	return status;
}

VOID KstlTreeUninit(_Inout_ KSTL_TREE* Tree)
{
	PVOID elem = NULL;

	if (Tree && Tree->bInitialized)
	{
		Tree->bInitialized = FALSE;

		while ((elem = RtlGetElementGenericTableAvl(&Tree->Table, 0)) != NULL)
		{
			RtlDeleteElementGenericTableAvl(&Tree->Table, elem);
		}
	}
}

NTSTATUS KstlTreeSet(_Inout_ KSTL_TREE* Tree, _In_ const VOID* Key, _In_opt_ const VOID* Value)
{
	NTSTATUS status = STATUS_INVALID_PARAMETER;
	KIRQL oldIrql = PASSIVE_LEVEL;
	PUCHAR buf = NULL;
	PUCHAR elem = NULL;
	UINT32 totalSize = 0;
	BOOLEAN bNew = FALSE;

	if (Tree && Key && (Tree->ValueSize == 0 || Value))
	{
		totalSize = Tree->KeySize + Tree->ValueSize;

		buf = (PUCHAR)ExAllocatePoolWithTag(NonPagedPoolNx, totalSize, KSTL_TAG_TREE);
		if (buf)
		{
			// Element layout: key bytes, then value bytes
			RtlCopyMemory(buf, Key, Tree->KeySize);
			if (Tree->ValueSize)
			{
				RtlCopyMemory(buf + Tree->KeySize, Value, Tree->ValueSize);
			}

			KeAcquireSpinLock(&Tree->Lock, &oldIrql);
			elem = (PUCHAR)RtlInsertElementGenericTableAvl(&Tree->Table, buf, totalSize, &bNew);
			if (elem && !bNew && Tree->ValueSize)
			{
				RtlCopyMemory(elem + Tree->KeySize, Value, Tree->ValueSize);
			}
			KeReleaseSpinLock(&Tree->Lock, oldIrql);

			ExFreePoolWithTag(buf, KSTL_TAG_TREE);

			status = elem ? STATUS_SUCCESS : STATUS_INSUFFICIENT_RESOURCES;
		}
		else
		{
			status = STATUS_INSUFFICIENT_RESOURCES;
		}
	}
	return status;
}

_Success_(return) BOOLEAN KstlTreeGet(_Inout_ KSTL_TREE* Tree, _In_ const VOID* Key, _Out_opt_ PVOID OutValue)
{
	BOOLEAN bFound = FALSE;
	KIRQL oldIrql = PASSIVE_LEVEL;
	PUCHAR elem = NULL;

	if (Tree && Key)
	{
		KeAcquireSpinLock(&Tree->Lock, &oldIrql);
		elem = (PUCHAR)RtlLookupElementGenericTableAvl(&Tree->Table, (PVOID)Key);
		if (elem)
		{
			bFound = TRUE;
			if (OutValue && Tree->ValueSize)
			{
				RtlCopyMemory(OutValue, elem + Tree->KeySize, Tree->ValueSize);
			}
		}
		KeReleaseSpinLock(&Tree->Lock, oldIrql);
	}
	return bFound;
}

BOOLEAN KstlTreeErase(_Inout_ KSTL_TREE* Tree, _In_ const VOID* Key)
{
	BOOLEAN bRemoved = FALSE;
	KIRQL oldIrql = PASSIVE_LEVEL;

	if (Tree && Key)
	{
		KeAcquireSpinLock(&Tree->Lock, &oldIrql);
		bRemoved = RtlDeleteElementGenericTableAvl(&Tree->Table, (PVOID)Key);
		KeReleaseSpinLock(&Tree->Lock, oldIrql);
	}
	return bRemoved;
}

VOID KstlTreeForEach(_Inout_ KSTL_TREE* Tree, _In_ KSTL_TREE_FOREACH_FN Fn, _In_opt_ PVOID Context)
{
	KIRQL oldIrql = PASSIVE_LEVEL;
	PVOID restartKey = NULL;
	PUCHAR elem = NULL;

	if (Tree && Fn)
	{
		KeAcquireSpinLock(&Tree->Lock, &oldIrql);
		elem = (PUCHAR)RtlEnumerateGenericTableWithoutSplayingAvl(&Tree->Table, &restartKey);
		while (elem)
		{
			Fn(elem, elem + Tree->KeySize, Context);
			elem = (PUCHAR)RtlEnumerateGenericTableWithoutSplayingAvl(&Tree->Table, &restartKey);
		}
		KeReleaseSpinLock(&Tree->Lock, oldIrql);
	}
}

ULONG KstlTreeSize(_Inout_ KSTL_TREE* Tree)
{
	ULONG count = 0;
	KIRQL oldIrql = PASSIVE_LEVEL;

	if (Tree)
	{
		KeAcquireSpinLock(&Tree->Lock, &oldIrql);
		count = RtlNumberGenericTableElementsAvl(&Tree->Table);
		KeReleaseSpinLock(&Tree->Lock, oldIrql);
	}
	return count;
}

static PVOID NTAPI TreeAllocate(_In_ PRTL_AVL_TABLE Table, _In_ CLONG ByteSize)
{
	UNREFERENCED_PARAMETER(Table);

	return ExAllocatePoolWithTag(NonPagedPoolNx, ByteSize, KSTL_TAG_TREE);
}

static VOID NTAPI TreeFree(_In_ PRTL_AVL_TABLE Table, _In_ PVOID Buffer)
{
	UNREFERENCED_PARAMETER(Table);

	ExFreePoolWithTag(Buffer, KSTL_TAG_TREE);
}

// The key is the first field of every element
static RTL_GENERIC_COMPARE_RESULTS NTAPI TreeCompare(_In_ PRTL_AVL_TABLE Table, _In_ PVOID FirstStruct, _In_ PVOID SecondStruct)
{
	RTL_GENERIC_COMPARE_RESULTS compareResult = GenericEqual;
	KSTL_TREE* tree = (KSTL_TREE*)Table->TableContext;
	int result = tree->CompareFn(FirstStruct, SecondStruct);

	if (result < 0)
	{
		compareResult = GenericLessThan;
	}
	else if (result > 0)
	{
		compareResult = GenericGreaterThan;
	}
	return compareResult;
}

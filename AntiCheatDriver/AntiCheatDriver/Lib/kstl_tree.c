#include "pch.h"
#include "kstl_common.h"
#include "kstl_tree.h"

static PVOID NTAPI TreeAllocate(_In_ PRTL_AVL_TABLE Table, _In_ CLONG ByteSize);
static VOID NTAPI TreeFree(_In_ PRTL_AVL_TABLE Table, _In_ PVOID Buffer);
static RTL_GENERIC_COMPARE_RESULTS NTAPI TreeCompare(_In_ PRTL_AVL_TABLE Table, _In_ PVOID FirstStruct, _In_ PVOID SecondStruct);

/**
 * @details UINT64 키 비교 함수입니다 (KstlTreeInit의 CompareFn용).
 * @param[in] A 비교할 키
 * @param[in] B 비교할 키
 * @return int A < B면 -1, 같으면 0, A > B면 1
 * @see KstlTreeInit()
 * @author 이관호 (2026-11-08) 최초 작성
 */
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

/**
 * @details 트리를 초기화합니다.
 * @param[out] Tree 초기화할 트리
 * @param[in] KeySize 키 크기 (바이트, 0 불가)
 * @param[in] ValueSize 값 크기 (0이면 키만 저장)
 * @param[in] CompareFn 키 비교 함수 (NULL 불가)
 * @return NTSTATUS 성공 시 STATUS_SUCCESS
 * @see KstlTreeUninit(), KstlCompareU64()
 * @author 이관호 (2026-11-08) 최초 작성
 */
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

/**
 * @details 트리의 모든 원소를 지웁니다.
 * @param[in,out] Tree 해제할 트리
 * @warning 다른 곳에서 사용 중이면 호출 금지
 * @see KstlTreeInit()
 * @author 이관호 (2026-11-08) 최초 작성
 */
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

/**
 * @details 키가 있으면 값을 덮어쓰고, 없으면 새로 넣습니다.
 * @param[in,out] Tree 대상 트리
 * @param[in] Key 키 (KeySize만큼 복사)
 * @param[in] Value 값 (ValueSize만큼 복사, ValueSize가 0이면 NULL 가능)
 * @return NTSTATUS 성공 시 STATUS_SUCCESS
 * @see KstlTreeGet(), KstlTreeErase()
 * @author 이관호 (2026-11-08) 최초 작성
 */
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
			// 키, 값 순서로 저장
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

/**
 * @details 키로 값을 찾습니다.
 * @param[in,out] Tree 대상 트리
 * @param[in] Key 찾을 키
 * @param[out] OutValue 값을 받을 버퍼 (NULL이면 존재 여부만 확인)
 * @return BOOLEAN 있으면 TRUE, 없으면 FALSE
 * @see KstlTreeSet()
 * @author 이관호 (2026-11-08) 최초 작성
 */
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

/**
 * @details 키에 해당하는 원소를 지웁니다.
 * @param[in,out] Tree 대상 트리
 * @param[in] Key 지울 키
 * @return BOOLEAN 지웠으면 TRUE, 키가 없으면 FALSE
 * @see KstlTreeSet()
 * @author 이관호 (2026-11-08) 최초 작성
 */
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

/**
 * @details 키 오름차순으로 모든 원소마다 Fn을 호출합니다.
 * @param[in,out] Tree 대상 트리
 * @param[in] Fn 원소마다 호출할 함수
 * @param[in] Context Fn에 넘길 값
 * @warning 락 잡은 상태로 Fn 호출
 * @author 이관호 (2026-11-08) 최초 작성
 */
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

/**
 * @details 트리에 들어 있는 원소 개수를 돌려줍니다.
 * @param[in,out] Tree 대상 트리
 * @return ULONG 원소 개수
 * @author 이관호 (2026-11-08) 최초 작성
 */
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

/**
 * @details 노드 메모리 할당 콜백입니다.
 * @param[in] Table 사용 안 함
 * @param[in] ByteSize 할당할 크기 (바이트)
 * @return PVOID 할당한 메모리, 실패 시 NULL
 * @see TreeFree()
 * @author 이관호 (2026-11-08) 최초 작성
 */
static PVOID NTAPI TreeAllocate(_In_ PRTL_AVL_TABLE Table, _In_ CLONG ByteSize)
{
	UNREFERENCED_PARAMETER(Table);

	return ExAllocatePoolWithTag(NonPagedPoolNx, ByteSize, KSTL_TAG_TREE);
}

/**
 * @details 노드 메모리 해제 콜백입니다.
 * @param[in] Table 사용 안 함
 * @param[in] Buffer 해제할 메모리
 * @see TreeAllocate()
 * @author 이관호 (2026-11-08) 최초 작성
 */
static VOID NTAPI TreeFree(_In_ PRTL_AVL_TABLE Table, _In_ PVOID Buffer)
{
	UNREFERENCED_PARAMETER(Table);

	ExFreePoolWithTag(Buffer, KSTL_TAG_TREE);
}

/**
 * @details 키 비교 콜백입니다.
 * @param[in] Table 테이블
 * @param[in] FirstStruct 비교할 원소
 * @param[in] SecondStruct 비교할 원소
 * @return RTL_GENERIC_COMPARE_RESULTS GenericLessThan / GenericEqual / GenericGreaterThan
 * @author 이관호 (2026-11-08) 최초 작성
 */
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

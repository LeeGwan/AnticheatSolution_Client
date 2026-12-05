#pragma once

// 키 비교 함수
typedef int(*KSTL_COMPARE_FN)(_In_ const VOID* A, _In_ const VOID* B);

// ForEach 콜백 (락 잡힌 상태로 호출)
typedef VOID(*KSTL_TREE_FOREACH_FN)(_In_ const VOID* Key, _In_ PVOID Value, _In_opt_ PVOID Context);

// 정렬 맵
// 조회할 때도 락 사용
typedef struct _KSTL_TREE
{
	RTL_AVL_TABLE		Table;
	KSPIN_LOCK			Lock;
	UINT32				KeySize;
	UINT32				ValueSize;	// 0이면 키만 저장
	KSTL_COMPARE_FN		CompareFn;
	BOOLEAN				bInitialized;
}KSTL_TREE;

int KstlCompareU64(_In_ const VOID* A, _In_ const VOID* B);

// PASSIVE_LEVEL
NTSTATUS KstlTreeInit(_Out_ KSTL_TREE* Tree, _In_ UINT32 KeySize, _In_ UINT32 ValueSize, _In_ KSTL_COMPARE_FN CompareFn);
VOID KstlTreeUninit(_Inout_ KSTL_TREE* Tree);

// 없으면 추가, 있으면 덮어씀
NTSTATUS KstlTreeSet(_Inout_ KSTL_TREE* Tree, _In_ const VOID* Key, _In_opt_ const VOID* Value);

// 값 찾기 (OutValue가 NULL이면 있는지만 확인)
_Success_(return) BOOLEAN KstlTreeGet(_Inout_ KSTL_TREE* Tree, _In_ const VOID* Key, _Out_opt_ PVOID OutValue);
BOOLEAN KstlTreeErase(_Inout_ KSTL_TREE* Tree, _In_ const VOID* Key);

// 키 순서대로 호출
VOID KstlTreeForEach(_Inout_ KSTL_TREE* Tree, _In_ KSTL_TREE_FOREACH_FN Fn, _In_opt_ PVOID Context);
ULONG KstlTreeSize(_Inout_ KSTL_TREE* Tree);

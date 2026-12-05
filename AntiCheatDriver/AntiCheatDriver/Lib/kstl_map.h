#pragma once

// 해시/비교 함수 (NULL이면 기본 함수 사용)
typedef UINT32(*KSTL_HASH_FN)(_In_ const VOID* Key, _In_ UINT32 KeySize);
typedef BOOLEAN(*KSTL_EQUAL_FN)(_In_ const VOID* A, _In_ const VOID* B, _In_ UINT32 KeySize);

// ForEach 콜백 (락 잡힌 상태로 호출)
typedef VOID(*KSTL_MAP_FOREACH_FN)(_In_ const VOID* Key, _In_ PVOID Value, _In_opt_ PVOID Context);

// 해시 맵
typedef struct _KSTL_MAP
{
	LIST_ENTRY*			Heads;
	KSPIN_LOCK*			Locks;
	UINT32				BucketCount;
	UINT32				KeySize;
	UINT32				ValueSize;	// 0이면 키만 저장
	KSTL_HASH_FN		HashFn;
	KSTL_EQUAL_FN		EqualFn;
	LOOKASIDE_LIST_EX	Pool;
	volatile LONG		Count;
	BOOLEAN				bInitialized;
}KSTL_MAP;

// PASSIVE_LEVEL
NTSTATUS KstlMapInit(_Out_ KSTL_MAP* Map, _In_ UINT32 BucketCount, _In_ UINT32 KeySize, _In_ UINT32 ValueSize, _In_opt_ KSTL_HASH_FN HashFn, _In_opt_ KSTL_EQUAL_FN EqualFn);
VOID KstlMapUninit(_Inout_ KSTL_MAP* Map);

// 없으면 추가, 있으면 덮어씀
NTSTATUS KstlMapSet(_Inout_ KSTL_MAP* Map, _In_ const VOID* Key, _In_opt_ const VOID* Value);

// 값 찾기 (OutValue가 NULL이면 있는지만 확인)
_Success_(return) BOOLEAN KstlMapGet(_In_ KSTL_MAP* Map, _In_ const VOID* Key, _Out_opt_ PVOID OutValue);
BOOLEAN KstlMapErase(_Inout_ KSTL_MAP* Map, _In_ const VOID* Key);

VOID KstlMapForEach(_In_ KSTL_MAP* Map, _In_ KSTL_MAP_FOREACH_FN Fn, _In_opt_ PVOID Context);
LONG KstlMapSize(_In_ KSTL_MAP* Map);

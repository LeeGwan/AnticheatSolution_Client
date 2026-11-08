#pragma once

// NULL in KstlMapInit = FNV-1a / byte compare over the key
typedef UINT32(*KSTL_HASH_FN)(_In_ const VOID* Key, _In_ UINT32 KeySize);
typedef BOOLEAN(*KSTL_EQUAL_FN)(_In_ const VOID* A, _In_ const VOID* B, _In_ UINT32 KeySize);

// Called under the bucket lock: no waiting, no re-entering the map
typedef VOID(*KSTL_MAP_FOREACH_FN)(_In_ const VOID* Key, _In_ PVOID Value, _In_opt_ PVOID Context);

// Unordered map, one spinlock per bucket. Keys/values are copied. Ops: IRQL <= DISPATCH_LEVEL
typedef struct _KSTL_MAP
{
	LIST_ENTRY*			Heads;
	KSPIN_LOCK*			Locks;
	UINT32				BucketCount;
	UINT32				KeySize;
	UINT32				ValueSize;	// 0 = set
	KSTL_HASH_FN		HashFn;
	KSTL_EQUAL_FN		EqualFn;
	LOOKASIDE_LIST_EX	Pool;
	volatile LONG		Count;
	BOOLEAN				bInitialized;
}KSTL_MAP;

// PASSIVE_LEVEL
NTSTATUS KstlMapInit(_Out_ KSTL_MAP* Map, _In_ UINT32 BucketCount, _In_ UINT32 KeySize, _In_ UINT32 ValueSize, _In_opt_ KSTL_HASH_FN HashFn, _In_opt_ KSTL_EQUAL_FN EqualFn);
VOID KstlMapUninit(_Inout_ KSTL_MAP* Map);

// Insert or overwrite. Value may be NULL only when ValueSize is 0
NTSTATUS KstlMapSet(_Inout_ KSTL_MAP* Map, _In_ const VOID* Key, _In_opt_ const VOID* Value);

// OutValue may be NULL (existence check)
_Success_(return) BOOLEAN KstlMapGet(_In_ KSTL_MAP* Map, _In_ const VOID* Key, _Out_opt_ PVOID OutValue);
BOOLEAN KstlMapErase(_Inout_ KSTL_MAP* Map, _In_ const VOID* Key);

VOID KstlMapForEach(_In_ KSTL_MAP* Map, _In_ KSTL_MAP_FOREACH_FN Fn, _In_opt_ PVOID Context);
LONG KstlMapSize(_In_ KSTL_MAP* Map);

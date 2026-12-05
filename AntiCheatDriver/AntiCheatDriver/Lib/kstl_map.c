#include "pch.h"
#include "kstl_common.h"
#include "kstl_map.h"

// 노드 뒤에 키, 값 저장
typedef struct _KSTL_MAP_ENTRY
{
	LIST_ENTRY	Link;
	UINT32		Hash;
	UINT32		Reserved;
}KSTL_MAP_ENTRY;

#define MAP_ENTRY_KEY(Entry)			((PUCHAR)((Entry) + 1))
#define MAP_ENTRY_VALUE(Map, Entry)		(MAP_ENTRY_KEY(Entry) + (Map)->KeySize)

static UINT32 MapDefaultHash(_In_ const VOID* Key, _In_ UINT32 KeySize);
static BOOLEAN MapDefaultEqual(_In_ const VOID* A, _In_ const VOID* B, _In_ UINT32 KeySize);
static KSTL_MAP_ENTRY* MapFindLocked(_In_ KSTL_MAP* Map, _In_ UINT32 Bucket, _In_ UINT32 Hash, _In_ const VOID* Key);

/**
 * @details 해시 맵을 초기화합니다.
 * @param[out] Map 초기화할 맵
 * @param[in] BucketCount 버킷 개수 (0 불가)
 * @param[in] KeySize 키 크기 (바이트, 0 불가)
 * @param[in] ValueSize 값 크기 (0이면 키만 저장)
 * @param[in] HashFn 해시 함수 (NULL이면 기본 함수)
 * @param[in] EqualFn 비교 함수 (NULL이면 기본 함수)
 * @return NTSTATUS 성공 시 STATUS_SUCCESS
 * @see KstlMapUninit()
 * @author 이관호 (2026-11-08) 최초 작성
 */
NTSTATUS KstlMapInit(_Out_ KSTL_MAP* Map, _In_ UINT32 BucketCount, _In_ UINT32 KeySize, _In_ UINT32 ValueSize, _In_opt_ KSTL_HASH_FN HashFn, _In_opt_ KSTL_EQUAL_FN EqualFn)
{
	NTSTATUS status = STATUS_INVALID_PARAMETER;

	if (Map && BucketCount != 0 && KeySize != 0)
	{
		RtlZeroMemory(Map, sizeof(KSTL_MAP));

		Map->Heads = (LIST_ENTRY*)ExAllocatePoolWithTag(NonPagedPoolNx, sizeof(LIST_ENTRY) * (SIZE_T)BucketCount, KSTL_TAG_MAP);
		Map->Locks = (KSPIN_LOCK*)ExAllocatePoolWithTag(NonPagedPoolNx, sizeof(KSPIN_LOCK) * (SIZE_T)BucketCount, KSTL_TAG_MAP);
		if (Map->Heads && Map->Locks)
		{
			for (UINT32 i = 0; i < BucketCount; i++)
			{
				InitializeListHead(&Map->Heads[i]);
				KeInitializeSpinLock(&Map->Locks[i]);
			}

			status = ExInitializeLookasideListEx(&Map->Pool, NULL, NULL, NonPagedPoolNx, 0, sizeof(KSTL_MAP_ENTRY) + KeySize + ValueSize, KSTL_TAG_MAP, 0);
			if (status == STATUS_SUCCESS)
			{
				Map->BucketCount = BucketCount;
				Map->KeySize = KeySize;
				Map->ValueSize = ValueSize;
				Map->HashFn = HashFn ? HashFn : MapDefaultHash;
				Map->EqualFn = EqualFn ? EqualFn : MapDefaultEqual;
				Map->Count = 0;
				Map->bInitialized = TRUE;
			}
			else
			{
				DBG_ERROR("KstlMapInit, ExInitializeLookasideListEx Failed(0x%08X)", status);
			}
		}
		else
		{
			DBG_ERROR("KstlMapInit, ExAllocatePoolWithTag Failed");
			status = STATUS_INSUFFICIENT_RESOURCES;
		}

		if (status != STATUS_SUCCESS)
		{
			if (Map->Heads)
			{
				ExFreePoolWithTag(Map->Heads, KSTL_TAG_MAP);
				Map->Heads = NULL;
			}
			if (Map->Locks)
			{
				ExFreePoolWithTag(Map->Locks, KSTL_TAG_MAP);
				Map->Locks = NULL;
			}
		}
	}
	return status;
}

/**
 * @details 맵의 모든 항목과 버킷 배열을 해제합니다.
 * @param[in,out] Map 해제할 맵
 * @warning 다른 곳에서 사용 중이면 호출 금지
 * @see KstlMapInit()
 * @author 이관호 (2026-11-08) 최초 작성
 */
VOID KstlMapUninit(_Inout_ KSTL_MAP* Map)
{
	KSTL_MAP_ENTRY* entry = NULL;

	if (Map && Map->bInitialized)
	{
		Map->bInitialized = FALSE;

		for (UINT32 i = 0; i < Map->BucketCount; i++)
		{
			while (!IsListEmpty(&Map->Heads[i]))
			{
				entry = CONTAINING_RECORD(RemoveHeadList(&Map->Heads[i]), KSTL_MAP_ENTRY, Link);
				ExFreeToLookasideListEx(&Map->Pool, entry);
			}
		}
		Map->Count = 0;

		ExDeleteLookasideListEx(&Map->Pool);
		ExFreePoolWithTag(Map->Heads, KSTL_TAG_MAP);
		ExFreePoolWithTag(Map->Locks, KSTL_TAG_MAP);
		Map->Heads = NULL;
		Map->Locks = NULL;
	}
}

/**
 * @details 키가 있으면 값을 덮어쓰고, 없으면 새로 넣습니다.
 * @param[in,out] Map 대상 맵
 * @param[in] Key 키 (KeySize만큼 복사)
 * @param[in] Value 값 (ValueSize만큼 복사, ValueSize가 0이면 NULL 가능)
 * @return NTSTATUS 성공 시 STATUS_SUCCESS
 * @see KstlMapGet(), KstlMapErase()
 * @author 이관호 (2026-11-08) 최초 작성
 */
NTSTATUS KstlMapSet(_Inout_ KSTL_MAP* Map, _In_ const VOID* Key, _In_opt_ const VOID* Value)
{
	NTSTATUS status = STATUS_INVALID_PARAMETER;
	KIRQL oldIrql = PASSIVE_LEVEL;
	UINT32 hash = 0;
	UINT32 bucket = 0;
	KSTL_MAP_ENTRY* found = NULL;
	KSTL_MAP_ENTRY* fresh = NULL;

	if (Map && Key && (Map->ValueSize == 0 || Value))
	{
		hash = Map->HashFn(Key, Map->KeySize);
		bucket = hash % Map->BucketCount;

		fresh = (KSTL_MAP_ENTRY*)ExAllocateFromLookasideListEx(&Map->Pool);
		if (fresh)
		{
			KeAcquireSpinLock(&Map->Locks[bucket], &oldIrql);
			found = MapFindLocked(Map, bucket, hash, Key);
			if (found)
			{
				if (Map->ValueSize)
				{
					RtlCopyMemory(MAP_ENTRY_VALUE(Map, found), Value, Map->ValueSize);
				}
			}
			else
			{
				fresh->Hash = hash;
				RtlCopyMemory(MAP_ENTRY_KEY(fresh), Key, Map->KeySize);
				if (Map->ValueSize)
				{
					RtlCopyMemory(MAP_ENTRY_VALUE(Map, fresh), Value, Map->ValueSize);
				}

				InsertHeadList(&Map->Heads[bucket], &fresh->Link);
				InterlockedIncrement(&Map->Count);
				fresh = NULL;
			}
			KeReleaseSpinLock(&Map->Locks[bucket], oldIrql);

			// 기존 키였으면 새 노드는 버림
			if (fresh)
			{
				ExFreeToLookasideListEx(&Map->Pool, fresh);
			}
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
 * @details 키로 값을 찾습니다.
 * @param[in] Map 대상 맵
 * @param[in] Key 찾을 키
 * @param[out] OutValue 값을 받을 버퍼 (NULL이면 존재 여부만 확인)
 * @return BOOLEAN 있으면 TRUE, 없으면 FALSE
 * @see KstlMapSet()
 * @author 이관호 (2026-11-08) 최초 작성
 */
_Success_(return) BOOLEAN KstlMapGet(_In_ KSTL_MAP* Map, _In_ const VOID* Key, _Out_opt_ PVOID OutValue)
{
	BOOLEAN bFound = FALSE;
	KIRQL oldIrql = PASSIVE_LEVEL;
	UINT32 hash = 0;
	UINT32 bucket = 0;
	KSTL_MAP_ENTRY* entry = NULL;

	if (Map && Key)
	{
		hash = Map->HashFn(Key, Map->KeySize);
		bucket = hash % Map->BucketCount;

		KeAcquireSpinLock(&Map->Locks[bucket], &oldIrql);
		entry = MapFindLocked(Map, bucket, hash, Key);
		if (entry)
		{
			bFound = TRUE;
			if (OutValue && Map->ValueSize)
			{
				RtlCopyMemory(OutValue, MAP_ENTRY_VALUE(Map, entry), Map->ValueSize);
			}
		}
		KeReleaseSpinLock(&Map->Locks[bucket], oldIrql);
	}
	return bFound;
}

/**
 * @details 키에 해당하는 항목을 지웁니다.
 * @param[in,out] Map 대상 맵
 * @param[in] Key 지울 키
 * @return BOOLEAN 지웠으면 TRUE, 키가 없으면 FALSE
 * @see KstlMapSet()
 * @author 이관호 (2026-11-08) 최초 작성
 */
BOOLEAN KstlMapErase(_Inout_ KSTL_MAP* Map, _In_ const VOID* Key)
{
	BOOLEAN bErased = FALSE;
	KIRQL oldIrql = PASSIVE_LEVEL;
	UINT32 hash = 0;
	UINT32 bucket = 0;
	KSTL_MAP_ENTRY* entry = NULL;

	if (Map && Key)
	{
		hash = Map->HashFn(Key, Map->KeySize);
		bucket = hash % Map->BucketCount;

		KeAcquireSpinLock(&Map->Locks[bucket], &oldIrql);
		entry = MapFindLocked(Map, bucket, hash, Key);
		if (entry)
		{
			RemoveEntryList(&entry->Link);
			InterlockedDecrement(&Map->Count);
		}
		KeReleaseSpinLock(&Map->Locks[bucket], oldIrql);

		if (entry)
		{
			ExFreeToLookasideListEx(&Map->Pool, entry);
			bErased = TRUE;
		}
	}
	return bErased;
}

/**
 * @details 맵의 모든 항목마다 Fn을 호출합니다.
 * @param[in] Map 대상 맵
 * @param[in] Fn 항목마다 호출할 함수
 * @param[in] Context Fn에 넘길 값
 * @warning 락 잡은 상태로 Fn 호출
 * @author 이관호 (2026-11-08) 최초 작성
 */
VOID KstlMapForEach(_In_ KSTL_MAP* Map, _In_ KSTL_MAP_FOREACH_FN Fn, _In_opt_ PVOID Context)
{
	KIRQL oldIrql = PASSIVE_LEVEL;
	PLIST_ENTRY listHead = NULL;
	PLIST_ENTRY listEntry = NULL;
	KSTL_MAP_ENTRY* entry = NULL;

	if (Map && Fn)
	{
		for (UINT32 i = 0; i < Map->BucketCount; i++)
		{
			listHead = &Map->Heads[i];

			KeAcquireSpinLock(&Map->Locks[i], &oldIrql);
			for (listEntry = listHead->Flink; listEntry != listHead; listEntry = listEntry->Flink)
			{
				entry = CONTAINING_RECORD(listEntry, KSTL_MAP_ENTRY, Link);
				Fn(MAP_ENTRY_KEY(entry), MAP_ENTRY_VALUE(Map, entry), Context);
			}
			KeReleaseSpinLock(&Map->Locks[i], oldIrql);
		}
	}
}

/**
 * @details 맵에 들어 있는 항목 개수를 돌려줍니다.
 * @param[in] Map 대상 맵
 * @return LONG 항목 개수
 * @warning 락 없이 읽음
 * @author 이관호 (2026-11-08) 최초 작성
 */
LONG KstlMapSize(_In_ KSTL_MAP* Map)
{
	LONG count = 0;

	if (Map)
	{
		count = Map->Count;
	}
	return count;
}

/**
 * @details 기본 해시 함수입니다.
 * @param[in] Key 키
 * @param[in] KeySize 키 크기 (바이트)
 * @return UINT32 해시값
 * @see KstlMapInit()
 * @author 이관호 (2026-11-08) 최초 작성
 */
static UINT32 MapDefaultHash(_In_ const VOID* Key, _In_ UINT32 KeySize)
{
	const UCHAR* bytes = (const UCHAR*)Key;
	UINT32 hash = 2166136261u;

	for (UINT32 i = 0; i < KeySize; i++)
	{
		hash ^= bytes[i];
		hash *= 16777619u;
	}
	return hash;
}

/**
 * @details 기본 키 비교 함수입니다.
 * @param[in] A 비교할 키
 * @param[in] B 비교할 키
 * @param[in] KeySize 키 크기 (바이트)
 * @return BOOLEAN 같으면 TRUE
 * @see KstlMapInit()
 * @author 이관호 (2026-11-08) 최초 작성
 */
static BOOLEAN MapDefaultEqual(_In_ const VOID* A, _In_ const VOID* B, _In_ UINT32 KeySize)
{
	return RtlCompareMemory(A, B, KeySize) == KeySize;
}

/**
 * @details 버킷에서 키에 해당하는 항목을 찾습니다.
 * @param[in] Map 대상 맵
 * @param[in] Bucket 버킷 번호
 * @param[in] Hash 키의 해시값
 * @param[in] Key 찾을 키
 * @return KSTL_MAP_ENTRY* 찾은 항목, 없으면 NULL
 * @warning 호출자가 해당 버킷의 스핀락을 잡고 있어야 합니다.
 * @author 이관호 (2026-11-08) 최초 작성
 */
static KSTL_MAP_ENTRY* MapFindLocked(_In_ KSTL_MAP* Map, _In_ UINT32 Bucket, _In_ UINT32 Hash, _In_ const VOID* Key)
{
	PLIST_ENTRY listHead = &Map->Heads[Bucket];
	PLIST_ENTRY listEntry = NULL;
	KSTL_MAP_ENTRY* entry = NULL;
	KSTL_MAP_ENTRY* found = NULL;

	for (listEntry = listHead->Flink; listEntry != listHead && !found; listEntry = listEntry->Flink)
	{
		entry = CONTAINING_RECORD(listEntry, KSTL_MAP_ENTRY, Link);
		if (entry->Hash == Hash && Map->EqualFn(MAP_ENTRY_KEY(entry), Key, Map->KeySize))
		{
			found = entry;
		}
	}
	return found;
}

#pragma once
#include "Event/GuardEvent.h"

// 이벤트 큐, 디스패처 스레드 생성
NTSTATUS EventDispatcherInit(_In_ PDRIVER_OBJECT DriverObject);
// 디스패처 스레드 종료, 큐 해제
NTSTATUS ReleaseEventDispatcher(_In_ VOID);
// 이벤트 큐에 추가
VOID SendEventToDispatcher(_In_ PAC_EVENT pac_event);

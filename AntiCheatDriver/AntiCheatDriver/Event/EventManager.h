#pragma once

// 이벤트 매니저 초기화
NTSTATUS EventManagerInit(_In_ PDRIVER_OBJECT DriverObject);
// 이벤트 매니저 해제
NTSTATUS ReleaseEventManager(_In_ VOID);

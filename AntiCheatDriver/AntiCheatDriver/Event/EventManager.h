#pragma once

NTSTATUS EventManagerInit(_In_ PDRIVER_OBJECT DriverObject);
NTSTATUS ReleaseEventManager(_In_ VOID);

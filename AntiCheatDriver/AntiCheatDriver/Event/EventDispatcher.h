#pragma once
#include "Event/GuardEvent.h"

NTSTATUS EventDispatcherInit(_In_ PDRIVER_OBJECT DriverObject);
NTSTATUS ReleaseEventDispatcher(_In_ VOID);
VOID SendEventToDispatcher(_In_ PAC_EVENT pac_event);

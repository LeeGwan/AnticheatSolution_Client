#include "pch.h"
#include "EventDispatcher.h"


NTSTATUS EventManagerInit(_In_ PDRIVER_OBJECT DriverObject)
{
	NTSTATUS status = STATUS_SUCCESS;
	status = EventDispatcherInit(DriverObject);

	return status;
}

NTSTATUS ReleaseEventManager(_In_ VOID)
{
	NTSTATUS status = STATUS_SUCCESS;

	status = ReleaseEventDispatcher();

	return status;
}
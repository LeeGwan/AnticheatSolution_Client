#include "pch.h"

static UNICODE_STRING g_DeviceName = RTL_CONSTANT_STRING(L"\\Device\\Flect");
static UNICODE_STRING g_SymbolicLinkName = RTL_CONSTANT_STRING(L"\\DosDevices\\Flect");
static BOOLEAN g_bSymbolicLinkCreated = FALSE;
static PDEVICE_OBJECT DeviceObject = NULL;

static NTSTATUS DeviceInit(_In_ PDRIVER_OBJECT DriverObject)
{
	NTSTATUS status;

	status = g_fpIoCreateDevice(DriverObject, 0, &g_DeviceName, FILE_DEVICE_UNKNOWN, FILE_DEVICE_SECURE_OPEN, FALSE, &DeviceObject);
	if (status == STATUS_SUCCESS)
	{
		status = g_fpIoCreateSymbolicLink(&g_SymbolicLinkName, &g_DeviceName);
		if (status == STATUS_SUCCESS)
		{
			g_bSymbolicLinkCreated = TRUE;
		}
		else
		{
			DBG_ERROR("%s, IoCreateSymbolicLink Failed(0x%08X) SymbolicLinkName(%wZ)", __FUNCTIONW__, status, &g_SymbolicLinkName);
		}
	}
	else
	{
		DBG_ERROR("%s, IoCreateDevice Failed(0x%08X) DeviceName(%wZ)", __FUNCTIONW__, status, &g_DeviceName);
	}
	return status;
}

static VOID DeviceUninit(_In_ PDRIVER_OBJECT DriverObject)
{
	if (g_bSymbolicLinkCreated)
	{
		g_fpIoDeleteSymbolicLink(&g_SymbolicLinkName);
		g_bSymbolicLinkCreated = FALSE;
	}

	if (DriverObject->DeviceObject)
	{
		g_fpIoDeleteDevice(DriverObject->DeviceObject);
	}
}

NTSTATUS InitializeDriver(_In_ PDRIVER_OBJECT DriverObject)
{
	NTSTATUS status;

	status = GetImportFunction();
	if (status == STATUS_SUCCESS)
	{
		if (GetOsVersion())
		{
			DBG_DEBUG("%s, GetOsVersion(%s)", __FUNCTIONW__, GetOsVersionName());

			status = DeviceInit(DriverObject);
			if (status == STATUS_SUCCESS)
			{
				status = GuardHandleInit();
				if (status == STATUS_SUCCESS)
				{
					status = GuardImageInit();
					if (status == STATUS_SUCCESS)
					{
						status = GuardNetInit(DeviceObject);
						if (status == STATUS_SUCCESS)
						{
							status = GuardProcessInit();
							if (status == STATUS_SUCCESS)
							{
								status = GuardThreadInit();
								if (status == STATUS_SUCCESS)
								{
									status = EventManagerInit(DriverObject);
								}
							}
						}
					}
				}
			}
		}
		else
		{
			DBG_ERROR("%s, Not Support This OS(%s)", __FUNCTIONW__, GetOsVersionName());
			status = STATUS_NOT_SUPPORTED;
		}
	}

	if (status != STATUS_SUCCESS)
	{
		UninitializeDriver(DriverObject);
	}
	return status;
}

VOID UninitializeDriver(_In_ PDRIVER_OBJECT DriverObject)
{
	GuardImageUninit();
	GuardHandleUninit();
	GuardNetUninit();
	GuardProcessUninit();
	GuardThreadUninit();
	ReleaseEventManager();
	DeviceUninit(DriverObject);
}

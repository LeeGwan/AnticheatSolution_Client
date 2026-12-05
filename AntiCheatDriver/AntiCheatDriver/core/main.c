#include "pch.h"

VOID DriverUnload(_In_ PDRIVER_OBJECT DriverObject);
NTSTATUS DeviceCreate(_In_ PDEVICE_OBJECT DeviceObject, _Inout_ PIRP Irp);
NTSTATUS DeviceClose(_In_ PDEVICE_OBJECT DeviceObject, _Inout_ PIRP Irp);
NTSTATUS DeviceControl(_In_ PDEVICE_OBJECT DeviceObject, _Inout_ PIRP Irp);

// 드라이버 진입점
NTSTATUS DriverEntry(_In_ PDRIVER_OBJECT DriverObject, _In_ PUNICODE_STRING RegistryPath)
{
	NTSTATUS status;
	// 디버그 로그 초기화
	status = DebugLogInit(DriverObject, RegistryPath);
	if (status == STATUS_SUCCESS)
	{
		status = InitializeDriver(DriverObject);
		if (status == STATUS_SUCCESS)
		{
			DriverObject->MajorFunction[IRP_MJ_CREATE] = DeviceCreate;
			DriverObject->MajorFunction[IRP_MJ_CLOSE] = DeviceClose;
			DriverObject->MajorFunction[IRP_MJ_DEVICE_CONTROL] = DeviceControl;
			DriverObject->DriverUnload = DriverUnload;
		}
		else
		{
			DBG_ERROR("%s, InitializeDriver status(0x%08X)", __FUNCTIONW__, status);
		}
	}
	else
	{
		ReleaseDebugLog();
		DbgPrint("%s, DebugLogInit status(0x%08X)", __FUNCTIONW__, status);
	}
	return status;
}

// 드라이버 언로드
VOID DriverUnload(_In_ PDRIVER_OBJECT DriverObject)
{
	UninitializeDriver(DriverObject);

	ReleaseDebugLog();
}

// 디바이스 열기
NTSTATUS DeviceCreate(_In_ PDEVICE_OBJECT DeviceObject, _Inout_ PIRP Irp)
{
	UNREFERENCED_PARAMETER(DeviceObject);
	// 권한 확인 필요
	// 왜냐하면 해당 프로세스 검증없이 모든걸 다하면 취약점이 발생하며 여기서 해당 우리프로세스가 맞는지 검증이 필요하다 해당 부분은 연구가 필요
	
	Irp->IoStatus.Status = STATUS_SUCCESS;
	Irp->IoStatus.Information = 0;
	IoCompleteRequest(Irp, IO_NO_INCREMENT);
	return STATUS_SUCCESS;
}

// 디바이스 닫기
NTSTATUS DeviceClose(_In_ PDEVICE_OBJECT DeviceObject, _Inout_ PIRP Irp)
{
	UNREFERENCED_PARAMETER(DeviceObject);

	Irp->IoStatus.Status = STATUS_SUCCESS;
	Irp->IoStatus.Information = 0;
	IoCompleteRequest(Irp, IO_NO_INCREMENT);
	return STATUS_SUCCESS;
}

// 디바이스 제어
NTSTATUS DeviceControl(_In_ PDEVICE_OBJECT DeviceObject, _Inout_ PIRP Irp)
{
	UNREFERENCED_PARAMETER(DeviceObject);

	Irp->IoStatus.Status = STATUS_INVALID_DEVICE_REQUEST;
	Irp->IoStatus.Information = 0;
	IoCompleteRequest(Irp, IO_NO_INCREMENT);
	return STATUS_INVALID_DEVICE_REQUEST;
}
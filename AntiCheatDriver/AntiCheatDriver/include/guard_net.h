#pragma once
NTSTATUS GuardNetInit(_In_ PDEVICE_OBJECT DeviceObject);	// 네트워크 콜백 초기화
VOID GuardNetUninit(VOID);									// 네트워크 콜백 종료

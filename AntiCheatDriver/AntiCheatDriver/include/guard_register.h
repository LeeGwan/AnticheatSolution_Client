#pragma once
NTSTATUS GuardRegisterInit(_In_ PDRIVER_OBJECT DriverObject);	// 레지스트리 콜백 초기화
VOID GuardRegisterUninit(VOID);									// 레지스트리 콜백 종료

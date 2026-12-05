#include "pch.h"

static UNICODE_STRING g_DeviceName = RTL_CONSTANT_STRING(L"\\Device\\Flect");			// 디바이스 이름
static UNICODE_STRING g_SymbolicLinkName = RTL_CONSTANT_STRING(L"\\DosDevices\\Flect");	// 심볼릭 링크 이름
static BOOLEAN g_bSymbolicLinkCreated = FALSE;	// 심볼릭 링크 생성 여부
static PDEVICE_OBJECT DeviceObject = NULL;		// 생성한 디바이스 객체 (WFP 등록에 사용)

/**
 * @details 디바이스와 심볼릭 링크를 만듭니다.
 * @param[in] DriverObject 드라이버 객체
 * @return NTSTATUS 성공 시 STATUS_SUCCESS
 * @see DeviceUninit()
 * @author 이관호 (2026-10-17) 최초 작성
 */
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

/**
 * @details 심볼릭 링크와 디바이스를 지웁니다.
 * @param[in] DriverObject 드라이버 객체
 * @see DeviceInit()
 * @author 이관호 (2026-10-17) 최초 작성
 */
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

/**
 * @details 드라이버를 초기화합니다. 하나라도 실패하면 전부 해제합니다.
 * @param[in] DriverObject 드라이버 객체
 * @return NTSTATUS 성공 시 STATUS_SUCCESS
 * @see UninitializeDriver()
 * @author 이관호 (2026-10-17) 최초 작성
 */
NTSTATUS InitializeDriver(_In_ PDRIVER_OBJECT DriverObject)
{
	NTSTATUS status;

	// 커널 API 함수 포인터 확보
	status = GetImportFunction();

	// OS 버전 확인 (지원하지 않는 OS면 실패 처리)
	if (status == STATUS_SUCCESS)
	{
		if (GetOsVersion())
		{
			DBG_DEBUG("%s, GetOsVersion(%s)", __FUNCTIONW__, GetOsVersionName());
		}
		else
		{
			DBG_ERROR("%s, Not Support This OS(%s)", __FUNCTIONW__, GetOsVersionName());
			status = STATUS_NOT_SUPPORTED;
		}
	}

	// 디바이스 객체 및 심볼릭 링크 생성
	if (status == STATUS_SUCCESS) status = DeviceInit(DriverObject);
	// 핸들 보호 
	if (status == STATUS_SUCCESS) status = GuardHandleInit();
	// 이미지 로드 감시
	if (status == STATUS_SUCCESS) status = GuardImageInit();
	// 네트워크 감시 (WFP 콜아웃)
	if (status == STATUS_SUCCESS) status = GuardNetInit(DeviceObject);
	// 프로세스 생성/종료 감시
	if (status == STATUS_SUCCESS) status = GuardProcessInit();
	// 스레드 생성/종료 감시
	if (status == STATUS_SUCCESS) status = GuardThreadInit();
	// 이벤트 매니저
	if (status == STATUS_SUCCESS) status = EventManagerInit(DriverObject);

	if (status != STATUS_SUCCESS)
	{
		UninitializeDriver(DriverObject);
	}
	return status;
}

/**
 * @details 초기화한 것을 모두 해제합니다.
 * @param[in] DriverObject 드라이버 객체
 * @see InitializeDriver()
 * @author 이관호 (2026-10-17) 최초 작성
 */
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

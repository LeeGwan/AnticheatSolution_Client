#include "pch.h"
#include "EventDispatcher.h"


/**
 * @details 이벤트 매니저를 초기화합니다. 이벤트 디스패처를 시작합니다.
 * @param[in] DriverObject 드라이버 객체 (디스패처 스레드 생성용)
 * @return NTSTATUS 성공 시 STATUS_SUCCESS
 * @see ReleaseEventManager(), EventDispatcherInit()
 * @author 이관호 (2026-10-17) 최초 작성
 */
NTSTATUS EventManagerInit(_In_ PDRIVER_OBJECT DriverObject)
{
	NTSTATUS status = STATUS_SUCCESS;
	status = EventDispatcherInit(DriverObject);

	return status;
}

/**
 * @details 이벤트 매니저를 해제합니다. 이벤트 디스패처를 종료합니다.
 * @return NTSTATUS 디스패처 스레드 종료 대기 결과
 * @see EventManagerInit(), ReleaseEventDispatcher()
 * @author 이관호 (2026-10-17) 최초 작성
 */
NTSTATUS ReleaseEventManager(_In_ VOID)
{
	NTSTATUS status = STATUS_SUCCESS;

	status = ReleaseEventDispatcher();

	return status;
}
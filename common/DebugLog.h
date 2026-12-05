#pragma once

// ============================================================
//  디버그 로그 (커널/유저 공용, _KERNEL_MODE로 분기)
//  로그 경로: {드라이버 또는 exe 폴더}\log\{DBG_MODULE_NAME}.log
//  [커널] DriverEntry에서 DebugLogInit 먼저 호출
//  [커널] 콜백 IRQL 문제로 출력/저장은 별도 로그 스레드에서 처리
// ============================================================

#ifndef DBG_MODULE_NAME
#define DBG_MODULE_NAME L"AntiCheatDriver.sys"   // 로그 파일명
#endif

// 로그 레벨 (임시값)
typedef enum _DBG_LEVEL {
    DBG_LEVEL_LOG = 0,
    DBG_LEVEL_WARN = 1,
    DBG_LEVEL_ERROR = 2,
    DBG_LEVEL_DEBUG = 3,
} DBG_LEVEL;

// 커널용
#ifdef _KERNEL_MODE
#ifdef __cplusplus
extern "C" {
#endif
    // 로그 초기화
    NTSTATUS DebugLogInit(_In_ PDRIVER_OBJECT DriverObject, _In_ PUNICODE_STRING RegistryPath);
    // 로그 종료
    void ReleaseDebugLog(_In_ VOID);
    // 로그 출력
    void ShowDebugLog(_In_ DBG_LEVEL level, _In_ const wchar_t* fmt, ...);
#ifdef __cplusplus
}
#endif
// 유저용
#else
void DebugLogInit();                                                    // 로그 초기화
void ReleaseDebugLog();                                                 // 로그 종료
void ShowDebugLog(_In_ DBG_LEVEL level, _In_ const wchar_t* fmt, ...);  // 로그 출력
#endif

// 레벨별 로그 매크로
#define DBG_LOG(fmt, ...)   ShowDebugLog(DBG_LEVEL_LOG,   L##fmt, ##__VA_ARGS__)
#define DBG_WARN(fmt, ...)  ShowDebugLog(DBG_LEVEL_WARN,  L##fmt, ##__VA_ARGS__)
#define DBG_DEBUG(fmt, ...) ShowDebugLog(DBG_LEVEL_DEBUG,  L##fmt, ##__VA_ARGS__)
#define DBG_ERROR(fmt, ...) ShowDebugLog(DBG_LEVEL_ERROR, L##fmt, ##__VA_ARGS__)
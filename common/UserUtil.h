#pragma once
#ifdef _KERNEL_MODE
#error "UserUtil.h is user-mode only"
#endif

// 유저모드 공용 유틸 (static 전용)
class CUserUtil
{
public:
    CUserUtil(VOID) = delete;

    static std::wstring GetCurrentProcessPath(VOID);                // 실행 파일 전체 경로
    static std::wstring GetCurrentProcessDir(VOID);                 // 실행 파일 폴더 경로
    static std::wstring GetLocalTimeStr(VOID);                      // 로컬 시간 문자열 (파일명용)
    static BOOL         CreateDir(IN const std::wstring& wstrDir);  // 폴더 생성
};

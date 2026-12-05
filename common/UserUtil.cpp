#include "pch.h"
#include <cwchar>

/**
 * @details 현재 실행 파일의 전체 경로를 구합니다.
 * @return std::wstring 실행 파일 경로, 실패 시 빈 문자열
 * @warning MAX_PATH를 넘는 경로는 실패로 처리합니다.
 * @see GetCurrentProcessDir()
 * @author 이관호 (2026-10-17) 최초 작성
 */
std::wstring CUserUtil::GetCurrentProcessPath(VOID)
{
    std::wstring wstrPath(MAX_PATH, L'\0');

    DWORD dwLen = GetModuleFileNameW(NULL, &wstrPath[0], static_cast<DWORD>(wstrPath.size()));
    // 0 = 실패, MAX_PATH 이상 = 경로 잘림
    if (0 == dwLen || dwLen >= wstrPath.size())
    {
        DBG_ERROR("GetCurrentProcessPath, GetModuleFileNameW failed len(%lu) lastErr(%lu)", dwLen, GetLastError());
        return std::wstring();
    }

    wstrPath.resize(dwLen);
    return wstrPath;
}

/**
 * @details 현재 실행 파일이 있는 폴더 경로를 구합니다.
 * @return std::wstring 폴더 경로 (끝에 '\' 없음), 실패 시 빈 문자열
 * @see GetCurrentProcessPath()
 * @author 이관호 (2026-10-17) 최초 작성
 */
std::wstring CUserUtil::GetCurrentProcessDir(VOID)
{
    std::wstring wstrPath = GetCurrentProcessPath();
    std::wstring::size_type nLastSlash = wstrPath.rfind(L'\\');
    if (std::wstring::npos == nLastSlash)
    {
        DBG_ERROR("GetCurrentProcessDir, no '\\' in path(%s)", wstrPath.c_str());
        return std::wstring();
    }
    // 마지막 '\' 앞까지 자름
    return wstrPath.substr(0, nLastSlash);
}

/**
 * @details 현재 로컬 시간을 문자열로 만듭니다.
 *          형식은 "YYYY-MM-DD HH_MM_SS"입니다.
 * @return std::wstring 시간 문자열
 * @warning 파일명에 쓰려고 ':' 대신 '_'를 씁니다.
 * @author 이관호 (2026-10-17) 최초 작성
 */
std::wstring CUserUtil::GetLocalTimeStr(VOID)
{
    SYSTEMTIME st;
    GetLocalTime(&st);

    wchar_t wszTime[64] = { 0 };
    swprintf_s(wszTime, _countof(wszTime), L"%04d-%02d-%02d %02d_%02d_%02d",
        st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    return wszTime;
}

/**
 * @details 폴더를 생성합니다.
 * @param[in] wstrDir 생성할 폴더 경로
 * @return BOOL 생성했거나 이미 있으면 TRUE, 실패 시 FALSE
 * @warning 상위 폴더가 없으면 실패합니다.
 * @author 이관호 (2026-10-17) 최초 작성
 */
BOOL CUserUtil::CreateDir(IN const std::wstring& wstrDir)
{
    if (CreateDirectoryW(wstrDir.c_str(), NULL))
    {
        return TRUE;
    }

    DWORD dwErr = GetLastError();
    if (ERROR_ALREADY_EXISTS == dwErr)
    {
        return TRUE;
    }

    DBG_ERROR("CreateDir, CreateDirectoryW failed path(%s) lastErr(%lu)", wstrDir.c_str(), dwErr);
    return FALSE;
}

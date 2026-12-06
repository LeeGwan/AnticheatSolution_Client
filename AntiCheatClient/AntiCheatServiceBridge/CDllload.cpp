#include "pch.h"
#include "CDllload.h"

#include <windows.h>
#include <string>

HMODULE CDllload::g_hModule = nullptr;
HANDLE  CDllload::g_hThread = nullptr;
PROCESS_INFORMATION CDllload::g_pi = {};

void CDllload::Init(HMODULE hModule)
{
    g_hModule = hModule;
    DisableThreadLibraryCalls(hModule);

    // DllMain 안에서 직접 CreateProcess 호출 금지 → 별도 스레드에서 실행
    g_hThread = CreateThread(nullptr, 0, LaunchThread, nullptr, 0, nullptr);
    //g_pi = {};
}

void CDllload::Shutdown()
{
    if (g_hThread) { CloseHandle(g_hThread);     g_hThread = nullptr; }
    if (g_pi.hThread) { CloseHandle(g_pi.hThread);  g_pi.hThread = nullptr; }
    if (g_pi.hProcess) { CloseHandle(g_pi.hProcess); g_pi.hProcess = nullptr; }
}

// DLL 자신이 있는 폴더 경로 구하기 (게임 exe의 작업 폴더와 무관하게 동작)
std::wstring CDllload::GetDllDirectory()
{

    wchar_t path[MAX_PATH] = {};
    GetModuleFileNameW(g_hModule, path, MAX_PATH);

    std::wstring dir(path);
    size_t pos = dir.find_last_of(L"\\/");
    return (pos == std::wstring::npos) ? L"" : dir.substr(0, pos);
}

bool CDllload::LaunchAntiCheatService()
{
    // 중복 실행 방지: 이미 서비스가 떠 있으면 다시 실행하지 않음
    HANDLE hMutex = OpenMutexW(SYNCHRONIZE, FALSE, L"Global\\AntiCheatService_Running");
    if (hMutex)
    {
        CloseHandle(hMutex);
        return true;
    }

    std::wstring dir = GetDllDirectory();
    std::wstring exePath = dir + L"\\AntiCheatService.exe";

    // 게임 프로세스 ID를 인자로 전달 (서비스가 보호 대상/스크린샷 캡처 대상을 알 수 있도록)
    std::wstring cmdLine = L"\"" + exePath + L"\" --pid " + std::to_wstring(GetCurrentProcessId());

    STARTUPINFOW si = { sizeof(si) };
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;               // 콘솔/창 숨김

    ZeroMemory(&g_pi, sizeof(g_pi));

    // lpCommandLine은 수정 가능한 버퍼여야 함 (CreateProcessW 요구사항)
    std::wstring cmdBuf = cmdLine;

    BOOL ok = CreateProcessW(
        exePath.c_str(),        // lpApplicationName
        &cmdBuf[0],             // lpCommandLine
        nullptr,                // 프로세스 보안 속성
        nullptr,                // 스레드 보안 속성
        FALSE,                  // 핸들 상속 안 함
        CREATE_NO_WINDOW | CREATE_NEW_PROCESS_GROUP,
        nullptr,                // 환경 변수 (부모 상속)
        dir.c_str(),            // 작업 디렉터리 = 서비스 exe 폴더
        &si,
        &g_pi);

    if (!ok)
    {
        wchar_t msg[128];
        swprintf_s(msg, L"[AntiCheatBridge] CreateProcess 실패, 에러코드: %lu\n", GetLastError());
        OutputDebugStringW(msg);
        return false;
    }

    OutputDebugStringW(L"[AntiCheatBridge] AntiCheatService.exe 실행 성공\n");
    return true;
}

DWORD WINAPI CDllload::LaunchThread(LPVOID)
{
    LaunchAntiCheatService();
    return 0;
}

//BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID reserved)
//{
//    switch (reason)
//    {
//    case DLL_PROCESS_ATTACH:
//        Init(hModule);
//        break;
//
//    case DLL_PROCESS_DETACH:
//        Shutdown();
//        break;
//    }
//    return TRUE;
//}
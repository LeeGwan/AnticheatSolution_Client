
#pragma once
class CDllload
{
public:
    static HMODULE g_hModule;
    static HANDLE  g_hThread;
    static PROCESS_INFORMATION g_pi;

    // DLL_PROCESS_ATTACH / DETACH에서 호출
    static void Init(HMODULE hModule);
    static void Shutdown();

private:
    static std::wstring GetDllDirectory();
    static bool LaunchAntiCheatService();
    static DWORD WINAPI LaunchThread(LPVOID);
};


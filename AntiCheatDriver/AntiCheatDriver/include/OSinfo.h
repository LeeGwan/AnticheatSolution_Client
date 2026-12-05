#pragma once
typedef enum _OS_VER
{
	OS_UNKNOWN = 0,
	WIN10,
	WIN11
}OS_VER;

#define BUILD_WIN11_MIN   22000	// Windows 11 최소 빌드
#define BUILD_WIN10_MIN   17763	// 지원하는 Windows 10 최소 빌드

OS_VER                   g_OSVersion;	// 현재 OS 버전

BOOLEAN GetOsVersion(VOID);		// OS 정보 가져옴
PCWSTR GetOsVersionName(VOID);	// 가져온 OS정보를 문자열로 변환
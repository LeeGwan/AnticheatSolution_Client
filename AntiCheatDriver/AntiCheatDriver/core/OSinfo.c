#include "pch.h"

OS_VER                   g_OSVersion = OS_UNKNOWN;	// 현재 OS 버전

/**
 * @details OS 버전을 확인해서 g_OSVersion에 저장합니다.
 * @return BOOLEAN 지원하는 OS(Windows 10/11)면 TRUE
 * @see GetOsVersionName()
 * @author 이관호 (2026-10-17) 최초 작성
 */
BOOLEAN GetOsVersion(VOID)
{
	ULONG Major;
	ULONG Minor;
	ULONG BuildNumber;
	BOOLEAN bReturn = FALSE;

	g_fpPsGetVersion(&Major, &Minor, &BuildNumber, NULL);
	if (Major == 10)
	{
		if (Minor == 0)
		{
			if (BuildNumber >= BUILD_WIN11_MIN)
			{
				g_OSVersion = WIN11;
				bReturn = TRUE;
			}
			else if (BuildNumber >= BUILD_WIN10_MIN)
			{
				g_OSVersion = WIN10;
				bReturn = TRUE;
			}
		}
	}
	return bReturn;
}

/**
 * @details 현재 OS 이름을 돌려줍니다.
 * @return PCWSTR OS 이름, 모르면 "Unknown"
 * @see GetOsVersion()
 * @author 이관호 (2026-10-17) 최초 작성
 */
PCWSTR GetOsVersionName(VOID)
{
	PCWSTR pwszName = L"Unknown";

	switch (g_OSVersion)
	{
		case WIN10:
		{
			pwszName = L"Windows 10";
			break;
		}
		case WIN11:
		{
			pwszName = L"Windows 11";
			break;
		}
		default:
		{
			break;
		}
	}
	return pwszName;
}

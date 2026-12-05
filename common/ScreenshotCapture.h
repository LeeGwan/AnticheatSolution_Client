#pragma once

#pragma comment(lib, "gdiplus.lib")

// 지정 PID 프로세스 창을 JPEG로 캡처
class CCapture
{
public:
	CCapture(VOID);
	~CCapture(VOID);
	CCapture(const CCapture&) = delete;
	CCapture& operator=(const CCapture&) = delete;

	BOOL InitCapture(IN DWORD dwPid, IN UINT uquality = 50);  // 캡처 준비 (GDI+, 인코더, 저장 폴더)
	BOOL CaptureProcess(VOID);                                // 창 캡처 후 JPEG 저장

private:
	Gdiplus::GdiplusStartupInput m_gdipInput;   // GDI+ 시작 옵션
	ULONG_PTR m_gdipToken = NULL;               // GDI+ 토큰 (종료 시 사용)
	DWORD m_dwPid = 0;                          // 캡처 대상 PID
	ULONG m_ulQuality = 0;                      // JPEG 화질 (0~100)
	BOOL m_bInitialized = FALSE;                // InitCapture 성공 여부
	std::wstring m_wstrCaptureSavePath;         // 저장 폴더 ({exe 폴더}\capture)
	CLSID m_clsid{};                            // JPEG 인코더 CLSID
	Gdiplus::EncoderParameters m_params{};      // 인코더 옵션 (화질)

	// 대상 PID의 메인 창 찾기
	HWND FindProcessWindow();
	// 형식별 인코더 CLSID 찾기
	BOOL GetEncoderClsid(IN const std::wstring& wstrEncoderName, CLSID* clsid);
};


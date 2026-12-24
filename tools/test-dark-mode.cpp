// After building Release x64, run from the repo root in an x64 Native Tools prompt:
// cl /MT /EHsc /DUNICODE /D_UNICODE /Isrc /Isrc\BaseClasses /Isrc\libmpeg2\include tools\test-dark-mode.cpp src\x64\Release\*.obj /link /LTCG /OPT:REF /libpath:src\x64\Release strmiids.lib uuid.lib ole32.lib user32.lib gdi32.lib advapi32.lib oleaut32.lib comdlg32.lib
#include "stdafx.h"
#include "Util.h"
#include <commctrl.h>
#include <uxtheme.h>

#pragma comment(lib, "comctl32.lib")

// SetWindowTheme() sends WM_THEMECHANGED back to the window it is called for, so a
// dialog that applies its theme on this message must not start over each time.
static CDialogDarkModeSupport DarkMode;
static int Depth = 0, MaxDepth = 0, Changes = 0, ControlChanges = 0;

static LRESULT CALLBACK ControlProc(
	HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam, UINT_PTR, DWORD_PTR)
{
	if (uMsg == WM_THEMECHANGED)
		ControlChanges++;
	return DefSubclassProc(hwnd, uMsg, wParam, lParam);
}

static INT_PTR CALLBACK DialogProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
	INT_PTR Result = FALSE;
	Depth++;
	if (uMsg == WM_THEMECHANGED) {
		Changes++;
		if (Depth > MaxDepth)
			MaxDepth = Depth;
	}
	// Give up before the stack overflows.
	if (Depth < 100 && !DarkMode.HandleMessage(hwnd, uMsg, wParam, lParam, &Result))
		Result = FALSE;
	Depth--;
	return Result;
}

static bool Check(const char *name)
{
	// The notification must not keep coming back through the message queue either.
	const DWORD start = GetTickCount();
	while (GetTickCount() - start < 300) {
		MSG msg;
		while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE))
			DispatchMessage(&msg);
		Sleep(10);
	}
	printf("%s: depth %d, dialog changes %d, control changes %d\n", name, MaxDepth, Changes, ControlChanges);
	const bool passed = MaxDepth < 10 && Changes < 10 && ControlChanges > 0;
	MaxDepth = Changes = ControlChanges = 0;
	return passed;
}

int main()
{
	setbuf(stdout, nullptr);
	if (!IsDarkThemeSupported()) {
		printf("Not supported on this system\n");
		return 0;
	}
	struct {
		DLGTEMPLATE dlg;
		WORD menu, windowClass, title;
	} dialog = {};
	dialog.dlg.style = WS_POPUP;
	dialog.dlg.cx = dialog.dlg.cy = 100;
	const HWND hDlg = CreateDialogIndirect(GetModuleHandle(nullptr), &dialog.dlg, nullptr, DialogProc);
	const HWND hEdit = CreateWindow(TEXT("EDIT"), TEXT(""), WS_CHILD, 0, 0, 50, 20, hDlg, nullptr, nullptr, nullptr);
	SetWindowSubclass(hEdit, ControlProc, 1, 0);

	DarkMode.Initialize(hDlg);
	const bool initialized = Check("Initialize");

	// A change made by the system still has to reach the controls.
	SendMessage(hDlg, WM_THEMECHANGED, 0, 0);
	const bool changed = Check("Theme changed");

	DestroyWindow(hDlg);
	return initialized && changed ? 0 : 1;
}

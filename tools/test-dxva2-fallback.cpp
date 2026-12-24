// After building Release x64, run from the repo root in an x64 Native Tools prompt:
// cl /MT /EHsc /DUNICODE /D_UNICODE /Isrc /Isrc\BaseClasses /Isrc\libmpeg2\include tools\test-dxva2-fallback.cpp src\x64\Release\*.obj /link /LTCG /OPT:REF /libpath:src\x64\Release strmiids.lib uuid.lib ole32.lib user32.lib gdi32.lib advapi32.lib oleaut32.lib comdlg32.lib
// Generate the input with python tools/test-resize.py first.
#include "test-dxva2.h"

int main()
{
	setbuf(stdout, nullptr);
	if (!OpenDevice())
		return 2;

	// Without a decoder the renderer has to get ordinary samples.
	fNoDecoder = true;
	const Result result = Play("No MPEG-2 decoder", "obj/test-resize.m2v", 512);

	return result.hr == S_OK && result.Mode == 0 && result.Small == 4 && result.Large == 4 && !result.Bad ? 0 : 1;
}

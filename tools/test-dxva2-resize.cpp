// After building Release x64, run from the repo root in an x64 Native Tools prompt:
// cl /MT /EHsc /DUNICODE /D_UNICODE /Isrc /Isrc\BaseClasses /Isrc\libmpeg2\include tools\test-dxva2-resize.cpp src\x64\Release\*.obj /link /LTCG /OPT:REF /libpath:src\x64\Release strmiids.lib uuid.lib ole32.lib user32.lib gdi32.lib advapi32.lib oleaut32.lib comdlg32.lib
// Generate the input with python tools/test-dxva2-resize.py first.
#include "test-dxva2.h"

int main()
{
	setbuf(stdout, nullptr);
	if (!OpenDevice())
		return 2;

	// 4 small, 8 large (2 GOPs) and 4 small pictures.
	bool passed = true;
	for (const char *path : {"obj/test-dxva2-resize-low-delay.m2v", "obj/test-dxva2-resize.m2v"}) {
		const Result result = Play(path, path, 512);
		passed &= result.hr == S_OK && result.Mode == TVTVIDEODEC_MODE_DXVA2
			&& result.Small == 8 && result.Large == 8 && !result.Bad && !result.Oversized;
	}

	// The software decoder can only start with the second large GOP.
	DecoderLimit = 1;
	const Result lost = Play("Decoder creation fails after resizing", "obj/test-dxva2-resize.m2v", 512);
	passed &= lost.hr == S_OK && lost.Small == 8 && lost.Large == 4 && !lost.Bad && lost.Decoders == 1;

	// It keeps using the surfaces, which have to grow as well.
	DecoderLimit = 0;
	const Result software = Play("Decoder creation fails", "obj/test-dxva2-resize.m2v", 512);
	passed &= software.hr == S_OK && software.Small == 8 && software.Large == 8 && !software.Bad;

	return passed ? 0 : 1;
}

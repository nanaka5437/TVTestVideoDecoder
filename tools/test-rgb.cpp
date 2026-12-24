// After building Release x64, run from the repo root in an x64 Native Tools prompt:
// cl /MT /EHsc /DUNICODE /D_UNICODE /Isrc /Isrc\BaseClasses /Isrc\libmpeg2\include tools\test-rgb.cpp src\x64\Release\*.obj /link /LTCG /OPT:REF /libpath:src\x64\Release strmiids.lib uuid.lib ole32.lib user32.lib gdi32.lib advapi32.lib oleaut32.lib comdlg32.lib
#include "stdafx.h"
#include "PixelFormatConvert.h"
#include "Acceleration.h"
#include <cassert>

int main()
{
	alignas(32) BYTE y[64] = {}, u[32] = {}, v[32] = {}, rgb[160];
	memset(u, 128, sizeof(u));
	memset(v, 128, sizeof(v));
	YUVToRGBConvertParameters params;
	YUVToRGBConvertTable table;
	SetupYUVToRGBConvertParametersMPEG2(&params, 1);
	SetupYUVToRGBConvertTable(&table, &params);
	printf("SSSE3 %d\n", IsSSSE3Enabled());
	for (int width = 42; width >= 2; width -= 2) {
		memset(rgb, 0xaa, sizeof(rgb));
		assert(PixelCopyI422ToRGB(width, 1, rgb, 3, 128, y, u, v, 64, 32, params, table));
		for (int i = 0; i < sizeof(rgb); ++i) {
			if (rgb[i] != (i < width * 3 ? 0 : 0xaa)) {
				printf("Unexpected byte %d for width %d\n", i, width);
				return 1;
			}
		}
	}
}

// After building Release x64, run from the repo root in an x64 Native Tools prompt:
// cl /MT /EHsc /DUNICODE /D_UNICODE /Isrc /Isrc\BaseClasses /Isrc\libmpeg2\include tools\test-bob.cpp src\x64\Release\*.obj /link /LTCG /OPT:REF /libpath:src\x64\Release strmiids.lib uuid.lib ole32.lib user32.lib gdi32.lib advapi32.lib oleaut32.lib comdlg32.lib
#include "stdafx.h"
#include "Deinterlace.h"
#include <cassert>

int main()
{
	const GUID formats[] = {MEDIASUBTYPE_I420, MEDIASUBTYPE_NV12};
	for (const auto &format : formats) {
		CFrameBuffer src, dst;
		assert(src.Allocate(32, 8, format) && dst.Allocate(32, 8, format));
		for (int y = 0; y < 8; y++)
			memset(src.m_Buffer[0] + src.m_PitchY * y, y % 2 ? 235 : 16, 32);
		CDeinterlacer_Bob bob;
		for (int field = 0; field < 2; field++) {
			assert(bob.GetFrame(&dst, &src, field == 0, field) == CDeinterlacer::FRAME_OK);
			for (int y = 0; y < 8; y++) {
				if (dst.m_Buffer[0][y * dst.m_PitchY] != (field ? 235 : 16)) {
					printf("Field %d, row %d got %d\n", field, y, dst.m_Buffer[0][y * dst.m_PitchY]);
					return 1;
				}
			}
		}
	}
}

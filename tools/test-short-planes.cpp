// After building Release x64, run from the repo root in an x64 Native Tools prompt:
// cl /MT /EHsc /DUNICODE /D_UNICODE /Isrc /Isrc\BaseClasses /Isrc\libmpeg2\include tools\test-short-planes.cpp src\x64\Release\*.obj /link /LTCG /OPT:REF /libpath:src\x64\Release strmiids.lib uuid.lib ole32.lib user32.lib gdi32.lib advapi32.lib oleaut32.lib comdlg32.lib
#include "stdafx.h"
#include "Deinterlace_Yadif.h"
#include <cassert>
#include <initializer_list>

int main()
{
	alignas(32) BYTE src[64] = {42}, dst[64] = {};
	for (auto method : {DeinterlaceBob, DeinterlaceELA}) {
		dst[32] = 99;
		method(32, 1, dst, 32, src, 32, false);
		if (dst[0] != 42 || dst[32] != 99) {
			printf("Single row %d, guard %d\n", dst[0], dst[32]);
			return 1;
		}
	}
	DeinterlaceBlend(32, 1, dst, 32, src, 32);
	assert(dst[0] == 42 && dst[32] == 99);
	for (int height : {2, 4}) {
		CFrameBuffer in, out;
		assert(in.Allocate(32, height) && out.Allocate(32, height));
		memset(in.m_Buffer[0], 16, height * in.m_PitchY);
		for (int i = 1; i <= 2; i++) {
			for (int row = 0; row < height / 2; row++)
				memset(in.m_Buffer[i] + row * in.m_PitchC, 40 + row, in.m_PitchC);
		}
		in.m_Flags = FRAME_FLAG_TOP_FIELD_FIRST;
		CDeinterlacer_Yadif yadif(true);
		yadif.GetFrame(&out, &in, true, 0);
		yadif.GetFrame(&out, &in, true, 0);
		for (int field = 0; field < 2; field++) {
			assert(yadif.GetFrame(&out, &in, !field, field) == CDeinterlacer::FRAME_OK);
			for (int row = 0; row < height / 2; row++)
				assert(out.m_Buffer[1][row * out.m_PitchC] == 40 + (height == 4 ? field : 0));
		}
	}
}

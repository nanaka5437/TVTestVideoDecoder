// After building Release x64, run from the repo root in an x64 Native Tools prompt:
// cl /MT /EHsc /DUNICODE /D_UNICODE /Isrc /Isrc\BaseClasses /Isrc\libmpeg2\include tools\test-resize.cpp src\x64\Release\*.obj /link /LTCG /OPT:REF /libpath:src\x64\Release strmiids.lib uuid.lib ole32.lib user32.lib gdi32.lib advapi32.lib oleaut32.lib comdlg32.lib
// Generate the input with python tools/test-resize.py first.
#include "stdafx.h"
#include "TVTestVideoDecoder.h"
#include "Mpeg2DecoderD3D11.h"
#include <cassert>
#include <fstream>
#include <vector>

int main()
{
	std::ifstream file("obj/test-resize.m2v", std::ios::binary);
	std::vector<BYTE> bytes((std::istreambuf_iterator<char>(file)), {});
	assert(!bytes.empty());
	HRESULT hr = S_OK;
	CTVTestVideoDecoder filter(nullptr, &hr, true);
	CMpeg2DecoderD3D11 decoder;
	decoder.SetFrameQueueSize(0);
	hr = decoder.CreateDevice(&filter);
	printf("Device %lx\n", hr);
	if (FAILED(hr) || !decoder.Open())
		return 2;
	decoder.PutBuffer(bytes.data(), bytes.size());
	int firstCount = 0, secondCount = 0;
	for (;;) {
		const auto state = decoder.Parse();
		if (state == STATE_BUFFER)
			break;
		if (state == STATE_SEQUENCE && !decoder.IsDecoderCreated())
			assert(SUCCEEDED(decoder.CreateDecoder()));
		if (state == STATE_PICTURE)
			decoder.Skip(false);
		if (state == STATE_SLICE) {
			CFrameBuffer frame;
			hr = decoder.DecodeFrame(&frame);
			printf("Decode %lx width %d\n", hr, frame.m_Width);
			if (hr == S_OK && frame.m_Buffer[0]) {
				firstCount += frame.m_Width == 320 && frame.m_Buffer[0][0] == 32;
				secondCount += frame.m_Width == 640 && frame.m_Buffer[0][0] == 200;
				decoder.UnlockFrame(&frame);
			}
		}
	}
	printf("Frames %d + %d\n", firstCount, secondCount);
	return firstCount == 4 && secondCount == 4 ? 0 : 1;
}

// After building Release x64, run from the repo root in an x64 Native Tools prompt:
// cl /MT /EHsc /DUNICODE /D_UNICODE /Isrc /Isrc\BaseClasses /Isrc\libmpeg2\include tools\test-matrix.cpp src\x64\Release\*.obj /link /LTCG /OPT:REF /libpath:src\x64\Release strmiids.lib uuid.lib ole32.lib user32.lib gdi32.lib advapi32.lib oleaut32.lib comdlg32.lib
#include "stdafx.h"
#include "VideoFrameDecoder.h"
#include <cassert>

class Capture : public CUnknown, public ITVTestVideoDecoderFrameCapture
{
public:
	Capture() : CUnknown(L"Capture", nullptr) {}
	DECLARE_IUNKNOWN
	int pixel = -1;
	STDMETHODIMP OnFrame(const TVTVIDEODEC_FrameInfo *frame) override
	{
		assert(frame->ColorDescription.MatrixCoefficients == 255);
		pixel = frame->Buffer[0][0];
		return S_OK;
	}
};

int main()
{
	// Synthetic MPEG-2 elementary stream generated with PyAV.
	const BYTE bytes[] = {
		0x00, 0x00, 0x01, 0xb3, 0x01, 0x00, 0x10, 0x13, 0xff, 0xff, 0xe0, 0x18,
		0x00, 0x00, 0x01, 0xb5, 0x14, 0x8a, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00,
		0x01, 0xb5, 0x2b, 0x01, 0x01, 0xff, 0x00, 0x42, 0x00, 0x80, 0x00, 0x00,
		0x01, 0xb8, 0x00, 0x08, 0x00, 0x40, 0x00, 0x00, 0x01, 0x00, 0x00, 0x0f,
		0xff, 0xf8, 0x00, 0x00, 0x01, 0xb5, 0x8f, 0xff, 0xf3, 0x41, 0x80, 0x00,
		0x00, 0x01, 0x01, 0x13, 0xf8, 0xfd, 0x29, 0x48, 0x88, 0x00, 0x00, 0x01,
		0xb7,
	};
	HRESULT hr = S_OK;
	alignas(CTVTestVideoFrameDecoder) BYTE storage[sizeof(CTVTestVideoFrameDecoder)] = {};
	auto &decoder = *new (storage) CTVTestVideoFrameDecoder(nullptr, &hr);
	auto *capture = new Capture;
	assert(decoder.SetFrameCapture(capture, MEDIASUBTYPE_RGB24) == S_OK);
	assert(decoder.Open(MEDIASUBTYPE_MPEG2_VIDEO) == S_OK);
	assert(decoder.InputStream(bytes, sizeof(bytes)) == S_OK);
	printf("Blue channel %d\n", capture->pixel);
	const bool ok = capture->pixel == 18;
	decoder.~CTVTestVideoFrameDecoder();
	return ok ? 0 : 1;
}

// After building Release x64, run from the repo root in an x64 Native Tools prompt:
// cl /MT /EHsc /DUNICODE /D_UNICODE /Isrc /Isrc\BaseClasses /Isrc\libmpeg2\include tools\test-reconnect.cpp src\x64\Release\*.obj /link /LTCG /OPT:REF /libpath:src\x64\Release strmiids.lib uuid.lib ole32.lib user32.lib gdi32.lib advapi32.lib oleaut32.lib comdlg32.lib
#include "stdafx.h"
#include "TVTestVideoDecoder.h"
#include <cassert>

class Sink : public CBaseInputPin
{
public:
	Sink(CBaseFilter *filter, CCritSec *lock, HRESULT *hr)
		: CBaseInputPin(L"Sink", filter, lock, hr, L"In") {}
	int attempts = 0;
	HRESULT CheckMediaType(const CMediaType *) override { return S_OK; }
	STDMETHODIMP ReceiveConnection(IPin *, const AM_MEDIA_TYPE *) override
	{
		++attempts;
		return VFW_E_TYPE_NOT_ACCEPTED;
	}
};

class Output : public CBaseVideoOutputPin
{
public:
	Output(CBaseVideoFilter *filter, HRESULT *hr)
		: CBaseVideoOutputPin(L"Output", filter, hr, L"Out") {}
	void SetPeer(IPin *peer) { m_Connected = peer; }
};

class Filter : public CTVTestVideoDecoder
{
public:
	Filter(HRESULT *hr) : CTVTestVideoDecoder(nullptr, hr, true) {}
	bool Test()
	{
		HRESULT hr = S_OK;
		Sink sink(this, &m_csReceive, &hr);
		auto *out = new Output(this, &hr);
		delete m_pOutput;
		m_pOutput = out;
		out->SetPeer(&sink);
		CMediaType &mt = out->CurrentMediaType();
		mt.SetType(&MEDIATYPE_Video);
		mt.SetSubtype(&MEDIASUBTYPE_NV12);
		mt.SetFormatType(&FORMAT_VideoInfo);
		VIDEOINFOHEADER vi = {};
		vi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
		vi.bmiHeader.biWidth = 320;
		vi.bmiHeader.biHeight = 240;
		vi.bmiHeader.biBitCount = 12;
		vi.bmiHeader.biCompression = MEDIASUBTYPE_NV12.Data1;
		mt.SetFormat((BYTE*)&vi, sizeof(vi));
		m_Dimensions = m_OutDimensions = m_MediaDimensions = {320, 240, 4, 3};
		const CMediaType original(mt);
		const auto dimensions = m_Dimensions;
		const HRESULT first = ReconnectOutput(640, 480, 4, 3);
		const HRESULT second = ReconnectOutput(640, 480, 4, 3);
		printf("Results %lx %lx attempts %d\n", first, second, sink.attempts);
		const bool sizeRejected = first == VFW_E_TYPE_NOT_ACCEPTED && second == first && sink.attempts == 2
			&& mt == original && m_Dimensions == dimensions && m_OutDimensions == dimensions
			&& m_MediaDimensions == dimensions;

		// Changes that keep the frame size continue in the connected format,
		// and each one is negotiated only once.
		const HRESULT rate = ReconnectOutput(320, 240, 4, 3, true, false, 400000);
		const HRESULT rateAgain = ReconnectOutput(320, 240, 4, 3, true, false, 400000);
		const int rateAttempts = sink.attempts;
		const HRESULT aspect = ReconnectOutput(320, 240, 16, 9, true, false, 400000);
		const HRESULT aspectAgain = ReconnectOutput(320, 240, 16, 9, true, false, 400000);
		const int aspectAttempts = sink.attempts;
		const HRESULT resize = ReconnectOutput(640, 480, 16, 9, true, false, 400000);
		printf("Rate %lx %lx attempts %d, aspect %lx %lx attempts %d, resize %lx\n",
			   rate, rateAgain, rateAttempts, aspect, aspectAgain, aspectAttempts, resize);
		out->SetPeer(nullptr);
		return sizeRejected
			&& rate == S_FALSE && rateAgain == S_FALSE && rateAttempts == 3
			&& aspect == S_FALSE && aspectAgain == S_FALSE && aspectAttempts == 4
			&& resize == VFW_E_TYPE_NOT_ACCEPTED
			&& mt == original && m_Dimensions == dimensions && m_OutDimensions == dimensions;
	}
};

int main()
{
	HRESULT hr = S_OK;
	auto *filter = new Filter(&hr);
	filter->AddRef();
	const bool passed = filter->Test();
	filter->Release();
	return passed ? 0 : 1;
}

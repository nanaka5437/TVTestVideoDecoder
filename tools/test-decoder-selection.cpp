// After building Release x64, run from the repo root in an x64 Native Tools prompt:
// cl /MT /EHsc /DUNICODE /D_UNICODE /Isrc /Isrc\BaseClasses /Isrc\libmpeg2\include tools\test-decoder-selection.cpp src\x64\Release\*.obj /link /LTCG /OPT:REF /libpath:src\x64\Release strmiids.lib uuid.lib ole32.lib user32.lib gdi32.lib advapi32.lib oleaut32.lib comdlg32.lib
// Generate the input with python tools/test-startup.py first.
#include "stdafx.h"
#include "TVTestVideoDecoder.h"
#include <cassert>
#include <fstream>
#include <vector>

class Sink : public CBaseInputPin
{
public:
	Sink(CBaseFilter *filter, CCritSec *lock, HRESULT *hr)
		: CBaseInputPin(L"Sink", filter, lock, hr, L"In") {}
	int frames = 0;
	STDMETHODIMP Receive(IMediaSample *sample) override
	{
		BYTE *data;
		assert(sample->GetPointer(&data) == S_OK && data[0] == 32);
		frames++;
		return S_OK;
	}
	HRESULT CheckMediaType(const CMediaType *) override { return S_OK; }
	STDMETHODIMP ReceiveConnection(IPin *, const AM_MEDIA_TYPE *) override
	{
		return S_OK;
	}
};

class Output : public CBaseVideoOutputPin
{
public:
	Output(CBaseVideoFilter *filter, HRESULT *hr)
		: CBaseVideoOutputPin(L"Output", filter, hr, L"Out") {}
	void SetPeer(Sink *peer, IMemAllocator *allocator)
	{
		m_Connected = peer;
		m_pInputPin = peer;
		m_pAllocator = allocator;
	}
};

class Filter : public CTVTestVideoDecoder
{
public:
	Filter(HRESULT *hr) : CTVTestVideoDecoder(nullptr, hr, true) {}

	int Play(Sink &sink, std::vector<BYTE> &bytes, DWORD *mode)
	{
		HRESULT hr = S_OK;
		assert(SUCCEEDED(StartStreaming()));
		TVTVIDEODEC_Statistics stats = {};
		stats.Mask = TVTVIDEODEC_STAT_MODE;
		assert(SUCCEEDED(GetStatistics(&stats)));
		*mode = stats.Mode;
		CMemAllocator allocator(L"Input", nullptr, &hr);
		CMediaSample sample(L"Input", &allocator, &hr, bytes.data(), (LONG)bytes.size());
		REFERENCE_TIME start = 0, stop = 400000;
		sample.SetTime(&start, &stop);
		sink.frames = 0;
		hr = Receive(&sample);
		StopStreaming();
		return SUCCEEDED(hr) ? sink.frames : -1;
	}

	bool Test(bool fEnableDXVA2)
	{
		HRESULT hr = S_OK;
		Sink sink(this, &m_csReceive, &hr);
		auto *out = new Output(this, &hr);
		delete m_pOutput;
		m_pOutput = out;
		auto *output = new CMemAllocator(L"Output", nullptr, &hr);
		output->AddRef();
		ALLOCATOR_PROPERTIES request = {2, 320 * 240 * 3 / 2, 32, 0}, actual;
		assert(output->SetProperties(&request, &actual) == S_OK);
		assert(output->Commit() == S_OK);
		out->SetPeer(&sink, output);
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
		std::ifstream file("obj/test-startup.m2v", std::ios::binary);
		std::vector<BYTE> bytes((std::istreambuf_iterator<char>(file)), {});
		assert(!bytes.empty());

		// This sink offers no DXVA2 device, so D3D11 has to take over.
		SetEnableDXVA2(fEnableDXVA2);
		SetEnableD3D11(TRUE);
		SetNumQueueFrames(2);
		assert(SUCCEEDED(CompleteConnect(PINDIR_OUTPUT, &sink)));
		DWORD mode;
		const int first = Play(sink, bytes, &mode);
		printf("DXVA2 %d: mode %lu, %d frames\n", fEnableDXVA2, mode, first);
		bool passed = first == 4 && mode == TVTVIDEODEC_MODE_D3D11;

		// Reconnecting only the input discards the decoder.
		assert(SUCCEEDED(BreakConnect(PINDIR_INPUT)));
		const int second = Play(sink, bytes, &mode);
		printf("Input reconnected: mode %lu, %d frames\n", mode, second);
		passed &= second == 4 && mode == TVTVIDEODEC_MODE_D3D11;

		// Frames for DXVA2 surfaces have to come from the software decoder.
		m_fDXVAOutput = true;
		assert(SUCCEEDED(BreakConnect(PINDIR_INPUT)));
		assert(SUCCEEDED(StartStreaming()));
		TVTVIDEODEC_Statistics stats = {};
		stats.Mask = TVTVIDEODEC_STAT_MODE;
		assert(SUCCEEDED(GetStatistics(&stats)));
		printf("DXVA2 surfaces: mode %lu\n", stats.Mode);
		passed &= !(stats.Mode & TVTVIDEODEC_MODE_D3D11);
		StopStreaming();
		m_fDXVAOutput = false;

		out->SetPeer(nullptr, nullptr);
		output->Decommit();
		output->Release();
		return passed;
	}
};

int main()
{
	setbuf(stdout, nullptr);
	bool passed = true;
	for (const bool fEnableDXVA2 : {true, false}) {
		HRESULT hr = S_OK;
		auto *filter = new Filter(&hr);
		filter->AddRef();
		passed &= filter->Test(fEnableDXVA2);
		filter->Release();
	}
	return passed ? 0 : 1;
}

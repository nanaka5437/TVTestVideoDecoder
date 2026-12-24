// After building Release x64, run from the repo root in an x64 Native Tools prompt:
// cl /MT /EHsc /DUNICODE /D_UNICODE /Isrc /Isrc\BaseClasses /Isrc\libmpeg2\include tools\test-sequence-end.cpp src\x64\Release\*.obj /link /LTCG /OPT:REF /libpath:src\x64\Release strmiids.lib uuid.lib ole32.lib user32.lib gdi32.lib advapi32.lib oleaut32.lib comdlg32.lib
// Generate the input with python tools/test-sequence-end.py first.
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
	int frames = 0; // of the first sequence
	STDMETHODIMP Receive(IMediaSample *sample) override
	{
		BYTE *data;
		assert(sample->GetPointer(&data) == S_OK);
		frames += data[0] == 32;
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
	bool Test()
	{
		HRESULT hr = S_OK;
		Sink sink(this, &m_csReceive, &hr);
		auto *out = new Output(this, &hr);
		delete m_pOutput;
		m_pOutput = out;
		auto *output = new CMemAllocator(L"Output", nullptr, &hr);
		output->AddRef();
		ALLOCATOR_PROPERTIES request = {2, 640 * 480 * 3 / 2, 32, 0}, actual;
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
		SetEnableDXVA2(FALSE);
		SetEnableD3D11(TRUE);
		SetNumQueueFrames(2);
		assert(SUCCEEDED(CompleteConnect(PINDIR_OUTPUT, &sink)));
		assert(SUCCEEDED(StartStreaming()));
		TVTVIDEODEC_Statistics stats = {};
		stats.Mask = TVTVIDEODEC_STAT_MODE;
		assert(SUCCEEDED(GetStatistics(&stats)) && stats.Mode == TVTVIDEODEC_MODE_D3D11);
		std::ifstream file("obj/test-sequence-end.m2v", std::ios::binary);
		std::vector<BYTE> bytes((std::istreambuf_iterator<char>(file)), {});
		assert(!bytes.empty());
		CMemAllocator allocator(L"Input", nullptr, &hr);
		CMediaSample sample(L"Input", &allocator, &hr, bytes.data(), (LONG)bytes.size());
		REFERENCE_TIME start = 0, stop = 400000;
		sample.SetTime(&start, &stop);
		hr = Receive(&sample);
		printf("Result %lx frames %d\n", hr, sink.frames);
		out->SetPeer(nullptr, nullptr);
		output->Decommit();
		output->Release();
		StopStreaming();
		return sink.frames == 4 && hr == S_OK;
	}
};

int main()
{
	setbuf(stdout, nullptr);
	HRESULT hr = S_OK;
	auto *filter = new Filter(&hr);
	filter->AddRef();
	const bool passed = filter->Test();
	filter->Release();
	return passed ? 0 : 1;
}

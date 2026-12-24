// After building Release x64, run from the repo root in an x64 Native Tools prompt:
// cl /MT /EHsc /DUNICODE /D_UNICODE /Isrc /Isrc\BaseClasses /Isrc\libmpeg2\include tools\test-flush.cpp src\x64\Release\*.obj /link /LTCG /OPT:REF /libpath:src\x64\Release strmiids.lib uuid.lib ole32.lib user32.lib gdi32.lib advapi32.lib oleaut32.lib comdlg32.lib
// Generate the input with python tools/test-startup.py first.
#include "stdafx.h"
#include "TVTestVideoDecoder.h"
#include <atomic>
#include <cassert>
#include <fstream>
#include <thread>
#include <vector>

// A paused renderer holds the first frame until the graph is flushed.
class Sink : public CBaseInputPin
{
public:
	Sink(CBaseFilter *filter, CCritSec *lock, HRESULT *hr)
		: CBaseInputPin(L"Sink", filter, lock, hr, L"In") {}
	CAMEvent holding{TRUE}, flushing{TRUE};
	std::atomic<int> before{0}, during{0}, after{0};
	std::atomic<bool> flushed{false};
	STDMETHODIMP Receive(IMediaSample *) override
	{
		if (flushed) {
			after++;
			return S_OK;
		}
		if (flushing.Check()) {
			during++;
			return S_FALSE;
		}
		before++;
		holding.Set();
		flushing.Wait();
		Sleep(200);
		return S_FALSE;
	}
	STDMETHODIMP BeginFlush() override
	{
		flushing.Set();
		return S_OK;
	}
	STDMETHODIMP EndFlush() override
	{
		flushed = true;
		return S_OK;
	}
	HRESULT CheckMediaType(const CMediaType *) override { return S_OK; }
	STDMETHODIMP ReceiveConnection(IPin *, const AM_MEDIA_TYPE *) override { return S_OK; }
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
		CCritSec lock;
		Sink sink(this, &lock, &hr);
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
		SetEnableDXVA2(FALSE);
		SetEnableD3D11(FALSE);
		SetNumThreads(1);
		assert(SUCCEEDED(CompleteConnect(PINDIR_OUTPUT, &sink)));
		assert(SUCCEEDED(StartStreaming()));
		std::ifstream file("obj/test-startup.m2v", std::ios::binary);
		std::vector<BYTE> bytes((std::istreambuf_iterator<char>(file)), {});
		assert(!bytes.empty());

		std::thread streaming([&] {
			HRESULT hrSample = S_OK;
			CMemAllocator allocator(L"Input", nullptr, &hrSample);
			CMediaSample sample(L"Input", &allocator, &hrSample, bytes.data(), (LONG)bytes.size());
			REFERENCE_TIME start = 0, stop = 400000;
			sample.SetTime(&start, &stop);
			Receive(&sample);
		});
		sink.holding.Wait();
		BeginFlush();
		EndFlush();
		streaming.join();

		// Everything received before the flush has to be gone when it ends.
		printf("Frames: %d held, %d refused, %d delivered after the flush\n",
			   sink.before.load(), sink.during.load(), sink.after.load());
		out->SetPeer(nullptr, nullptr);
		output->Decommit();
		output->Release();
		StopStreaming();
		return sink.before == 1 && sink.during == 3 && sink.after == 0;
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

// Shared by the test-dxva2-*.cpp tests: connects the filter to a source and to a
// renderer with a DXVA2 device, and checks the pictures that reach the renderer.
#pragma once

#include "stdafx.h"
#include "TVTestVideoDecoder.h"
#include <cassert>
#include <climits>
#include <fstream>
#include <thread>
#include <vector>
#include <d3d9.h>
#include <dxva2api.h>
#include <dxva.h>

#pragma comment(lib, "d3d9.lib")
#pragma comment(lib, "dxva2.lib")

// Reduces the capabilities of the device.
static bool fNoDecoder = false;
static int DecoderLimit = INT_MAX;

static int DecoderCount, OversizedCount;
static UINT DecoderWidth, DecoderHeight;
static IDirect3DDeviceManager9 *pDeviceManager;

// The driver can only be simulated by patching the virtual tables, which are
// shared by all services and decoders of the process.
static HRESULT (STDMETHODCALLTYPE *GetGuidsOrig)(IDirectXVideoDecoderService *, UINT *, GUID **);
static HRESULT (STDMETHODCALLTYPE *CreateDecoderOrig)(
	IDirectXVideoDecoderService *, REFGUID, const DXVA2_VideoDesc *, const DXVA2_ConfigPictureDecode *,
	IDirect3DSurface9 **, UINT, IDirectXVideoDecoder **);
static HRESULT (STDMETHODCALLTYPE *GetBufferOrig)(IDirectXVideoDecoder *, UINT, void **, UINT *);
static HRESULT (STDMETHODCALLTYPE *ReleaseBufferOrig)(IDirectXVideoDecoder *, UINT);
static const DXVA_PictureParameters *pPictureParams;

template<typename T> static void Patch(void *object, int slot, T hook, T *orig)
{
	void **entry = *static_cast<void***>(object) + slot;
	if (*entry == reinterpret_cast<void*>(hook))
		return;
	DWORD protect;
	*orig = reinterpret_cast<T>(*entry);
	assert(VirtualProtect(entry, sizeof(*entry), PAGE_READWRITE, &protect));
	*entry = reinterpret_cast<void*>(hook);
	VirtualProtect(entry, sizeof(*entry), protect, &protect);
}

static HRESULT STDMETHODCALLTYPE GetGuids(IDirectXVideoDecoderService *service, UINT *count, GUID **guids)
{
	const HRESULT hr = GetGuidsOrig(service, count, guids);
	if (SUCCEEDED(hr) && fNoDecoder)
		*count = 0;
	return hr;
}

static HRESULT STDMETHODCALLTYPE GetDecoderBuffer(IDirectXVideoDecoder *decoder, UINT type, void **buffer, UINT *size)
{
	const HRESULT hr = GetBufferOrig(decoder, type, buffer, size);
	if (SUCCEEDED(hr) && type == DXVA2_PictureParametersBufferType)
		pPictureParams = static_cast<const DXVA_PictureParameters*>(*buffer);
	return hr;
}

static HRESULT STDMETHODCALLTYPE ReleaseDecoderBuffer(IDirectXVideoDecoder *decoder, UINT type)
{
	if (type == DXVA2_PictureParametersBufferType) {
		if ((pPictureParams->wPicWidthInMBminus1 + 1) * 16U > DecoderWidth
				|| (pPictureParams->wPicHeightInMBminus1 + 1) * 16U > DecoderHeight)
			OversizedCount++;
	}
	return ReleaseBufferOrig(decoder, type);
}

static HRESULT STDMETHODCALLTYPE CreateDecoder(
	IDirectXVideoDecoderService *service, REFGUID guid, const DXVA2_VideoDesc *desc,
	const DXVA2_ConfigPictureDecode *config, IDirect3DSurface9 **surfaces, UINT count, IDirectXVideoDecoder **decoder)
{
	if (DecoderCount >= DecoderLimit)
		return E_FAIL;
	const HRESULT hr = CreateDecoderOrig(service, guid, desc, config, surfaces, count, decoder);
	if (SUCCEEDED(hr)) {
		DecoderCount++;
		DecoderWidth = desc->SampleWidth;
		DecoderHeight = desc->SampleHeight;
		Patch(*decoder, 5, GetDecoderBuffer, &GetBufferOrig);
		Patch(*decoder, 6, ReleaseDecoderBuffer, &ReleaseBufferOrig);
	}
	return hr;
}

static bool OpenDevice()
{
	IDirect3D9Ex *d3d;
	IDirect3DDevice9Ex *device;
	IDirectXVideoDecoderService *service;
	UINT token;
	HANDLE handle;
	HWND hwnd = CreateWindow(TEXT("STATIC"), TEXT(""), WS_POPUP, 0, 0, 64, 64, nullptr, nullptr, nullptr, nullptr);
	D3DPRESENT_PARAMETERS params = {};
	params.Windowed = TRUE;
	params.SwapEffect = D3DSWAPEFFECT_DISCARD;
	params.hDeviceWindow = hwnd;
	if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))
			|| FAILED(Direct3DCreate9Ex(D3D_SDK_VERSION, &d3d))
			|| FAILED(d3d->CreateDeviceEx(
				D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, hwnd,
				D3DCREATE_HARDWARE_VERTEXPROCESSING | D3DCREATE_MULTITHREADED | D3DCREATE_FPU_PRESERVE,
				&params, nullptr, &device))
			|| FAILED(DXVA2CreateDirect3DDeviceManager9(&token, &pDeviceManager))
			|| FAILED(pDeviceManager->ResetDevice(device, token))
			|| FAILED(pDeviceManager->OpenDeviceHandle(&handle))
			|| FAILED(pDeviceManager->GetVideoService(handle, IID_PPV_ARGS(&service)))) {
		printf("DXVA2 is not available\n");
		return false;
	}
	Patch(service, 4, GetGuids, &GetGuidsOrig);
	Patch(service, 7, CreateDecoder, &CreateDecoderOrig);
	return true;
}

class SourcePin : public CBaseOutputPin
{
public:
	SourcePin(CBaseFilter *filter, CCritSec *lock, HRESULT *hr)
		: CBaseOutputPin(L"Source", filter, lock, hr, L"Out") {}
	HRESULT CheckMediaType(const CMediaType *) override { return S_OK; }
	HRESULT GetMediaType(int position, CMediaType *mt) override
	{
		if (position > 0)
			return VFW_S_NO_MORE_ITEMS;
		MPEG2VIDEOINFO vi = {};
		vi.hdr.rcSource = vi.hdr.rcTarget = {0, 0, 320, 240};
		vi.hdr.AvgTimePerFrame = 400000;
		vi.hdr.dwPictAspectRatioX = 4;
		vi.hdr.dwPictAspectRatioY = 3;
		vi.hdr.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
		vi.hdr.bmiHeader.biWidth = 320;
		vi.hdr.bmiHeader.biHeight = 240;
		mt->SetType(&MEDIATYPE_Video);
		mt->SetSubtype(&MEDIASUBTYPE_MPEG2_VIDEO);
		mt->SetFormatType(&FORMAT_MPEG2_VIDEO);
		mt->SetFormat((BYTE*)&vi, sizeof(vi));
		return S_OK;
	}
	HRESULT DecideBufferSize(IMemAllocator *allocator, ALLOCATOR_PROPERTIES *) override
	{
		ALLOCATOR_PROPERTIES request = {1, 1 << 20, 1, 0}, actual;
		return allocator->SetProperties(&request, &actual);
	}
};

class SinkPin
	: public CBaseInputPin
	, public IMFGetService
	, public IDirectXVideoMemoryConfiguration
{
public:
	SinkPin(CBaseFilter *filter, CCritSec *lock, HRESULT *hr)
		: CBaseInputPin(L"Sink", filter, lock, hr, L"In") {}
	~SinkPin() { ReleaseLast(); }
	int Small = 0, Large = 0, Bad = 0;

	DECLARE_IUNKNOWN
	STDMETHODIMP NonDelegatingQueryInterface(REFIID riid, void **ppv) override
	{
		if (riid == __uuidof(IMFGetService))
			return GetInterface(static_cast<IMFGetService*>(this), ppv);
		return CBaseInputPin::NonDelegatingQueryInterface(riid, ppv);
	}
	STDMETHODIMP GetService(REFGUID service, REFIID riid, LPVOID *ppv) override
	{
		if (service != MR_VIDEO_ACCELERATION_SERVICE)
			return MF_E_UNSUPPORTED_SERVICE;
		if (riid == __uuidof(IDirectXVideoMemoryConfiguration))
			return GetInterface(static_cast<IDirectXVideoMemoryConfiguration*>(this), ppv);
		return pDeviceManager->QueryInterface(riid, ppv);
	}
	STDMETHODIMP GetAvailableSurfaceTypeByIndex(DWORD index, DXVA2_SurfaceType *type) override
	{
		*type = DXVA2_SurfaceType_DecoderRenderTarget;
		return index == 0 ? S_OK : MF_E_NO_MORE_TYPES;
	}
	STDMETHODIMP SetSurfaceType(DXVA2_SurfaceType) override { return S_OK; }

	// The decoder has to provide the surfaces.
	STDMETHODIMP GetAllocator(IMemAllocator **) override { return VFW_E_NO_ALLOCATOR; }
	HRESULT CheckMediaType(const CMediaType *mt) override
	{
		return mt->subtype == MEDIASUBTYPE_NV12 && mt->formattype == FORMAT_VideoInfo2 ? S_OK : VFW_E_TYPE_NOT_ACCEPTED;
	}
	STDMETHODIMP ReceiveConnection(IPin *pin, const AM_MEDIA_TYPE *pmt) override
	{
		if (!IsConnected())
			return CBaseInputPin::ReceiveConnection(pin, pmt);
		// Like a video renderer, accept a new size while running.
		CMediaType mt(*pmt);
		if (((VIDEOINFOHEADER2*)mt.Format())->bmiHeader.biCompression == MEDIASUBTYPE_NV12.Data1) {
			ALLOCATOR_PROPERTIES props, actual;
			m_pAllocator->GetProperties(&props);
			props.cbBuffer = max(props.cbBuffer, (long)mt.GetSampleSize());
			m_pAllocator->Decommit();
			HRESULT hr = m_pAllocator->SetProperties(&props, &actual);
			if (SUCCEEDED(hr))
				hr = m_pAllocator->Commit();
			if (FAILED(hr))
				return hr;
		}
		return SetMediaType(&mt);
	}

	// Like EVR, keep the last surface, and release it on another thread after a flush.
	STDMETHODIMP BeginFlush() override
	{
		if (Releasing.joinable())
			Releasing.join();
		Releasing = std::thread([last = Last] {
			Sleep(50);
			if (last)
				last->Release();
		});
		Last = nullptr;
		return S_OK;
	}
	STDMETHODIMP EndFlush() override { return S_OK; }
	HRESULT Inactive() override
	{
		ReleaseLast();
		return CBaseInputPin::Inactive();
	}

	STDMETHODIMP Receive(IMediaSample *sample) override
	{
		AM_MEDIA_TYPE *pmt = nullptr;
		if (sample->GetMediaType(&pmt) == S_OK) {
			CMediaType mt(*pmt);
			SetMediaType(&mt);
			DeleteMediaType(pmt);
		}
		const BITMAPINFOHEADER &bmih = ((VIDEOINFOHEADER2*)m_mt.Format())->bmiHeader;
		const int width = bmih.biWidth, height = abs(bmih.biHeight);
		IMFGetService *service;
		if (SUCCEEDED(sample->QueryInterface(IID_PPV_ARGS(&service)))) {
			IDirect3DSurface9 *surface;
			D3DSURFACE_DESC desc;
			D3DLOCKED_RECT rect;
			assert(SUCCEEDED(service->GetService(MR_BUFFER_SERVICE, IID_PPV_ARGS(&surface))));
			service->Release();
			sample->AddRef();
			if (Last)
				Last->Release();
			Last = sample;
			assert(SUCCEEDED(surface->GetDesc(&desc)));
			if ((int)desc.Width >= width && (int)desc.Height >= height && desc.Format == D3DFMT_NV12
					&& SUCCEEDED(surface->LockRect(&rect, nullptr, D3DLOCK_READONLY))) {
				Check((BYTE*)rect.pBits, (BYTE*)rect.pBits + rect.Pitch * desc.Height, rect.Pitch, width, height);
				surface->UnlockRect();
			} else {
				Bad++;
			}
			surface->Release();
		} else {
			BYTE *data;
			assert(SUCCEEDED(sample->GetPointer(&data)));
			Check(data, data + width * height, width, width, height);
		}
		return S_OK;
	}

private:
	IMediaSample *Last = nullptr;
	std::thread Releasing;

	void ReleaseLast()
	{
		if (Releasing.joinable())
			Releasing.join();
		if (Last)
			Last->Release();
		Last = nullptr;
	}

	void Check(const BYTE *luma, const BYTE *chroma, int pitch, int width, int height)
	{
		const bool small_size = width == 320 && height == 240;
		bool good = small_size || (width == 640 && height == 480);
		for (int y = 0; y < height; y++) {
			for (int x = 0; x < width; x++)
				good &= luma[y * pitch + x] == (small_size ? 32 : 200) && chroma[y / 2 * pitch + x] == 128;
		}
		(!good ? Bad : small_size ? Small : Large)++;
	}
};

class PinFilter : public CBaseFilter
{
public:
	// The reference keeps an instance on the stack from deleting itself.
	PinFilter() : CBaseFilter(L"Filter", nullptr, &Lock, GUID_NULL) { AddRef(); }
	int GetPinCount() override { return 1; }
	CBasePin *GetPin(int) override { return Pin; }
	CCritSec Lock;
	CBasePin *Pin = nullptr;
};

struct Result
{
	HRESULT hr;
	DWORD Mode;
	int Small, Large, Bad, Oversized, Decoders;
};

static Result Play(const char *name, const char *path, size_t chunk)
{
	std::ifstream file(path, std::ios::binary);
	const std::vector<BYTE> bytes((std::istreambuf_iterator<char>(file)), {});
	assert(!bytes.empty());

	DecoderCount = OversizedCount = 0;
	HRESULT hr = S_OK;
	PinFilter source, sink;
	SourcePin sourcePin(&source, &source.Lock, &hr);
	SinkPin sinkPin(&sink, &sink.Lock, &hr);
	source.Pin = &sourcePin;
	sink.Pin = &sinkPin;
	auto *decoder = new CTVTestVideoDecoder(nullptr, &hr, true);
	decoder->AddRef();
	decoder->SetEnableDXVA2(TRUE);
	decoder->SetEnableDeinterlace(FALSE);

	hr = sourcePin.Connect(decoder->GetPin(0), nullptr);
	if (SUCCEEDED(hr))
		hr = decoder->GetPin(1)->Connect(&sinkPin, nullptr);
	CBaseFilter *filters[] = {&sink, decoder, &source};
	for (auto *filter : filters) {
		if (SUCCEEDED(hr))
			hr = filter->Pause();
	}
	for (auto *filter : filters) {
		if (SUCCEEDED(hr))
			hr = filter->Run(0);
	}
	for (size_t pos = 0; SUCCEEDED(hr) && pos < bytes.size(); pos += chunk) {
		IMediaSample *sample;
		BYTE *data;
		const long size = (long)min(chunk, bytes.size() - pos);
		REFERENCE_TIME start = pos, stop = start + 1;
		assert(SUCCEEDED(sourcePin.GetDeliveryBuffer(&sample, nullptr, nullptr, 0)));
		sample->GetPointer(&data);
		memcpy(data, &bytes[pos], size);
		sample->SetActualDataLength(size);
		sample->SetTime(&start, &stop);
		hr = sourcePin.Deliver(sample);
		sample->Release();
	}
	TVTVIDEODEC_Statistics stats = {};
	stats.Mask = TVTVIDEODEC_STAT_MODE;
	decoder->GetStatistics(&stats);

	source.Stop();
	decoder->Stop();
	sink.Stop();
	decoder->GetPin(1)->Disconnect();
	sinkPin.Disconnect();
	sourcePin.Disconnect();
	decoder->GetPin(0)->Disconnect();
	decoder->Release();

	printf("%s: result %lx, mode %lu, small %d, large %d, bad %d, oversized %d, decoders %d\n",
		   name, hr, stats.Mode, sinkPin.Small, sinkPin.Large, sinkPin.Bad, OversizedCount, DecoderCount);
	return {hr, stats.Mode, sinkPin.Small, sinkPin.Large, sinkPin.Bad, OversizedCount, DecoderCount};
}

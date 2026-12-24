// After building Release x64, run from the repo root in an x64 Native Tools prompt:
// cl /MT /EHsc /DUNICODE /D_UNICODE /Isrc /Isrc\BaseClasses /Isrc\libmpeg2\include tools\test-d3d11-textures.cpp src\x64\Release\*.obj /link /LTCG /OPT:REF /libpath:src\x64\Release strmiids.lib uuid.lib ole32.lib user32.lib gdi32.lib advapi32.lib oleaut32.lib comdlg32.lib d3d11.lib
// Generate the input with python tools/test-d3d11-textures.py first.
#include "stdafx.h"
#include "TVTestVideoDecoder.h"
#include "Mpeg2DecoderD3D11.h"
#include <cassert>
#include <fstream>
#include <vector>

typedef HRESULT (STDMETHODCALLTYPE *CreateTexture2DFunc)(
	ID3D11Device *, const D3D11_TEXTURE2D_DESC *, const D3D11_SUBRESOURCE_DATA *, ID3D11Texture2D **);

static CreateTexture2DFunc originalCreateTexture2D;
static ID3D11Texture2D *decoderTexture;
static int textureCount, refusedCount;

// Uploading initial data to decoder textures again makes an NVIDIA driver lose the
// device. Refuse it before it reaches the GPU, so that this test is safe to run.
static HRESULT STDMETHODCALLTYPE CheckedCreateTexture2D(
	ID3D11Device *device, const D3D11_TEXTURE2D_DESC *desc, const D3D11_SUBRESOURCE_DATA *data, ID3D11Texture2D **texture)
{
	const bool forDecoder = (desc->BindFlags & D3D11_BIND_DECODER) != 0;
	if (forDecoder && data) {
		refusedCount++;
		return E_INVALIDARG;
	}
	const HRESULT hr = originalCreateTexture2D(device, desc, data, texture);
	if (forDecoder && SUCCEEDED(hr)) {
		decoderTexture = *texture;
		textureCount++;
	}
	return hr;
}

static bool IsBlack(ID3D11Texture2D *texture, UINT slice)
{
	ID3D11Device *device;
	ID3D11DeviceContext *context;
	ID3D11Texture2D *staging;
	D3D11_TEXTURE2D_DESC desc;
	texture->GetDevice(&device);
	device->GetImmediateContext(&context);
	texture->GetDesc(&desc);
	desc.ArraySize = 1;
	desc.Usage = D3D11_USAGE_STAGING;
	desc.BindFlags = 0;
	desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
	assert(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &staging)));
	context->CopySubresourceRegion(staging, 0, 0, 0, 0, texture, slice, nullptr);
	D3D11_MAPPED_SUBRESOURCE mapped;
	bool black = SUCCEEDED(context->Map(staging, 0, D3D11_MAP_READ, 0, &mapped));
	if (black) {
		const BYTE *data = static_cast<const BYTE *>(mapped.pData);
		for (UINT y = 0; y < desc.Height * 3 / 2; y++) {
			for (UINT x = 0; x < desc.Width; x++)
				black = black && data[y * mapped.RowPitch + x] == (y < desc.Height ? 16 : 128);
		}
		context->Unmap(staging, 0);
	}
	staging->Release();
	context->Release();
	device->Release();
	return black;
}

int main()
{
	std::ifstream file("obj/test-d3d11-textures.m2v", std::ios::binary);
	std::vector<BYTE> bytes((std::istreambuf_iterator<char>(file)), {});
	assert(!bytes.empty());

	// The devices share one function table, so this also covers the device of the decoder.
	ID3D11Device *device;
	if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_VIDEO_SUPPORT,
			nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, nullptr)))
		return 2;
	void **entry = *reinterpret_cast<void ***>(device) + 5;
	DWORD protect;
	assert(VirtualProtect(entry, sizeof(*entry), PAGE_READWRITE, &protect));
	originalCreateTexture2D = reinterpret_cast<CreateTexture2DFunc>(*entry);
	*entry = reinterpret_cast<void *>(CheckedCreateTexture2D);
	VirtualProtect(entry, sizeof(*entry), protect, &protect);

	HRESULT hr = S_OK;
	CTVTestVideoDecoder filter(nullptr, &hr, true);
	CMpeg2DecoderD3D11 decoder;
	decoder.SetFrameQueueSize(0);
	hr = decoder.CreateDevice(&filter);
	printf("Device %lx\n", hr);
	if (FAILED(hr))
		return 2;

	int frameCount = 0, blackCount = 0;
	// Restarting creates the textures again at the same size.
	for (int round = 0; round < 3; round++) {
		decoder.Close();
		if (decoder.IsDecoderCreated())
			decoder.ResetDecoding();
		if (!decoder.Open())
			return 2;
		decoder.PutBuffer(bytes.data(), bytes.size());
		for (int checkedTexture = textureCount;;) {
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
				if (FAILED(hr))
					printf("Decode %lx\n", hr);
				if (hr == S_OK && frame.m_Buffer[0]) {
					const BYTE value = frame.m_Buffer[0][0];
					frameCount += frame.m_Width >= 1440 ? value == 32 || value == 200 : value == 120;
					decoder.UnlockFrame(&frame);
				}
				if (SUCCEEDED(hr) && checkedTexture != textureCount) {
					checkedTexture = textureCount;
					// Nothing has been decoded into the first slice yet.
					blackCount += IsBlack(decoderTexture, 0);
				}
			}
		}
	}
	printf("Initial data %d, textures %d, black %d, frames %d\n", refusedCount, textureCount, blackCount, frameCount);
	return refusedCount == 0 && textureCount == 9 && blackCount == 9 && frameCount == 36 ? 0 : 1;
}

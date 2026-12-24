// After building Release x64, run from the repo root in an x64 Native Tools prompt:
// cl /MT /EHsc /DUNICODE /D_UNICODE /Isrc /Isrc\BaseClasses /Isrc\libmpeg2\include tools\test-property-bag2.cpp src\x64\Release\*.obj /link /LTCG /OPT:REF /libpath:src\x64\Release strmiids.lib uuid.lib ole32.lib user32.lib gdi32.lib advapi32.lib oleaut32.lib comdlg32.lib
#include "stdafx.h"
#include "TVTestVideoDecoder.h"

// IPropertyBag2::Read receives VARIANTs that the caller has not initialized.
static HRESULT ReadProperty(IPropertyBag2 *bag, PROPBAG2 *prop, VARIANT *value, HRESULT *error)
{
	__try {
		return bag->Read(1, prop, nullptr, value, error);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		printf("Exception %lx\n", GetExceptionCode());
		return E_UNEXPECTED;
	}
}

int main()
{
	setbuf(stdout, nullptr);
	HRESULT hr = S_OK;
	auto *filter = new CTVTestVideoDecoder(nullptr, &hr, true);
	filter->AddRef();
	IPropertyBag2 *bag = nullptr;
	bool passed = SUCCEEDED(filter->QueryInterface(IID_PPV_ARGS(&bag)));
	filter->SetBrightness(12);
	WCHAR name[] = L"Brightness";
	WCHAR unknown[] = L"Unknown";

	for (const VARTYPE type : {VT_EMPTY, VT_INT, VT_I4, VT_BSTR}) {
		PROPBAG2 prop = {};
		prop.dwType = PROPBAG2_TYPE_DATA;
		prop.vt = type;
		prop.pstrName = name;
		VARIANT value;
		FillMemory(&value, sizeof(value), 0xcc);
		HRESULT error = E_FAIL;
		hr = ReadProperty(bag, &prop, &value, &error);
		bool ok = hr == S_OK && error == S_OK;
		if (ok) {
			ok = type == VT_BSTR
				? value.vt == VT_BSTR && lstrcmpW(value.bstrVal, L"12") == 0
				: value.vt == (type == VT_EMPTY ? VT_INT : type) && value.lVal == 12;
			VariantClear(&value);
		}
		printf("Type %d: %lx %lx %s\n", type, hr, error, ok ? "OK" : "NG");
		passed &= ok;
	}

	// Nothing may be left to free after a failure either.
	PROPBAG2 prop = {};
	prop.dwType = PROPBAG2_TYPE_DATA;
	prop.vt = VT_BSTR;
	prop.pstrName = unknown;
	VARIANT value;
	FillMemory(&value, sizeof(value), 0xcc);
	HRESULT error = S_OK;
	hr = ReadProperty(bag, &prop, &value, &error);
	const bool ok = hr == S_OK && FAILED(error) && value.vt == VT_EMPTY;
	printf("Unknown: %lx %lx type %d %s\n", hr, error, value.vt, ok ? "OK" : "NG");
	passed &= ok;

	bag->Release();
	filter->Release();
	return passed ? 0 : 1;
}

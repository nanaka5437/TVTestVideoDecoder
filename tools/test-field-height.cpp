// After building Release x64, run from the repo root in an x64 Native Tools prompt:
// cl /MT /EHsc /DUNICODE /D_UNICODE /Isrc /Isrc\BaseClasses /Isrc\libmpeg2\include tools\test-field-height.cpp src\x64\Release\*.obj /link /LTCG /OPT:REF /libpath:src\x64\Release strmiids.lib uuid.lib ole32.lib user32.lib gdi32.lib advapi32.lib oleaut32.lib comdlg32.lib
#include "stdafx.h"
#include "Mpeg2Decoder.h"
#include <map>
#include <vector>

static const size_t Guard = 1024 * 1024;
static std::map<void *, std::pair<BYTE *, size_t>> Buffers;
static bool fOverrun = false;

static void *Allocate(unsigned size, mpeg2_alloc_t reason)
{
	if (reason != MPEG2_ALLOC_YUV)
		return nullptr;
	BYTE *base = static_cast<BYTE *>(_aligned_malloc(Guard * 2 + size, 64));
	FillMemory(base, Guard * 2 + size, 0xa5);
	Buffers[base + Guard] = {base, size};
	return base + Guard;
}

static int Free(void *buf)
{
	const auto it = Buffers.find(buf);
	if (it == Buffers.end())
		return 0;
	const BYTE *base = it->second.first;
	size_t changed = 0;
	for (size_t i = 0; i < Guard; i++)
		changed += (base[i] != 0xa5) + (base[Guard + it->second.second + i] != 0xa5);
	if (changed) {
		printf("%zu bytes written outside of a %zu byte plane\n", changed, it->second.second);
		fOverrun = true;
	}
	_aligned_free(it->second.first);
	Buffers.erase(it);
	return 1;
}

class BitWriter
{
public:
	std::vector<BYTE> data;
	void Put(unsigned value, int bits)
	{
		while (bits-- > 0) {
			if (m_Bit == 0)
				data.push_back(0);
			data.back() |= ((value >> bits) & 1) << (7 - m_Bit);
			m_Bit = (m_Bit + 1) & 7;
		}
	}
	void StartCode(unsigned code)
	{
		m_Bit = 0;
		Put(0x00000100 | code, 32);
	}
private:
	int m_Bit = 0;
};

// An intra picture, coded as a top field, of a 32 pixel wide progressive sequence
static std::vector<BYTE> MakeStream(int height)
{
	BitWriter w;
	w.StartCode(0xb3);
	w.Put(32, 12);
	w.Put(height, 12);
	w.Put(1, 4);			// aspect ratio
	w.Put(4, 4);			// frame rate
	w.Put(1000, 18);
	w.Put(1, 1);
	w.Put(10, 10);
	w.Put(0, 3);
	w.StartCode(0xb5);		// sequence extension
	w.Put(1, 4);
	w.Put(0x48, 8);
	w.Put(1, 1);			// progressive_sequence
	w.Put(1, 2);			// 4:2:0
	w.Put(0, 4);
	w.Put(0, 12);
	w.Put(1, 1);
	w.Put(0, 8);
	w.Put(1, 1);			// low_delay
	w.Put(0, 7);
	for (int picture = 0; picture < 3; picture++) {
		w.StartCode(0x00);
		w.Put(picture, 10);
		w.Put(1, 3);		// I
		w.Put(0xffff, 16);
		w.Put(0, 3);
		w.StartCode(0xb5);	// picture coding extension
		w.Put(8, 4);
		w.Put(0xffff, 16);
		w.Put(0, 2);
		w.Put(1, 2);		// picture_structure: top field
		w.Put(0, 10);
		w.Put(0, 6);
		for (int row = 1; row <= 0xaf; row++) {
			w.StartCode(row);
			w.Put(1, 5);
			w.Put(0, 1);
			for (int mb = 0; mb < 2; mb++) {
				w.Put(1, 1);	// macroblock_address_increment
				w.Put(1, 1);	// macroblock_type: intra
				w.Put(1, 1);	// dct_type
				for (int block = 0; block < 6; block++) {
					w.Put(block < 4 ? 4 : 0, block < 4 ? 3 : 2);	// DC difference 0
					w.Put(2, 2);	// end of block
				}
			}
		}
	}
	w.StartCode(0xb7);
	return w.data;
}

int main()
{
	setbuf(stdout, nullptr);
	mpeg2_malloc_hooks(Allocate, Free);
	int slices = 0;
	for (const int height : {16, 32, 48}) {
		for (const int threads : {1, 4}) {
			CMpeg2Decoder decoder;
			decoder.SetNumThreads(threads);
			if (!decoder.Open())
				return 2;
			std::vector<BYTE> stream = MakeStream(height);
			decoder.PutBuffer(stream.data(), stream.size());
			int pictures = 0;
			mpeg2_state_t state;
			while ((state = decoder.Parse()) != STATE_BUFFER && state != STATE_INVALID)
				pictures += state == STATE_SLICE || state == STATE_SLICE_1ST;
			printf("Height %d, %d threads: %d pictures, last state %d\n", height, threads, pictures, state);
			if (height == 32)
				slices += pictures;
			decoder.Close();
		}
	}
	mpeg2_malloc_hooks(nullptr, nullptr);
	return !fOverrun && slices ? 0 : 1;
}

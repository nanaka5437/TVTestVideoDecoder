// After building Release x64, run from the repo root in an x64 Native Tools prompt:
// cl /MT /EHsc /DUNICODE /D_UNICODE /Isrc /Isrc\BaseClasses /Isrc\libmpeg2\include tools\test-color-update.cpp src\x64\Release\*.obj /link /LTCG /OPT:REF /libpath:src\x64\Release strmiids.lib uuid.lib ole32.lib user32.lib gdi32.lib advapi32.lib oleaut32.lib comdlg32.lib
#include "stdafx.h"
#include "ColorAdjustment.h"
#include <atomic>
#include <thread>

// The settings page changes the values while the streaming thread rebuilds the tables.
int main()
{
	static CColorAdjustment adjustment, expected;
	alignas(16) static uint8_t y[16], uv[16];
	std::atomic<bool> quit(false);
	std::atomic<int> frames(0);
	uint8_t resultY = 0, resultU = 0, resultV = 0;

	adjustment.SetBrightness(1);
	adjustment.SetHue(1);
	std::thread streaming([&] {
		while (!quit) {
			// 2x2 pixels, handled by the lookup tables
			y[0] = y[1] = y[2] = y[3] = 100;
			uv[0] = 90;
			uv[1] = 180;
			adjustment.ProcessNV12(2, 2, y, uv, 2);
			resultY = y[0];
			resultU = uv[0];
			resultV = uv[1];
			frames++;
		}
	});

	int lost = 0;
	const int updates = 2000;
	for (int i = 0; i < updates; i++) {
		// Two changes in a row, as when a slider is dragged
		const int value = i % 90 + 2;
		adjustment.SetBrightness(value / 2 + 50);
		adjustment.SetHue(value + 90);
		for (volatile int wait = 0; wait < i * 50; wait = wait + 1) {}
		adjustment.SetBrightness(value);
		adjustment.SetHue(-value);
		const int current = frames;
		while (frames < current + 3)
			std::this_thread::yield();
		expected.SetBrightness(value);
		expected.SetHue(-value);
		uint8_t ey[4] = {100, 100, 100, 100}, euv[2] = {90, 180};
		expected.ProcessNV12(2, 2, ey, euv, 2);
		const int after = frames;
		while (frames < after + 2)
			std::this_thread::yield();
		lost += resultY != ey[0] || resultU != euv[0] || resultV != euv[1];
	}
	quit = true;
	streaming.join();
	printf("Lost updates: %d of %d\n", lost, updates);
	return lost ? 1 : 0;
}

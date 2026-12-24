# Run with Python and PyAV from the repo root before the C++ test.
from pathlib import Path
import av
from fractions import Fraction


def stream(width, height, value, count, low_delay):
    codec = av.CodecContext.create('mpeg2video', 'w')
    codec.width = width
    codec.height = height
    codec.pix_fmt = 'yuv420p'
    codec.time_base = Fraction(1, 25)
    codec.gop_size = 4
    if low_delay:
        codec.options = {'flags': '+low_delay'}
    else:
        codec.max_b_frames = 2
        codec.options = {'flags': '+cgop', 'b_strategy': '0', 'sc_threshold': '1000000000'}
    data = bytearray()
    for _ in range(count):
        frame = av.VideoFrame(width, height, 'yuv420p')
        for index, plane in enumerate(frame.planes):
            plane.update(bytes([128 if index else value]) * plane.buffer_size)
        for packet in codec.encode(frame):
            data.extend(packet)
    for packet in codec.encode(None):
        data.extend(packet)
    return data


Path('obj').mkdir(exist_ok=True)
for low_delay, name in ((True, 'test-dxva2-resize-low-delay'), (False, 'test-dxva2-resize')):
    Path(f'obj/{name}.m2v').write_bytes(
        stream(320, 240, 32, 4, low_delay)
        + stream(640, 480, 200, 8, low_delay)
        + stream(320, 240, 32, 4, low_delay)
        + b'\0\0\1\xb7')

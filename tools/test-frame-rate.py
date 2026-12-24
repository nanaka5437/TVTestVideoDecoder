# Run with Python and PyAV from the repo root before the C++ test.
from pathlib import Path
import av
from fractions import Fraction


def stream(rate):
    codec = av.CodecContext.create('mpeg2video', 'w')
    codec.width = 320
    codec.height = 240
    codec.pix_fmt = 'yuv420p'
    codec.time_base = 1 / rate
    codec.framerate = rate
    codec.options = {'flags': '+low_delay'}
    data = bytearray()
    for _ in range(4):
        frame = av.VideoFrame(320, 240, 'yuv420p')
        for plane in frame.planes:
            plane.update(bytes([128]) * plane.buffer_size)
        for packet in codec.encode(frame):
            data.extend(packet)
    for packet in codec.encode(None):
        data.extend(packet)
    return data


Path('obj').mkdir(exist_ok=True)
# Only the frame rate changes, without a sequence end code in between.
Path('obj/test-frame-rate.m2v').write_bytes(
    stream(Fraction(25)) + stream(Fraction(30000, 1001)) + b'\0\0\1\xb7')

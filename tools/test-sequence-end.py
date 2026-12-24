# Run with Python and PyAV from the repo root before the C++ test.
from pathlib import Path
import av
from fractions import Fraction


def stream(width, height, value, low_delay):
    codec = av.CodecContext.create('mpeg2video', 'w')
    codec.width = width
    codec.height = height
    codec.pix_fmt = 'yuv420p'
    codec.time_base = Fraction(1, 25)
    if low_delay:
        codec.options = {'flags': '+low_delay'}
    data = bytearray()
    for _ in range(4):
        frame = av.VideoFrame(width, height, 'yuv420p')
        for index, plane in enumerate(frame.planes):
            plane.update(bytes([128 if index else value]) * plane.buffer_size)
        for packet in codec.encode(frame):
            data.extend(packet)
    for packet in codec.encode(None):
        data.extend(packet)
    return data


Path('obj').mkdir(exist_ok=True)
low_delay = True
Path('obj/test-sequence-end.m2v').write_bytes(
    stream(320, 240, 32, low_delay) + b'\0\0\1\xb7'
    + stream(640, 480, 200, low_delay) + b'\0\0\1\xb7')

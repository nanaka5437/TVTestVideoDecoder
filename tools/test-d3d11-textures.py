# Run with Python and PyAV from the repo root before the C++ test.
from pathlib import Path
import av
from fractions import Fraction


def stream(width, height, value):
    codec = av.CodecContext.create('mpeg2video', 'w')
    codec.width = width
    codec.height = height
    codec.pix_fmt = 'yuv420p'
    codec.time_base = Fraction(1, 25)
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


# The last size is the first one again, so that a restart keeps the size.
Path('obj').mkdir(exist_ok=True)
Path('obj/test-d3d11-textures.m2v').write_bytes(
    stream(1440, 1080, 32) + stream(720, 480, 120) + stream(1440, 1080, 200) + b'\0\0\1\xb7')

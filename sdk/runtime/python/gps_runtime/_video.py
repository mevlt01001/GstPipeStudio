"""Packed 8-bit CPU video. Import NumPy only for callers using arrays."""
import re

_CHANNELS = {'GRAY8': 1, 'BGR': 3, 'RGB': 3, 'BGRA': 4, 'RGBA': 4}


def pack(image, pixel_format):
    import numpy as np

    if image.dtype != np.uint8 or image.ndim not in (2, 3):
        raise ValueError('Expected a uint8 image with two or three dimensions')
    height, width = image.shape[:2]
    channels = 1 if image.ndim == 2 else image.shape[2]
    if not pixel_format:
        pixel_format = {1: 'GRAY8', 3: 'BGR', 4: 'BGRA'}.get(channels)
    if not height or not width or _CHANNELS.get(pixel_format) != channels:
        raise ValueError('Check image dimensions and pixel format')
    row = width * channels
    pixels = np.ascontiguousarray(image).reshape(height, row)
    if row % 4:
        pixels = np.pad(pixels, ((0, 0), (0, -row % 4)))
    caps = f'video/x-raw,format={pixel_format},width={width},height={height},framerate=0/1'
    return pixels.tobytes(), caps


def unpack(frame):
    import numpy as np

    if not frame.caps.startswith('video/x-raw,'):
        raise ValueError('Expected raw system-memory video')
    fields = dict(re.findall(r',\s*(format|width|height)=(?:\(\w+\))?(\w+)', frame.caps))
    channels = _CHANNELS.get(fields.get('format'))
    width, height = int(fields.get('width', 0)), int(fields.get('height', 0))
    if not width or not height or not channels:
        raise ValueError('Expected packed BGR, RGB, BGRA, RGBA or GRAY8 video')
    row = width * channels
    stride = row + (-row % 4)
    if len(frame.data) != stride * height:
        raise ValueError('Unexpected video stride or buffer size')
    shape = (height, width) if channels == 1 else (height, width, channels)
    rows = np.frombuffer(frame.data, np.uint8).reshape(height, stride)
    return rows[:, :row].reshape(shape)

"""Linux ABI v1 declarations. Keep in sync with gps_runtime/abi.h."""
import ctypes as c
from pathlib import Path

_ptr, _str, _size, _int = c.c_void_p, c.c_char_p, c.c_size_t, c.c_int
_fn = c.CFUNCTYPE
_err = (c.POINTER(c.c_char), _size)


class _Param(c.Structure):
    _fields_ = [('name', _str), ('element', _str), ('property', _str),
                ('kind', _int), ('default', _str)]


class _Port(c.Structure):
    _fields_ = [('name', _str), ('direction', _int), ('caps', _str)]


class _Row(c.Structure):
    _fields_ = [('element', _str), ('age_ms', c.c_double), ('queue_ms', c.c_double),
                ('processing_ms', c.c_double), ('drop_rate_percent', c.c_double),
                ('input_buffers', c.c_uint64), ('output_buffers', c.c_uint64)]


class _Snapshot(c.Structure):
    _fields_ = [('elapsed_ms', c.c_double), ('elements', c.POINTER(_Row)), ('count', _size)]


class Frame(c.Structure):
    _fields_ = [('data', _ptr), ('size', _size), ('pts_ns', c.c_uint64),
                ('duration_ns', c.c_uint64), ('caps', _str)]


FrameCallback = _fn(None, _str, c.POINTER(Frame), _ptr)
LogCallback = _fn(None, _int, _str, _ptr)


class _Module(c.Structure):
    _fields_ = [
        ('abi', c.c_uint32), ('name', _str), ('version', _str),
        ('params', c.POINTER(_Param)), ('param_count', _size),
        ('ports', c.POINTER(_Port)), ('port_count', _size),
        ('create', _fn(_ptr, *_err)), ('destroy', _fn(None, _ptr)),
        ('start', _fn(_int, _ptr, *_err)), ('pause', _fn(_int, _ptr, *_err)),
        ('stop', _fn(_int, _ptr)), ('send_eos', _fn(_int, _ptr)),
        ('wait_for_eos', _fn(_int, _ptr, c.c_int64, *_err)),
        ('set_param', _fn(_int, _ptr, _str, _str, *_err)),
        ('get_param', _fn(_int, _ptr, _str, *_err)),
        ('push_frame', _fn(_int, _ptr, _str, _ptr, _size, c.c_uint64, _str, *_err)),
        ('set_frame_callback', _fn(None, _ptr, _str, FrameCallback, _ptr)),
        ('set_log_callback', _fn(None, _ptr, LogCallback, _ptr)),
        ('get_metrics', _fn(_int, _ptr, c.POINTER(_Snapshot))),
    ]


def load(path):
    library = c.CDLL(str(Path(path).resolve()))
    try:
        get_module = library.gps_pipeline_get_module_v1
    except AttributeError as exc:
        raise ValueError('Expected a GstPipeStudio ABI v1 export') from exc
    get_module.argtypes = []
    get_module.restype = c.POINTER(c.c_uint32)
    address = get_module()
    if not address or address[0] != 1:
        raise ValueError('Unsupported pipeline ABI')
    api = c.cast(address, c.POINTER(_Module)).contents
    if (api.param_count and not api.params) or (api.port_count and not api.ports):
        raise ValueError("Invalid pipeline manifest")
    if not api.create or not api.destroy:
        raise ValueError("Missing pipeline constructor or destructor")
    return library, api

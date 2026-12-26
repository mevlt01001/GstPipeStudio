"""Run trusted GstPipeStudio exports. Use a context manager on one control thread."""
import ctypes as c
from dataclasses import dataclass
import threading
import weakref

from . import _abi


@dataclass(frozen=True)
class Parameter:
    name: str
    element: str
    property: str
    kind: str
    default: str


@dataclass(frozen=True)
class Port:
    name: str
    direction: str
    caps: str


@dataclass(frozen=True)
class Manifest:
    name: str
    version: str
    params: tuple
    ports: tuple


def _text(value):
    return (value or b'').decode(errors='replace')


def _manifest(api):
    types = ('string', 'bool', 'int64', 'double')
    params = tuple(Parameter(_text(p.name), _text(p.element), _text(p.property),
                             types[p.kind], _text(p.default))
                   for p in api.params[:api.param_count]) if api.param_count else ()
    ports = tuple(Port(_text(p.name), 'src' if p.direction else 'sink', _text(p.caps))
                  for p in api.ports[:api.port_count]) if api.port_count else ()
    return Manifest(_text(api.name), _text(api.version), params, ports)


def _destroy(library, api, handle):
    # Keep the library loaded until the native destructor returns.
    api.destroy(handle)


def _encoded(value):
    if isinstance(value, bool):
        value = 'true' if value else 'false'
    if not isinstance(value, (int, float, str)):
        raise TypeError('Expected a string, number or bool')
    result = str(value).encode()
    if b'\0' in result:
        raise ValueError('Embedded NUL in parameter')
    return result


class Pipeline:
    def __init__(self, path):
        self._owner = threading.current_thread()
        self._lib, api = _abi.load(path)
        self._api = api
        self.manifest = _manifest(api)
        self.parameters = tuple(p.name for p in self.manifest.params)
        err = c.create_string_buffer(2048)
        self._handle = api.create(err, len(err))
        if not self._handle:
            raise RuntimeError(err.value.decode(errors='replace') or 'Cannot create pipeline')
        self._cleanup = weakref.finalize(self, _destroy, self._lib, api, self._handle)

    def _active(self):
        if self._owner is not threading.current_thread():
            raise RuntimeError('Use the pipeline on its owning thread')
        if not self._cleanup.alive:
            raise RuntimeError('Pipeline is closed')
        return self._handle

    def __enter__(self):
        self._active()
        return self

    def __exit__(self, *exc):
        self.close()

    def close(self):
        if self._cleanup.alive:
            self._active()
            self._cleanup()

    def _call(self, operation, *args):
        err = c.create_string_buffer(2048)
        if not self._function(operation)(self._active(), *args, err, len(err)):
            message = _text(err.value) or operation + ' failed'
            if operation == 'wait_for_eos' and message == 'Timed out waiting for EOS':
                raise TimeoutError(message)
            raise RuntimeError(message)

    def _function(self, name):
        fn = getattr(self._api, name)
        if not fn:
            raise NotImplementedError(name)
        return fn

    def set_param(self, name, value):
        if name not in self.parameters:
            raise KeyError(name)
        self._call('set_param', _encoded(name), _encoded(value))

    def get_param(self, name):
        if name not in self.parameters:
            raise KeyError(name)
        for size in (256, 4096, 65536, 1048576):
            buf = c.create_string_buffer(size)
            if not self._function('get_param')(self._active(), _encoded(name), buf, size):
                raise RuntimeError('Cannot read parameter')
            if len(buf.value) < size - 1:
                return buf.value.decode()
        raise ValueError('Parameter exceeds the 1 MiB read limit')

    def start(self):
        self._call('start')

    def pause(self):
        self._call('pause')

    def wait_for_eos(self, timeout_ms=5000):
        if type(timeout_ms) is not int or not 0 <= timeout_ms < 2**31:
            raise ValueError('Expected a nonnegative timeout in milliseconds')
        self._call('wait_for_eos', timeout_ms)

    def send_eos(self):
        if not self._function('send_eos')(self._active()):
            raise RuntimeError('Cannot send EOS')

    def stop(self):
        if not self._function('stop')(self._active()):
            raise RuntimeError('Cannot stop pipeline')

    def metrics(self):
        result = _abi._Snapshot()
        if not self._function('get_metrics')(self._active(), c.byref(result)):
            raise RuntimeError('No metrics available')
        values = {}
        for i in range(result.count):
            row = result.elements[i]
            values[_text(row.element)] = {name: getattr(row, name) for name, _ in _abi._Row._fields_[1:]}
        return values

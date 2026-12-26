"""Run trusted GstPipeStudio exports. Use a context manager on one control thread."""
import ctypes as c
from dataclasses import dataclass
from queue import Empty, Full, Queue
import threading
import time
import weakref

from . import _abi, _video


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


@dataclass(frozen=True)
class Frame:
    data: bytes
    pts_ns: int
    duration_ns: int
    caps: str

    def numpy(self):
        """Return a read-only NumPy view in the negotiated channel order."""
        return _video.unpack(self)


def _latest(queue, value):
    # A slow reader must never block a native streaming thread.
    while True:
        try:
            queue.put_nowait(value)
            return
        except Full:
            try:
                queue.get_nowait()
            except Empty:
                pass


def _receiver(queue):
    @_abi.FrameCallback
    def receive(port, pointer, user):
        frame = pointer.contents
        _latest(queue, Frame(c.string_at(frame.data, frame.size), frame.pts_ns,
                             frame.duration_ns, _text(frame.caps)))
    return receive


def _destroy(library, api, handle, callbacks):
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
    def __init__(self, path, *, queue_size=1):
        if type(queue_size) is not int or queue_size < 1:
            raise ValueError("queue_size must be a positive integer")
        self._owner = threading.current_thread()
        self._lib, api = _abi.load(path)
        self._api = api
        self.manifest = _manifest(api)
        self.parameters = tuple(p.name for p in self.manifest.params)
        err = c.create_string_buffer(2048)
        self._handle = api.create(err, len(err))
        if not self._handle:
            raise RuntimeError(err.value.decode(errors='replace') or 'Cannot create pipeline')
        # Keep trampolines alive until destroy has joined every native thread.
        # They capture queues only, never this object or application callbacks.
        callbacks = []
        self._cleanup = weakref.finalize(self, _destroy, self._lib, api, self._handle, callbacks)
        self._frames = {}
        self._handlers = {}
        self._logs = Queue(64)
        self._log_handler = None
        try:
            for port in self.manifest.ports:
                if port.direction == 'src':
                    queue = self._frames[port.name] = Queue(queue_size)
                    callbacks.append(_receiver(queue))
                    self._function('set_frame_callback')(self._handle, port.name.encode(), callbacks[-1], None)
            if api.set_log_callback:
                logs = self._logs
                callbacks.append(_abi.LogCallback(lambda level, msg, _: _latest(logs, (level, _text(msg)))))
                api.set_log_callback(self._handle, callbacks[-1], None)
        except BaseException:
            self.close()
            raise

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
            self._frames.clear()
            self._handlers.clear()
            self._log_handler = None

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
        for queue in self._frames.values():
            while not queue.empty():
                queue.get_nowait()

    def push_frame(self, port, data, *, pts_ns=0, caps='', pixel_format=None):
        if not any(p.name == port and p.direction == 'sink' for p in self.manifest.ports):
            raise KeyError(port)
        if type(pts_ns) is not int or not 0 <= pts_ns < 2**64:
            raise ValueError('Expected a uint64 timestamp in nanoseconds')
        if not caps and hasattr(data, 'shape'):
            payload, caps = _video.pack(data, pixel_format)
        else:
            if pixel_format:
                raise ValueError('Use pixel_format with an array instead of explicit caps')
            payload = memoryview(data).tobytes()
        self._call('push_frame', port.encode(), payload, len(payload), pts_ns, _encoded(caps))

    def read_frame(self, port, timeout_ms=5000):
        """Return an owned frame. A full queue drops the oldest frame."""
        self._active()
        if type(timeout_ms) is not int or not 0 <= timeout_ms < 2**31:
            raise ValueError('Expected a nonnegative timeout in milliseconds')
        try:
            return self._frames[port].get(timeout=timeout_ms / 1000)
        except Empty:
            raise TimeoutError(f'No frame on {port}') from None

    def frames(self, port, timeout_ms=5000):
        """Iterate until EOS. Propagate errors and timeouts to the caller."""
        deadline = time.monotonic() + timeout_ms / 1000
        while True:
            try:
                frame = self.read_frame(port, min(timeout_ms, 50))
            except TimeoutError as timeout:
                try:
                    self.wait_for_eos(0)
                except TimeoutError:
                    if time.monotonic() >= deadline:
                        raise timeout from None
                    continue
                if self._frames[port].empty():
                    return
                continue
            yield frame
            deadline = time.monotonic() + timeout_ms / 1000

    def on_frame(self, port, handler):
        self._active()
        if port not in self._frames:
            raise KeyError(port)
        self._handlers[port] = handler

    def on_log(self, handler):
        self._active()
        self._log_handler = handler

    def dispatch(self):
        """Run pending handlers on the owner thread, once per queued event."""
        self._active()
        for name, handler in [(None, self._log_handler), *self._handlers.items()]:
            if not self._cleanup.alive:
                return
            if handler is None:
                continue
            queue = self._logs if name is None else self._frames[name]
            for _ in range(queue.qsize()):
                if not self._cleanup.alive:
                    return
                try:
                    value = queue.get_nowait()
                except Empty:
                    break
                if name is None:
                    handler(*value)
                else:
                    handler(value)

    def metrics(self):
        result = _abi._Snapshot()
        if not self._function('get_metrics')(self._active(), c.byref(result)):
            raise RuntimeError('No metrics available')
        values = {}
        for i in range(result.count):
            row = result.elements[i]
            values[_text(row.element)] = {name: getattr(row, name) for name, _ in _abi._Row._fields_[1:]}
        return values

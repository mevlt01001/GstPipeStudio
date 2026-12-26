"""Test the Python host against a separately compiled C ABI v1 module."""
from pathlib import Path
import sys
import threading
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'python'))
from gps_runtime import Pipeline

LIB = Path(sys.argv.pop(1))


class Runtime(unittest.TestCase):
    def test_controls(self):
        with Pipeline(LIB) as pipe:
            self.assertEqual(pipe.manifest.name, 'mock_pipeline')
            self.assertEqual(pipe.manifest.params[0].kind, 'double')
            self.assertEqual(pipe.manifest.ports[1].name, 'src_out')
            self.assertEqual(pipe.get_param('gain'), '1.0')
            pipe.set_param('gain', 0.25)
            self.assertEqual(pipe.get_param('gain'), '0.25')
            pipe.start()
            pipe.pause()
            pipe.start()
            self.assertEqual(pipe.metrics()['amp_0']['input_buffers'], 4)
            pipe.send_eos()
            pipe.wait_for_eos()
            pipe.stop()
        pipe.close()
        with self.assertRaises(RuntimeError):
            pipe.start()

    def test_owned_frames(self):
        with Pipeline(LIB) as pipe:
            pipe.start()
            with self.assertRaises(TimeoutError):
                pipe.read_frame("src_out", 1)
            with self.assertRaises(KeyError):
                pipe.push_frame("src_out", b"bad")
            pipe.push_frame("sink_in", b"old")
            data = bytearray(b"ab\0c")
            pipe.push_frame("sink_in", data, pts_ns=42, caps="application/x-demo")
            data[0] = 0
            frame = pipe.read_frame("src_out", 0)
            pipe.push_frame("sink_in", b"stale")
            pipe.stop()
            with self.assertRaises(TimeoutError):
                pipe.read_frame("src_out", 0)
        self.assertEqual((frame.data, frame.pts_ns, frame.caps), (b"ab\0c", 42, "application/x-demo"))

    def test_video(self):
        try:
            import numpy as np
        except ImportError:
            self.skipTest("NumPy not installed")
        with Pipeline(LIB) as pipe:
            pipe.start()
            for shape in [(8, 10, 3), (8, 10, 4), (8, 10)]:
                image = np.arange(np.prod(shape), dtype=np.uint8).reshape(shape)[:, ::2]
                pipe.push_frame("sink_in", image)
                frame = pipe.read_frame("src_out")
                np.testing.assert_array_equal(frame.numpy(), image)
                self.assertFalse(frame.numpy().flags.writeable)
            with self.assertRaises(ValueError):
                pipe.push_frame("sink_in", image.astype(np.float32))
            with self.assertRaises(ValueError):
                pipe.push_frame("sink_in", image, pixel_format="BGR")
            pipe.push_frame("sink_in", b"x", caps="video/x-raw,format=BGR,width=8,height=8")
            with self.assertRaises(ValueError):
                pipe.read_frame("src_out").numpy()

    def test_handlers(self):
        logs, frames = [], []
        with Pipeline(LIB, queue_size=2) as pipe:
            pipe.on_log(lambda level, msg: logs.append(msg))
            pipe.on_frame("src_out", frames.append)
            pipe.start()
            for data in (b"1", b"2", b"3"):
                pipe.push_frame("sink_in", data)
            self.assertFalse(frames)
            pipe.dispatch()
            self.assertEqual(logs, ["mock started"])
            self.assertEqual([f.data for f in frames], [b"2", b"3"])
            pipe.send_eos()
            self.assertEqual(list(pipe.frames("src_out", 1)), [])

    def test_errors(self):
        with self.assertRaises(OSError):
            Pipeline(LIB.with_name('missing.so'))
        with Pipeline(LIB) as pipe:
            with self.assertRaises(KeyError):
                pipe.set_param('other', 2)
            with self.assertRaises(ValueError):
                pipe.set_param('gain', '1\0bad')
            with self.assertRaises(ValueError):
                pipe.wait_for_eos(-1)
            errors = []
            def other_thread():
                try:
                    pipe.start()
                except RuntimeError as exc:
                    errors.append(str(exc))
            thread = threading.Thread(target=other_thread)
            thread.start()
            thread.join()
            self.assertIn('owning thread', errors[0])


if __name__ == '__main__':
    unittest.main()

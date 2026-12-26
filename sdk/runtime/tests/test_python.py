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

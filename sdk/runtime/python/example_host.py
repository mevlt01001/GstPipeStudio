"""Run a finite export, or show the ports to connect on a filter."""
import argparse
from pathlib import Path
import sys

from gps_runtime import Pipeline


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('library', type=Path)
    parser.add_argument('settings', nargs='*', metavar='name=value')
    args = parser.parse_args()
    with Pipeline(args.library) as pipe:
        print(f'Loaded {pipe.manifest.name} v{pipe.manifest.version}')
        for setting in args.settings:
            name, sep, value = setting.partition('=')
            if not sep or name not in pipe.parameters:
                parser.error('Use name=value. Parameters: ' + ', '.join(pipe.parameters))
            pipe.set_param(name, value)
        if pipe.manifest.ports:
            for port in pipe.manifest.ports:
                operation = 'push_frame' if port.direction == 'sink' else 'read_frame'
                print(f'Use {operation} on {port.name}')
            return
        pipe.start()
        pipe.wait_for_eos(timeout_ms=10000)
        print(pipe.metrics())


if __name__ == '__main__':
    try:
        main()
    except (OSError, RuntimeError, ValueError) as error:
        sys.exit(str(error))

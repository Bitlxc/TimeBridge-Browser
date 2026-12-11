"""Verify registered-VM recovery is path-scoped and globally rate limited."""
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
import threading
import time
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools' / 'auto_debug'))
from server import Coordinator


class TwoJobs:
    def __init__(self, service, second):
        self.service = service
        self.second = second
        self.waits = 0

    def wait(self, _):
        self.waits += 1
        if self.waits == 2:
            self.service.last['vm'] = (self.second, 'run', time.monotonic() - 1000, 'fresh-heartbeat')
            return False
        return self.waits > 2


def main():
    with TemporaryDirectory(prefix='tb-watchdog-') as temp:
        root = Path(temp)
        device = root / 'vm'
        device.mkdir()
        first = device / ('J0000001-' + '1' * 32)
        second = device / ('J0000002-' + '2' * 32)
        first.mkdir()
        second.mkdir()
        vmx = root / 'registered.vmx'
        vmx.touch()
        with Coordinator(('127.0.0.1', 0), root) as service:
            service.last['vm'] = (first, 'run', time.monotonic() - 1000, 'initial-heartbeat')
            stop = TwoJobs(service, second)
            calls = []

            def fake_run(args, **kwargs):
                calls.append(args[1])
                if args[1] == 'list':
                    return subprocess.CompletedProcess(args, 0, stdout=f'Total running VMs: 1\n{vmx}\n')
                return subprocess.CompletedProcess(args, 0, stdout='')

            with patch('server.subprocess.run', side_effect=fake_run):
                service.watchdog('vm', root / 'vmrun.exe', vmx, 90, stop)

            assert calls.count('reset') == 1, calls
            assert (first / 'reset.json').is_file()
            assert not (second / 'reset.json').exists()
            assert (device / 'reset-cooldown.json').is_file()
            print('PASS: exact registered VM reset once; cooldown survives across tasks')


if __name__ == '__main__':
    main()

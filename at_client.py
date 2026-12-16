"""Small synchronous AT client with a bounded response deadline."""
import logging
import time
from dataclasses import dataclass

@dataclass
class Response:
    lines: list[str]
    status: str
    elapsed_ms: int

class ATClient:
    def __init__(self, port=None, baudrate=115200, transport=None):
        if transport is None:
            import serial
            transport = serial.Serial(port=None, baudrate=baudrate, timeout=0.1, write_timeout=2)
            transport.dtr = False
            transport.rts = False
            transport.port = port
            transport.open()
        self.serial = transport
        self.synchronised = True
        self.log = logging.getLogger('at')

    def close(self):
        self.serial.close()

    def command(self, command, timeout=3):
        if not self.synchronised:
            raise RuntimeError('Serial session timed out; reopen before sending commands')
        if not command.startswith('AT') or any(c in command for c in '\r\n'):
            raise ValueError('Expected one AT command')
        self.log.info('TX %s', command)
        start = time.monotonic()
        self.serial.write((command + '\r\n').encode('ascii'))
        lines, pending = [], bytearray()
        while time.monotonic() - start < timeout:
            chunk = self.serial.readline()
            pending.extend(chunk)
            while b'\n' in pending:
                raw, _, rest = pending.partition(b'\n')
                pending = bytearray(rest)
                line = raw.decode('utf-8', errors='replace').strip()
                if not line:
                    continue
                self.log.info('RX %s', line)
                if line == command:
                    continue
                if line in ('OK', 'ERROR') or line.startswith(('+CME ERROR:', '+CMS ERROR:')):
                    return Response(lines, line, int((time.monotonic()-start)*1000))
                lines.append(line)
        if pending:
            self.log.warning('Partial RX %r', pending)
        self.synchronised = False
        self.log.warning('TIMEOUT; stop or resynchronise before another command')
        return Response(lines, 'TIMEOUT', int((time.monotonic()-start)*1000))

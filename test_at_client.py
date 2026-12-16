from collections import deque
from at_client import ATClient

class FakeSerial:
    def __init__(self, chunks): self.chunks=deque(chunks); self.written=[]
    def write(self, data): self.written.append(data)
    def readline(self): return self.chunks.popleft() if self.chunks else b''
    def close(self): pass

def test_multiline_and_echo():
    fake=FakeSerial([b'AT+GMR\r\n', b'+GMR: demo\r\n', b'O', b'K\r\n'])
    result=ATClient(transport=fake).command('AT+GMR')
    assert result.status=='OK' and result.lines==['+GMR: demo']
    assert fake.written==[b'AT+GMR\r\n']

def test_error():
    assert ATClient(transport=FakeSerial([b'ERROR\r\n'])).command('AT+INVALID').status=='ERROR'

def test_timeout():
    assert ATClient(transport=FakeSerial([])).command('AT', timeout=.01).status=='TIMEOUT'

def test_cme_error():
    assert ATClient(transport=FakeSerial([b'+CME ERROR: 10\r\n'])).command('AT').status=='+CME ERROR: 10'

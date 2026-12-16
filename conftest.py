import logging
from pathlib import Path
import pytest
from at_client import ATClient

def pytest_addoption(parser):
    parser.addoption('--port', default=None)
    parser.addoption('--broker', default=None)
    parser.addoption('--mqtt-port', type=int, default=1884)

@pytest.fixture(scope='session')
def dut(pytestconfig):
    port = pytestconfig.getoption('--port')
    if not port:
        pytest.skip('Specify --port COMx for hardware tests')
    Path('reports').mkdir(exist_ok=True)
    handler = logging.FileHandler('reports/uart.log', mode='w', encoding='utf-8')
    handler.setFormatter(logging.Formatter('%(asctime)s %(message)s'))
    logger = logging.getLogger('at'); logger.setLevel(logging.INFO); logger.addHandler(handler)
    client = None
    try:
        client = ATClient(port)
        yield client
    finally:
        if client: client.close()
        logger.removeHandler(handler); handler.close()

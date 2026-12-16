"""Hardware validation: run with --port COMx and optionally --broker IP."""
import ipaddress
import queue
import uuid
import pytest


def send(dut, command, expected='OK'):
    response = dut.command(command)
    if response.status == 'TIMEOUT':
        pytest.exit(f'{command}: timeout; serial session needs resynchronisation', returncode=1)
    assert response.status == expected, (command, response)
    return response.lines


def value(dut, command, prefix):
    lines = send(dut, command)
    matches = [line[len(prefix):].strip() for line in lines if line.startswith(prefix)]
    assert len(matches) == 1, lines
    return matches[0]


def test_communication(dut):
    send(dut, 'AT')


def test_identity(dut):
    assert value(dut, 'ATI', '+ID:') == 'IoT Monitor ESP32'


def test_firmware(dut):
    assert value(dut, 'AT+GMR', '+GMR:') == 'AT-demo-1.0'


def test_temperature(dut):
    assert -40 <= float(value(dut, 'AT+TEMP?', '+TEMP:')) <= 125


def test_humidity(dut):
    assert 0 <= float(value(dut, 'AT+HUM?', '+HUM:')) <= 100


def test_wifi(dut):
    assert value(dut, 'AT+WIFI?', '+WIFI:') == 'CONNECTED'
    assert not ipaddress.ip_address(value(dut, 'AT+IP?', '+IP:')).is_unspecified
    assert -127 <= int(value(dut, 'AT+RSSI?', '+RSSI:')) <= 0


def test_mqtt(dut):
    assert value(dut, 'AT+MQTT?', '+MQTT:') == 'CONNECTED'


def test_interval(dut):
    original = int(value(dut, 'AT+INTERVAL?', '+INTERVAL:'))
    if not 1 <= original <= 3600:
        pytest.skip('Original interval outside demo setter range')
    target = 10 if original != 10 else 11
    try:
        send(dut, f'AT+INTERVAL={target}')
        assert int(value(dut, 'AT+INTERVAL?', '+INTERVAL:')) == target
    finally:
        # If communication has timed out, pytest exits; reboot restores flash settings.
        if dut.synchronised:
            send(dut, f'AT+INTERVAL={original}')


@pytest.mark.parametrize('invalid', ['AT+INVALID', 'AT+INTERVAL=0', 'AT+INTERVAL=-5', 'AT+INTERVAL=3601', 'AT+INTERVAL=abc'])
def test_negative(dut, invalid):
    before = value(dut, 'AT+INTERVAL?', '+INTERVAL:')
    send(dut, invalid, 'ERROR')
    assert value(dut, 'AT+INTERVAL?', '+INTERVAL:') == before


def test_mqtt_delivery(dut, pytestconfig):
    host = pytestconfig.getoption('--broker')
    if not host:
        pytest.skip('Specify --broker IP for end-to-end verification')
    import paho.mqtt.client as mqtt
    messages, subscribed = queue.Queue(), queue.Queue()
    token = uuid.uuid4().hex
    client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2)
    client.on_subscribe = lambda c,u,mid,reasons,props: subscribed.put(all(not r.is_failure for r in reasons))
    client.on_message = lambda c,u,msg: messages.put((msg.topic, msg.payload, msg.retain))
    client.connect(host, pytestconfig.getoption('--mqtt-port'), 15)
    client.loop_start()
    try:
        client.subscribe('iotmonitor/test/echo')
        assert subscribed.get(timeout=5), 'Subscription rejected'
        send(dut, 'AT+MQTTPUB=' + token)
        import time
        deadline = time.monotonic() + 5
        while time.monotonic() < deadline:
            try:
                topic, payload, retained = messages.get(timeout=max(0.01, deadline-time.monotonic()))
            except queue.Empty:
                break
            if topic == 'iotmonitor/test/echo' and payload == token.encode() and not retained:
                return
        pytest.fail('Unique payload not received by independent MQTT subscriber')
    finally:
        client.disconnect(); client.loop_stop()

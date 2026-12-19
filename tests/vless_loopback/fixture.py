"""Local fixture for the C3 TLS client. Preparation builds an isolated test project only."""
import argparse
import os
import shutil
import ssl
import struct
import time
from datetime import datetime, timedelta, timezone
from pathlib import Path

BASE = Path(__file__).resolve().parent
ROOT = BASE.parents[1]
LAB = ROOT / '.jarvice/vless-lab'


def prepare():
    from cryptography import x509
    from cryptography.hazmat.primitives import hashes, serialization as ser
    from cryptography.hazmat.primitives.asymmetric import ec
    from cryptography.x509.oid import NameOID

    os.umask(0o077)
    src = LAB / 'src'
    src.mkdir(parents=True, exist_ok=True)
    (LAB / 'platformio.ini').write_text("""[env:loopback]
platform = espressif32@6.12.0
framework = arduino
board = esp32-c3-devkitm-1
build_flags = -DARDUINO_USB_MODE=1 -DARDUINO_USB_CDC_ON_BOOT=1 -DCORE_DEBUG_LEVEL=0
""")
    shutil.copy(BASE / 'main.cpp', src)
    for name in ('vpn_profile.h', 'vless.h'):
        shutil.copy(ROOT / 'ESP32Station/include' / name, src)
    # Only replace the allowed destination in this test copy. No public network is used.
    code = (ROOT / 'ESP32Station/src/vless_tls.h').read_text()
    (src / 'vless_tls.h').write_text(code.replace('api.openai.com', 'origin.test'))
    ca_key = ec.generate_private_key(ec.SECP256R1())
    issuer = x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, 'Fixture CA')])
    public = ca_key.public_key().public_bytes(ser.Encoding.DER, ser.PublicFormat.SubjectPublicKeyInfo)
    name = issuer.public_bytes()
    bundle = struct.pack('>HHH', 1, len(name), len(public)) + name + public
    (src / 'fixture.h').write_text('const uint8_t fixture_ca[]={' + ','.join(map(str, bundle))
                                   + '};\nconst time_t fixture_epoch=' + str(int(time.time())) + ';\n')
    now = datetime.now(timezone.utc)
    for host in ('proxy.test', 'origin.test', 'wrong.test'):
        key = ec.generate_private_key(ec.SECP256R1())
        cert = (x509.CertificateBuilder().subject_name(x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, host)]))
                .issuer_name(issuer).public_key(key.public_key()).serial_number(x509.random_serial_number())
                .not_valid_before(now - timedelta(days=1)).not_valid_after(now + timedelta(days=1))
                .add_extension(x509.SubjectAlternativeName([x509.DNSName(host)]), critical=False)
                .sign(ca_key, hashes.SHA256()))
        (LAB / (host + '.pem')).write_bytes(cert.public_bytes(ser.Encoding.PEM)
            + key.private_bytes(ser.Encoding.PEM, ser.PrivateFormat.PKCS8, ser.NoEncryption()))


def context(name):
    c = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    c.load_cert_chain(LAB / (name + '.pem'))
    return c


def test(serial_port, mode):
    serial_port.reset_input_buffer()
    outer_in, outer_out, inner_in, inner_out = (ssl.MemoryBIO() for _ in range(4))
    outer = context('wrong.test' if mode == 'outer' else 'proxy.test').wrap_bio(outer_in, outer_out, server_side=True)
    inner = context('wrong.test' if mode == 'inner' else 'origin.test').wrap_bio(inner_in, inner_out, server_side=True)
    expected = bytes.fromhex('000123456789abcdef0123456789abcdef000101bb020b') + b'origin.test'
    header, request = bytearray(), bytearray()
    responded = False
    serial_port.write(b'T')
    end = time.monotonic() + 44
    begun = False
    while time.monotonic() < end:
        line = serial_port.readline()
        if line.startswith(b'BEGIN'):
            begun = True
        if not line and not begun:
            serial_port.write(b'T')
        if begun and line.startswith(b'DONE '):
            print(mode, line.decode().strip(), 'header', len(header), 'response', responded, flush=True)
            assert (line.split()[1:3] == ([b'1', b'1'] if mode == 'ok' else [b'0', b'0']))
            assert responded == (mode == 'ok')
            assert (len(header) == 0) == (mode == 'outer')
            if mode != 'ok':
                assert not request
            return
        if not line.startswith(b'FRAME '):
            continue
        n = int(line.split()[1])
        raw = serial_port.read(n)
        assert len(raw) == n
        outer_in.write(raw)
        try:
            outer.do_handshake()
            while True:
                chunk = outer.read(8192)
                if not chunk:
                    break
                if len(header) < len(expected):
                    part = len(expected) - len(header)
                    header.extend(chunk[:part])
                    assert expected.startswith(header)
                    chunk = chunk[part:]
                    if len(header) == len(expected):
                        outer.write(b'\0')
                        outer.write(b'\2xy')
                if chunk:
                    inner_in.write(chunk)
                    try:
                        inner.do_handshake()
                        while True:
                            data = inner.read(8192)
                            if not data:
                                break
                            request.extend(data)
                            if request.endswith(b'\r\n\r\nfixture') and not responded:
                                assert request.startswith(b'POST /ping HTTP/1.1\r\nHost: origin.test\r\n')
                                assert b'\r\nAuthorization: Bearer fixture\r\n' in request
                                inner.write(b'HTTP/1.1 200 OK\r\nTransfer-Encoding: chu')
                                inner.write(b'nked\r\n\r\n4\r\ntest\r\n7\r\n passed\r\n0\r\n\r\n')
                                responded = True
                    except ssl.SSLWantReadError:
                        pass
                    while inner_out.pending:
                        outer.write(inner_out.read())
        except ssl.SSLWantReadError:
            pass
        except ssl.SSLError:
            if mode == 'ok':
                raise
        while outer_out.pending:
            payload = outer_out.read(1024)
            frame = struct.pack('>H', len(payload)) + payload
            for pos in range(0, len(frame), 48):
                serial_port.write(frame[pos:pos+48])
                time.sleep(.002)
    raise TimeoutError((mode,begun,len(header),len(request),responded))


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--port')
    args = parser.parse_args()
    if args.port:
        import serial
        with serial.Serial(args.port, 115200, timeout=2) as device:
            time.sleep(.3)
            for mode in ('ok', 'inner', 'outer'):
                test(device, mode)
                time.sleep(1.3)
    else:
        prepare()

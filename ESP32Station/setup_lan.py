"""Issue a per-board TLS leaf and independent audio secret. Never export the board key."""
import datetime as dt
import ipaddress
import json
import os
from pathlib import Path
import secrets
import sys

from cryptography import x509
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec
from cryptography.x509.oid import NameOID, ExtendedKeyUsageOID

root = Path(__file__).resolve().parent
local = root.parent / ".jarvice"
header = root / "include/lan_private.h"
config = local / "audio-node.json"
os.umask(0o077)
address = ipaddress.IPv4Address(sys.argv[1])
if not address.is_private or address.is_loopback:
    raise SystemExit("Use a private LAN address")
local.mkdir(exist_ok=True)
if header.exists() or config.exists():
    raise SystemExit("Existing deployment. Reuse it or back it up first.")
key = ec.generate_private_key(ec.SECP256R1())
name = x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, "jarvice.local")])
now = dt.datetime.now(dt.timezone.utc)
cert = (x509.CertificateBuilder().subject_name(name).issuer_name(name)
        .public_key(key.public_key()).serial_number(x509.random_serial_number())
        .not_valid_before(now - dt.timedelta(days=1)).not_valid_after(now + dt.timedelta(days=360))
        .add_extension(x509.SubjectAlternativeName([x509.DNSName("jarvice.local"),
                                                    x509.IPAddress(address)]), critical=False)
        .add_extension(x509.BasicConstraints(ca=False, path_length=None), critical=True)
        .add_extension(x509.ExtendedKeyUsage([ExtendedKeyUsageOID.SERVER_AUTH]), critical=False)
        .sign(key, hashes.SHA256()))
pem = serialization.Encoding.PEM
audio = secrets.token_bytes(32)
header.write_text('#pragma once\nstatic const char lanCert[]=R"tls(' + cert.public_bytes(pem).decode()
                  + ')tls";\nstatic const char lanKey[]=R"tls('
                  + key.private_bytes(pem, serialization.PrivateFormat.TraditionalOpenSSL,
                                      serialization.NoEncryption()).decode()
                  + ')tls";\nstatic const uint8_t audioKey[32]={' + ','.join(map(str, audio)) + '};\n')
(local / 'jarvice.crt').write_bytes(cert.public_bytes(pem))
(local / 'jarvice.sha256').write_text(cert.fingerprint(hashes.SHA256()).hex() + '\n')
config.write_text(json.dumps(dict(key=audio.hex(), host="jarvice.local", fallback=str(address),
                                  id=secrets.token_hex(5), name="Mac", allow_input=True), indent=2))

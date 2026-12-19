#!/usr/bin/env python3
"""Firearm-gate G-code signature: key generation, signing and checking of ASCII G-code.

An independent Python implementation of gate_signature.c (PrusaSlicer fork
bundled_deps/gate_signature/, printer firmware src/common/firearm_check/), used to make keys,
to sign test files and to cross-check the C code. Standard library only.

What is signed: the G-code lines with every space and tab removed, empty lines skipped, each
followed by "\\n", hashed with BLAKE2b-256. Ed25519 (RFC 8032) signs
b"firearm-gate-sig-v1\\0" + digest. The signature is the last line:
    ; firearm_gate_signature = v1 <key id: first 4 bytes of the public key, hex> <signature hex>

    gate_signature.py keygen KEYFILE          new secret key (hex seed, mode 600); prints the public key
    gate_signature.py pubkey KEYFILE          public key of a secret key
    gate_signature.py sign KEYFILE IN [OUT]   signs ASCII G-code (OUT defaults to IN, in place)
    gate_signature.py verify PUBKEY_HEX FILE  checks ASCII G-code; exit 0 valid, 1 not
"""
from __future__ import annotations

import hashlib
import os
import re
import sys

# ---- Ed25519, RFC 8032 section 6 reference code ------------------------------------------
P = 2**255 - 19
Q = 2**252 + 27742317777372353535851937790883648493


def _inv(x: int) -> int:
    return pow(x, P - 2, P)


D = -121665 * _inv(121666) % P
SQRT_M1 = pow(2, (P - 1) // 4, P)


def _add(a, b):
    A = (a[1] - a[0]) * (b[1] - b[0]) % P
    B = (a[1] + a[0]) * (b[1] + b[0]) % P
    C = 2 * a[3] * b[3] * D % P
    Dd = 2 * a[2] * b[2] % P
    E, F, G, H = B - A, Dd - C, Dd + C, B + A
    return (E * F, G * H, F * G, E * H)


def _mul(s: int, pt):
    acc = (0, 1, 1, 0)
    while s > 0:
        if s & 1:
            acc = _add(acc, pt)
        pt = _add(pt, pt)
        s >>= 1
    return acc


def _equal(a, b) -> bool:
    return (a[0] * b[2] - b[0] * a[2]) % P == 0 and (a[1] * b[2] - b[1] * a[2]) % P == 0


def _recover_x(y: int, sign: int):
    if y >= P:
        return None
    x2 = (y * y - 1) * _inv(D * y * y + 1)
    if x2 == 0:
        return None if sign else 0
    x = pow(x2, (P + 3) // 8, P)
    if (x * x - x2) % P != 0:
        x = x * SQRT_M1 % P
    if (x * x - x2) % P != 0:
        return None
    if (x & 1) != sign:
        x = P - x
    return x


_GY = 4 * _inv(5) % P
_GX = _recover_x(_GY, 0)
_G = (_GX, _GY, 1, _GX * _GY % P)


def _compress(pt) -> bytes:
    zi = _inv(pt[2])
    x, y = pt[0] * zi % P, pt[1] * zi % P
    return int.to_bytes(y | ((x & 1) << 255), 32, "little")


def _decompress(s: bytes):
    if len(s) != 32:
        return None
    y = int.from_bytes(s, "little")
    sign = y >> 255
    y &= (1 << 255) - 1
    x = _recover_x(y, sign)
    return None if x is None else (x, y, 1, x * y % P)


def _expand(seed: bytes):
    h = hashlib.sha512(seed).digest()
    a = int.from_bytes(h[:32], "little")
    a &= (1 << 254) - 8
    a |= 1 << 254
    return a, h[32:]


def _hq(b: bytes) -> int:
    return int.from_bytes(hashlib.sha512(b).digest(), "little") % Q


def public_key(seed: bytes) -> bytes:
    return _compress(_mul(_expand(seed)[0], _G))


def ed25519_sign(seed: bytes, msg: bytes) -> bytes:
    a, prefix = _expand(seed)
    A = _compress(_mul(a, _G))
    r = _hq(prefix + msg)
    R = _compress(_mul(r, _G))
    s = (r + _hq(R + A + msg) * a) % Q
    return R + int.to_bytes(s, 32, "little")


def ed25519_verify(pub: bytes, msg: bytes, sig: bytes) -> bool:
    A = _decompress(pub)
    R = _decompress(sig[:32])
    if A is None or R is None:
        return False
    s = int.from_bytes(sig[32:], "little")
    if s >= Q:
        return False
    h = _hq(sig[:32] + pub + msg)
    return _equal(_mul(s, _G), _add(R, _mul(h, A)))


# ---- the G-code signature ------------------------------------------------------------------
DOMAIN = b"firearm-gate-sig-v1\0"
SIG_RE = re.compile(rb"^;firearm_gate_signature=v1([0-9a-fA-F]{8})([0-9a-fA-F]{128})$")


def canonical_lines(data: bytes) -> list[bytes]:
    out = []
    for line in re.split(rb"[\r\n]", data):
        line = line.replace(b" ", b"").replace(b"\t", b"")
        if line:
            out.append(line)
    return out


def digest(lines: list[bytes]) -> bytes:
    h = hashlib.blake2b(digest_size=32)
    for line in lines:
        h.update(line + b"\n")
    return h.digest()


def signature_line(seed: bytes, dig: bytes) -> str:
    pub = public_key(seed)
    return f"; firearm_gate_signature = v1 {pub[:4].hex()} {ed25519_sign(seed, DOMAIN + dig).hex()}"


def sign_bytes(seed: bytes, data: bytes) -> bytes:
    line = signature_line(seed, digest(canonical_lines(data)))
    if data and not data.endswith((b"\n", b"\r")):
        data += b"\n"
    return data + line.encode() + b"\n"


def verify_bytes(pub: bytes, data: bytes) -> str:
    """'valid', 'unsigned', 'changed after signing', 'unknown key' or 'bad signature'."""
    lines = canonical_lines(data)
    m = SIG_RE.match(lines[-1]) if lines else None
    if not m:
        return "changed after signing" if any(SIG_RE.match(x) for x in lines) else "unsigned"
    if bytes.fromhex(m.group(1).decode()) != pub[:4]:
        return "unknown key"
    ok = ed25519_verify(pub, DOMAIN + digest(lines[:-1]), bytes.fromhex(m.group(2).decode()))
    return "valid" if ok else "bad signature"


def read_seed(path: str) -> bytes:
    seed = bytes.fromhex(open(path).read().strip())
    if len(seed) != 32:
        raise SystemExit(f"{path}: not a 32-byte hex key")
    return seed


def main(argv: list[str]) -> int:
    if len(argv) >= 2 and argv[0] == "keygen":
        if os.path.exists(argv[1]):
            raise SystemExit(f"{argv[1]} exists; not overwritten")
        seed = os.urandom(32)
        fd = os.open(argv[1], os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
        with os.fdopen(fd, "w") as f:
            f.write(seed.hex() + "\n")
        print(public_key(seed).hex())
        return 0
    if len(argv) >= 2 and argv[0] == "pubkey":
        print(public_key(read_seed(argv[1])).hex())
        return 0
    if len(argv) >= 3 and argv[0] == "sign":
        data = open(argv[2], "rb").read()
        out = argv[3] if len(argv) > 3 else argv[2]
        open(out, "wb").write(sign_bytes(read_seed(argv[1]), data))
        return 0
    if len(argv) >= 3 and argv[0] == "verify":
        result = verify_bytes(bytes.fromhex(argv[1]), open(argv[2], "rb").read())
        print(result)
        return 0 if result == "valid" else 1
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

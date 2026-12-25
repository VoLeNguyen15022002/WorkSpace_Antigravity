#!/usr/bin/env python3
"""Zero-dependency PC bench companion for VinFast DoIP/UDS OTA & Wokwi simulation.

Modes:
  --mode server       HTTP 206 Range-GET server serving /manifest.bin (120 B) & /firmware.bin.
  --mode doip-client  Scenario W1 peer: drives full DoIP/UDS OTA to EcuOtaAgent via localhost:13400.
  --mode mock-ecu     Scenario W2 peer: UDP 13400 discovery + TCP 13400 mock DoIP/UDS ECU + HTTP 206.

Zero hardcoded secrets or private keys:
  - Pass --uds27-key-hex or env VF_UDS27_KEY_HEX for SecurityAccess (0x27) HMAC-SHA256.
  - Ephemeral dev signature (--ephemeral-dev-sig) is strictly BENCH/SIMULATION ONLY.
  - Real ECDSA-P256 signing uses runtime --openssl-ecdsa-key <path.pem> (never committed).
"""

from __future__ import annotations

import argparse
import hashlib
import hmac
import os
import re
import secrets
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import zlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from typing import Optional, Tuple

DOIP_VER = 0x03
DOIP_VER_INV = 0xFC
DOIP_HDR_BYTES = 8
DOIP_PT_VEH_ID_REQ = 0x0001
DOIP_PT_VEH_ANN = 0x0004
DOIP_PT_ROUTING_REQ = 0x0005
DOIP_PT_ROUTING_RESP = 0x0006
DOIP_PT_DIAG_MSG = 0x8001
DOIP_PT_DIAG_POS_ACK = 0x8002
DOIP_RA_SUCCESS = 0x10

MANIFEST_MAGIC = 0x56464F31  # "VFO1"
MANIFEST_VERSION = 1
MANIFEST_BYTES = 120
MAX_CHUNK_BYTES = 1024
DEFAULT_ECU_ADDR = 0x0100
DEFAULT_TESTER_ADDR = 0x0E00
RANGE_RE = re.compile(r"^bytes=(\d+)-(\d+)$")


def der_ecdsa_to_raw64(der: bytes) -> bytes:
    """Converts ASN.1 DER ECDSA signature (r, s) to fixed 64-byte raw (r || s)."""
    if len(der) < 8 or der[0] != 0x30:
        raise ValueError("Invalid DER SEQUENCE header")
    idx = 2
    if der[1] & 0x80:
        nbytes = der[1] & 0x7F
        idx = 2 + nbytes
    if der[idx] != 0x02:
        raise ValueError("Missing DER INTEGER r")
    r_len = der[idx + 1]
    r = der[idx + 2 : idx + 2 + r_len].lstrip(b"\x00")
    idx = idx + 2 + r_len
    if der[idx] != 0x02:
        raise ValueError("Missing DER INTEGER s")
    s_len = der[idx + 1]
    s = der[idx + 2 : idx + 2 + s_len].lstrip(b"\x00")
    if len(r) > 32 or len(s) > 32:
        raise ValueError("ECDSA P-256 coordinate exceeds 32 bytes")
    return r.rjust(32, b"\x00") + s.rjust(32, b"\x00")


def sign_digest_openssl_ecdsa(digest32: bytes, key_pem_path: str) -> bytes:
    """Signs a 32-byte SHA-256 digest via system openssl (zero keys in repo)."""
    with tempfile.NamedTemporaryFile(delete=False) as tf:
        tf.write(digest32)
        digest_path = tf.name
    try:
        proc = subprocess.run(
            ["openssl", "pkeyutl", "-sign", "-inkey", key_pem_path, "-in", digest_path],
            check=True,
            capture_output=True,
        )
        return der_ecdsa_to_raw64(proc.stdout)
    finally:
        if os.path.exists(digest_path):
            os.unlink(digest_path)


def build_manifest(
    firmware: bytes,
    security_version: int = 1,
    target_ecu_addr: int = DEFAULT_ECU_ADDR,
    openssl_key_pem: Optional[str] = None,
    ephemeral_key: Optional[bytes] = None,
) -> bytes:
    """Builds exact 120-byte big-endian CRC-protected OTA manifest matching manifest_codec.cpp."""
    if not firmware:
        raise ValueError("Firmware payload must be non-empty")
    digest = hashlib.sha256(firmware).digest()
    if openssl_key_pem:
        sig = sign_digest_openssl_ecdsa(digest, openssl_key_pem)
    else:
        key = ephemeral_key if ephemeral_key is not None else secrets.token_bytes(32)
        sig_a = hmac.new(key, digest + b"\x01", hashlib.sha256).digest()
        sig_b = hmac.new(key, digest + b"\x02", hashlib.sha256).digest()
        sig = sig_a + sig_b

    header = struct.pack(
        ">IHHIIHH32s64s",
        MANIFEST_MAGIC,
        MANIFEST_VERSION,
        target_ecu_addr,
        len(firmware),
        security_version,
        64,
        0,
        digest,
        sig,
    )
    assert len(header) == 116
    crc = zlib.crc32(header) & 0xFFFFFFFF
    return header + struct.pack(">I", crc)


def encode_doip(payload_type: int, payload: bytes) -> bytes:
    return struct.pack(">BBHI", DOIP_VER, DOIP_VER_INV, payload_type, len(payload)) + payload


def encode_doip_diag(sa: int, ta: int, uds: bytes) -> bytes:
    return encode_doip(DOIP_PT_DIAG_MSG, struct.pack(">HH", sa, ta) + uds)


def recv_exact(sock: socket.socket, n: int) -> bytes:
    buf = bytearray()
    while len(buf) < n:
        chunk = sock.recv(n - len(buf))
        if not chunk:
            raise ConnectionError("Socket closed while reading DoIP frame")
        buf.extend(chunk)
    return bytes(buf)


def recv_doip(sock: socket.socket) -> Tuple[int, bytes]:
    hdr = recv_exact(sock, DOIP_HDR_BYTES)
    ver, inv, ptype, plen = struct.unpack(">BBHI", hdr)
    if ver != DOIP_VER or inv != DOIP_VER_INV:
        raise ValueError(f"Invalid DoIP header version: {ver:#x}/{inv:#x}")
    if plen > 2048:
        raise ValueError(f"Oversize DoIP payload: {plen}")
    payload = recv_exact(sock, plen) if plen > 0 else b""
    return ptype, payload


def parse_range_header(hdr: Optional[str], total_len: int) -> Optional[Tuple[int, int]]:
    if hdr is None:
        return None
    m = RANGE_RE.match(hdr.strip())
    if not m:
        raise ValueError("Malformed Range header")
    start = int(m.group(1))
    end = int(m.group(2))
    if start > end or end >= total_len:
        raise ValueError("Range out of bounds")
    return start, end


def make_http_handler(manifest: bytes, firmware: bytes, require_range: bool = False):
    class CampaignHandler(BaseHTTPRequestHandler):
        def log_message(self, fmt: str, *args) -> None:
            print(f"[HTTP] {self.address_string()} {fmt % args}", flush=True)

        def do_GET(self) -> None:
            if self.path == "/manifest.bin":
                self.send_response(200)
                self.send_header("Content-Type", "application/octet-stream")
                self.send_header("Content-Length", str(len(manifest)))
                self.end_headers()
                self.wfile.write(manifest)
                return

            if self.path == "/firmware.bin":
                range_hdr = self.headers.get("Range")
                if range_hdr is None:
                    if require_range:
                        self.send_error(400, "Range header required")
                        return
                    self.send_response(200)
                    self.send_header("Accept-Ranges", "bytes")
                    self.send_header("Content-Length", str(len(firmware)))
                    self.end_headers()
                    self.wfile.write(firmware)
                    return
                try:
                    bounds = parse_range_header(range_hdr, len(firmware))
                    assert bounds is not None
                    start, end = bounds
                except ValueError:
                    self.send_response(416)
                    self.send_header("Content-Range", f"bytes */{len(firmware)}")
                    self.end_headers()
                    return
                chunk = firmware[start : end + 1]
                self.send_response(206)
                self.send_header("Accept-Ranges", "bytes")
                self.send_header("Content-Range", f"bytes {start}-{end}/{len(firmware)}")
                self.send_header("Content-Length", str(len(chunk)))
                self.end_headers()
                self.wfile.write(chunk)
                return

            self.send_error(404, "Not found")

    return CampaignHandler


def _start_udp_discovery_responder(bind_ip: str, udp_port: int, ecu_addr: int) -> threading.Thread:
    def serve() -> None:
        sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        sock.bind((bind_ip, udp_port))
        print(f"[MOCK-ECU] UDP discovery listening on {bind_ip}:{udp_port}", flush=True)
        vin = b"VFOTAESP32C3POC01"
        eid = b"\x02\x00\x00\x00\x01\x00"
        gid = b"\x02\x00\x00\x00\x00\x01"
        ann = vin + struct.pack(">H", ecu_addr) + eid + gid + b"\x00"
        while True:
            data, addr = sock.recvfrom(256)
            if len(data) >= DOIP_HDR_BYTES:
                ver, inv, ptype, _ = struct.unpack(">BBHI", data[:DOIP_HDR_BYTES])
                if ver == DOIP_VER and inv == DOIP_VER_INV and ptype == DOIP_PT_VEH_ID_REQ:
                    sock.sendto(encode_doip(DOIP_PT_VEH_ANN, ann), addr)
                    print(f"[MOCK-ECU] Replied 0x0004 announcement to {addr}", flush=True)

    t = threading.Thread(target=serve, daemon=True)
    t.start()
    return t


def _handle_mock_uds(uds: bytes, state: dict, key_bytes: Optional[bytes]) -> bytes:
    if not uds:
        return b"\x7f\x00\x13"
    sid = uds[0]
    if sid == 0x10 and len(uds) == 2:
        sub = uds[1] & 0x7F
        state["session"] = sub
        return bytes([0x50, sub, 0x00, 0x32, 0x01, 0xF4])
    if sid == 0x3E and len(uds) == 2:
        return b"\x7e\x00"
    if sid == 0x27 and len(uds) >= 2:
        if uds[1] == 0x01:
            seed = secrets.token_bytes(16)
            state["seed"] = seed
            return b"\x67\x01" + seed
        if uds[1] == 0x02 and len(uds) == 34 and state.get("seed"):
            if key_bytes is None:
                return b"\x7f\x27\x35"
            expected = hmac.new(key_bytes, state["seed"], hashlib.sha256).digest()
            if hmac.compare_digest(uds[2:], expected):
                state["unlocked"] = True
                return b"\x67\x02"
            return b"\x7f\x27\x35"
        return b"\x7f\x27\x13"
    if sid == 0x31 and len(uds) >= 4 and uds[1] == 0x01:
        rid = struct.unpack(">H", uds[2:4])[0]
        if rid in (0x0203, 0xFF00, 0xFF01, 0xFF02):
            if rid == 0xFF00:
                state["rx"] = bytearray()
            return bytes([0x71, 0x01]) + uds[2:4] + b"\x00"
        return b"\x7f\x31\x31"
    if sid == 0x34 and len(uds) == 11:
        state["expected_len"] = struct.unpack(">I", uds[7:11])[0]
        state["bsc"] = 1
        return struct.pack(">BBH", 0x74, 0x20, MAX_CHUNK_BYTES + 2)
    if sid == 0x36 and len(uds) >= 3:
        bsc = uds[1]
        if bsc != state.get("bsc", 1):
            return b"\x7f\x36\x73"
        state.setdefault("rx", bytearray()).extend(uds[2:])
        state["bsc"] = (bsc + 1) & 0xFF
        return bytes([0x76, bsc])
    if sid == 0x37:
        return b"\x77"
    if sid == 0x11 and len(uds) == 2:
        return bytes([0x51, uds[1]])
    return bytes([0x7F, sid, 0x11])


def run_mock_ecu(
    bind_ip: str, tcp_port: int, udp_port: int, ecu_addr: int, key_bytes: Optional[bytes]
) -> None:
    _start_udp_discovery_responder(bind_ip, udp_port, ecu_addr)
    srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    srv.bind((bind_ip, tcp_port))
    srv.listen(2)
    print(f"[MOCK-ECU] DoIP TCP listening on {bind_ip}:{tcp_port}", flush=True)
    while True:
        conn, peer = srv.accept()
        print(f"[MOCK-ECU] Accepted TCP peer {peer}", flush=True)
        state: dict = {"session": 1, "unlocked": False, "bsc": 1}
        with conn:
            conn.settimeout(30.0)
            try:
                while True:
                    ptype, payload = recv_doip(conn)
                    if ptype == DOIP_PT_ROUTING_REQ and len(payload) >= 2:
                        sa = struct.unpack(">H", payload[:2])[0]
                        resp = struct.pack(">HHBI", sa, ecu_addr, DOIP_RA_SUCCESS, 0)
                        conn.sendall(encode_doip(DOIP_PT_ROUTING_RESP, resp))
                    elif ptype == DOIP_PT_DIAG_MSG and len(payload) >= 5:
                        sa, ta = struct.unpack(">HH", payload[:4])
                        uds_req = payload[4:]
                        ack = struct.pack(">HHB", ecu_addr, sa, 0x00)
                        conn.sendall(encode_doip(DOIP_PT_DIAG_POS_ACK, ack))
                        uds_resp = _handle_mock_uds(uds_req, state, key_bytes)
                        conn.sendall(encode_doip_diag(ecu_addr, sa, uds_resp))
            except (ConnectionError, socket.timeout, ValueError) as exc:
                print(f"[MOCK-ECU] Peer closed: {exc}", flush=True)


def _uds_exchange(sock: socket.socket, sa: int, ta: int, uds: bytes) -> bytes:
    sock.sendall(encode_doip_diag(sa, ta, uds))
    while True:
        ptype, payload = recv_doip(sock)
        if ptype == DOIP_PT_DIAG_POS_ACK:
            continue
        if ptype == DOIP_PT_DIAG_MSG and len(payload) >= 5:
            resp = payload[4:]
            if len(resp) >= 3 and resp[0] == 0x7F and resp[2] == 0x78:
                print("[DOIP-CLIENT] Received NRC 0x78 ResponsePending; waiting...", flush=True)
                continue
            return resp
        raise RuntimeError(f"Unexpected DoIP frame type={ptype:#x}")


def run_doip_client(
    host: str,
    port: int,
    ecu_addr: int,
    tester_addr: int,
    firmware: bytes,
    manifest: bytes,
    key_bytes: Optional[bytes],
) -> None:
    if key_bytes is None:
        raise SystemExit("ERROR: --uds27-key-hex or env VF_UDS27_KEY_HEX is required for 0x27")
    with socket.create_connection((host, port), timeout=10.0) as sock:
        sock.settimeout(15.0)
        ra = struct.pack(">HBI", tester_addr, 0x00, 0)
        sock.sendall(encode_doip(DOIP_PT_ROUTING_REQ, ra))
        ptype, payload = recv_doip(sock)
        if ptype != DOIP_PT_ROUTING_RESP or len(payload) < 5 or payload[4] != DOIP_RA_SUCCESS:
            raise RuntimeError(f"Routing activation denied: ptype={ptype:#x} payload={payload.hex()}")
        print("[DOIP-CLIENT] Routing activation OK", flush=True)

        def must_pos(uds_req: bytes, exp_sid: int) -> bytes:
            resp = _uds_exchange(sock, tester_addr, ecu_addr, uds_req)
            if not resp or resp[0] != exp_sid:
                raise RuntimeError(f"UDS failure req={uds_req[:4].hex()} resp={resp.hex()}")
            return resp

        must_pos(b"\x10\x03", 0x50)
        must_pos(b"\x31\x01\x02\x03", 0x71)
        must_pos(b"\x10\x02", 0x50)
        seed_resp = must_pos(b"\x27\x01", 0x67)
        seed = seed_resp[2:]
        derived = hmac.new(key_bytes, seed, hashlib.sha256).digest()
        must_pos(b"\x27\x02" + derived, 0x67)
        must_pos(b"\x31\x01\xff\x00", 0x71)
        dl_resp = must_pos(struct.pack(">BBBII", 0x34, 0x00, 0x44, 0, len(firmware)), 0x74)
        max_blk = struct.unpack(">H", dl_resp[2:4])[0]
        chunk_max = min(MAX_CHUNK_BYTES, max_blk - 2)
        bsc = 1
        for off in range(0, len(firmware), chunk_max):
            chunk = firmware[off : off + chunk_max]
            must_pos(bytes([0x36, bsc]) + chunk, 0x76)
            bsc = (bsc + 1) & 0xFF
        must_pos(b"\x37", 0x77)
        must_pos(b"\x31\x01\xff\x01" + manifest, 0x71)
        must_pos(b"\x31\x01\xff\x02", 0x71)
        must_pos(b"\x11\x01", 0x51)
        print("[DOIP-CLIENT] Full DoIP/UDS OTA sequence completed!", flush=True)


def parse_hex_key(raw_hex: Optional[str]) -> Optional[bytes]:
    if not raw_hex:
        return None
    data = bytes.fromhex(raw_hex.strip())
    if len(data) != 32:
        raise ValueError("uds27 key must be 32 bytes (64 hex chars)")
    return data


def main(argv: Optional[list[str]] = None) -> int:
    parser = argparse.ArgumentParser(description="VinFast OTA PC Bench & Wokwi Companion")
    parser.add_argument("--mode", choices=["server", "doip-client", "mock-ecu"], default="server")
    parser.add_argument("--bind", default="0.0.0.0")
    parser.add_argument("--http-port", type=int, default=8000)
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--tcp-port", type=int, default=13400)
    parser.add_argument("--udp-port", type=int, default=13400)
    parser.add_argument("--firmware", default="", help="Path to firmware .bin (else synthetic 2 KiB)")
    parser.add_argument("--security-version", type=int, default=1)
    parser.add_argument("--ecu-addr", type=lambda x: int(x, 0), default=DEFAULT_ECU_ADDR)
    parser.add_argument("--tester-addr", type=lambda x: int(x, 0), default=DEFAULT_TESTER_ADDR)
    parser.add_argument("--openssl-ecdsa-key", default="")
    parser.add_argument("--uds27-key-hex", default=os.environ.get("VF_UDS27_KEY_HEX", ""))
    parser.add_argument("--require-range", action="store_true")
    args = parser.parse_args(argv)

    if args.firmware:
        with open(args.firmware, "rb") as f:
            firmware = f.read()
    else:
        firmware = (b"VF_BENCH_FW_" * 171)[:2048]

    manifest = build_manifest(
        firmware=firmware,
        security_version=args.security_version,
        target_ecu_addr=args.ecu_addr,
        openssl_key_pem=args.openssl_ecdsa_key or None,
    )
    key_bytes = parse_hex_key(args.uds27_key_hex)

    if args.mode == "doip-client":
        run_doip_client(args.host, args.tcp_port, args.ecu_addr, args.tester_addr, firmware, manifest, key_bytes)
        return 0

    handler = make_http_handler(manifest, firmware, require_range=args.require_range)
    httpd = ThreadingHTTPServer((args.bind, args.http_port), handler)
    print(f"[HTTP] Serving manifest ({len(manifest)} B) & firmware ({len(firmware)} B) on {args.bind}:{args.http_port}", flush=True)
    if args.mode == "mock-ecu":
        t = threading.Thread(target=httpd.serve_forever, daemon=True)
        t.start()
        run_mock_ecu(args.bind, args.tcp_port, args.udp_port, args.ecu_addr, key_bytes)
        return 0

    try:
        httpd.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        httpd.server_close()
    return 0


if __name__ == "__main__":
    sys.exit(main())

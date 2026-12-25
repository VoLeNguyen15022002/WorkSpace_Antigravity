"""Unit tests for customer_projects/automotive/vinfast_ota/tools/bench_ota_server.py (TEST-114)."""

from __future__ import annotations

import hashlib
import http.client
import importlib.util
import os
import pathlib
import socket
import struct
import subprocess
import tempfile
import threading
import unittest
import zlib

TOOL_PATH = pathlib.Path(__file__).resolve().parent.parent / "tools" / "bench_ota_server.py"
SPEC = importlib.util.spec_from_file_location("bench_ota_server", TOOL_PATH)
assert SPEC is not None and SPEC.loader is not None
bench = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(bench)


class BenchOtaServerTest(unittest.TestCase):
    def test_manifest_layout_and_crc32(self) -> None:
        fw = b"\xA5" * 1536
        manifest = bench.build_manifest(fw, security_version=3, target_ecu_addr=0x0100, ephemeral_key=b"\x11" * 32)
        self.assertEqual(len(manifest), 120)
        magic, ver, addr, size, sec_ver, sig_len, resv = struct.unpack(">IHHIIHH", manifest[:20])
        self.assertEqual(magic, 0x56464F31)
        self.assertEqual(ver, 1)
        self.assertEqual(addr, 0x0100)
        self.assertEqual(size, len(fw))
        self.assertEqual(sec_ver, 3)
        self.assertEqual(sig_len, 64)
        self.assertEqual(resv, 0)
        self.assertEqual(manifest[20:52], hashlib.sha256(fw).digest())
        expected_crc = zlib.crc32(manifest[:116]) & 0xFFFFFFFF
        actual_crc = struct.unpack(">I", manifest[116:120])[0]
        self.assertEqual(actual_crc, expected_crc)

    def test_http_206_range_and_416_rejection(self) -> None:
        fw = bytes((i % 251) for i in range(2500))
        manifest = bench.build_manifest(fw, ephemeral_key=b"\x22" * 32)
        handler = bench.make_http_handler(manifest, fw, require_range=True)
        httpd = bench.ThreadingHTTPServer(("127.0.0.1", 0), handler)
        port = httpd.server_address[1]
        thread = threading.Thread(target=httpd.serve_forever, daemon=True)
        thread.start()
        try:
            conn = http.client.HTTPConnection("127.0.0.1", port, timeout=5)
            conn.request("GET", "/manifest.bin")
            resp = conn.getresponse()
            self.assertEqual(resp.status, 200)
            self.assertEqual(resp.read(), manifest)

            conn.request("GET", "/firmware.bin", headers={"Range": "bytes=1024-2047"})
            resp = conn.getresponse()
            self.assertEqual(resp.status, 206)
            self.assertEqual(resp.getheader("Content-Range"), "bytes 1024-2047/2500")
            self.assertEqual(resp.read(), fw[1024:2048])

            conn.request("GET", "/firmware.bin", headers={"Range": "bytes=2048-3000"})
            resp = conn.getresponse()
            self.assertEqual(resp.status, 416)
            resp.read()

            conn.request("GET", "/firmware.bin")
            resp = conn.getresponse()
            self.assertEqual(resp.status, 400)
            resp.read()
            conn.close()
        finally:
            httpd.shutdown()
            httpd.server_close()

    def test_doip_client_against_mock_ecu_end_to_end(self) -> None:
        fw = b"WOKWI_TEST_PAYLOAD" * 120
        key = b"\x33" * 32
        manifest = bench.build_manifest(fw, ephemeral_key=key)

        probe_tcp = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        probe_tcp.bind(("127.0.0.1", 0))
        tcp_port = probe_tcp.getsockname()[1]
        probe_tcp.close()

        probe_udp = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        probe_udp.bind(("127.0.0.1", 0))
        udp_port = probe_udp.getsockname()[1]
        probe_udp.close()

        srv_thread = threading.Thread(
            target=bench.run_mock_ecu,
            args=("127.0.0.1", tcp_port, udp_port, 0x0100, key),
            daemon=True,
        )
        srv_thread.start()
        import time

        time.sleep(0.15)
        bench.run_doip_client("127.0.0.1", tcp_port, 0x0100, 0x0E00, fw, manifest, key)

    def test_der_ecdsa_to_raw64(self) -> None:
        r = b"\x80" + b"\x01" * 31
        s = b"\x00\x02" + b"\x03" * 30
        der_r = b"\x02" + bytes([len(b"\x00" + r)]) + b"\x00" + r
        der_s = b"\x02" + bytes([len(s.lstrip(b"\x00"))]) + s.lstrip(b"\x00")
        der = b"\x30" + bytes([len(der_r) + len(der_s)]) + der_r + der_s
        raw = bench.der_ecdsa_to_raw64(der)
        self.assertEqual(len(raw), 64)
        self.assertEqual(raw[:32], r)
        self.assertEqual(raw[32:], s)

    def test_multiphase_firmware_verification_checks(self) -> None:
        fw = bytes(((i * 29 + 7) & 0xFF) for i in range(5376))  # 5 * 1024 + 256 B
        manifest = bench.build_manifest(
            fw, security_version=4, target_ecu_addr=0x0100, ephemeral_key=b"\x44" * 32
        )

        # Phase A: Manifest CRC-32 tamper detection.
        trailer_crc = struct.unpack(">I", manifest[116:120])[0]
        self.assertEqual(trailer_crc, zlib.crc32(manifest[:116]) & 0xFFFFFFFF)
        for tamper_off in (6, 24, 60):
            tampered = bytearray(manifest)
            tampered[tamper_off] ^= 0x01
            self.assertNotEqual(zlib.crc32(bytes(tampered[:116])) & 0xFFFFFFFF, trailer_crc)

        # Phase B: Multi-chunk HTTP 206 streaming & reassembly SHA-256 verification.
        handler = bench.make_http_handler(manifest, fw, require_range=True)
        httpd = bench.ThreadingHTTPServer(("127.0.0.1", 0), handler)
        port = httpd.server_address[1]
        thread = threading.Thread(target=httpd.serve_forever, daemon=True)
        thread.start()
        try:
            conn = http.client.HTTPConnection("127.0.0.1", port, timeout=5)
            reassembled = bytearray()
            offset = 0
            while offset < len(fw):
                end = min(offset + 1024, len(fw)) - 1
                conn.request("GET", "/firmware.bin", headers={"Range": f"bytes={offset}-{end}"})
                resp = conn.getresponse()
                self.assertEqual(resp.status, 206)
                self.assertEqual(resp.getheader("Content-Range"), f"bytes {offset}-{end}/{len(fw)}")
                reassembled.extend(resp.read())
                offset = end + 1
            conn.close()
        finally:
            httpd.shutdown()
            httpd.server_close()

        self.assertEqual(bytes(reassembled), fw)
        self.assertEqual(hashlib.sha256(reassembled).digest(), manifest[20:52])
        bit_flipped = bytearray(reassembled)
        bit_flipped[2048] ^= 0x01
        self.assertNotEqual(hashlib.sha256(bit_flipped).digest(), manifest[20:52])

        # Phase C: Real OpenSSL ECDSA-P256 sign & verify round-trip (ephemeral temp keys).
        def raw64_to_der(raw64: bytes) -> bytes:
            def enc_int(val32: bytes) -> bytes:
                trimmed = val32.lstrip(b"\x00") or b"\x00"
                if trimmed[0] & 0x80:
                    trimmed = b"\x00" + trimmed
                return b"\x02" + bytes([len(trimmed)]) + trimmed

            body = enc_int(raw64[:32]) + enc_int(raw64[32:])
            return b"\x30" + bytes([len(body)]) + body

        with tempfile.TemporaryDirectory() as tmpdir:
            priv_path = os.path.join(tmpdir, "priv.pem")
            pub_path = os.path.join(tmpdir, "pub.pem")
            digest_path = os.path.join(tmpdir, "digest.bin")
            bad_digest_path = os.path.join(tmpdir, "bad_digest.bin")
            sig_path = os.path.join(tmpdir, "sig.der")

            subprocess.run(
                ["openssl", "ecparam", "-name", "prime256v1", "-genkey", "-noout", "-out", priv_path],
                check=True,
                capture_output=True,
            )
            subprocess.run(
                ["openssl", "ec", "-in", priv_path, "-pubout", "-out", pub_path],
                check=True,
                capture_output=True,
            )
            signed_manifest = bench.build_manifest(
                fw, security_version=4, target_ecu_addr=0x0100, openssl_key_pem=priv_path
            )
            self.assertEqual(len(signed_manifest), 120)
            self.assertEqual(
                struct.unpack(">I", signed_manifest[116:120])[0],
                zlib.crc32(signed_manifest[:116]) & 0xFFFFFFFF,
            )
            digest = signed_manifest[20:52]
            raw_sig = signed_manifest[52:116]
            with open(digest_path, "wb") as df:
                df.write(digest)
            bad_digest = bytearray(digest)
            bad_digest[0] ^= 0x01
            with open(bad_digest_path, "wb") as bdf:
                bdf.write(bad_digest)
            with open(sig_path, "wb") as sf:
                sf.write(raw64_to_der(raw_sig))

            ok_proc = subprocess.run(
                [
                    "openssl",
                    "pkeyutl",
                    "-verify",
                    "-pubin",
                    "-inkey",
                    pub_path,
                    "-in",
                    digest_path,
                    "-sigfile",
                    sig_path,
                ],
                capture_output=True,
                check=False,
            )
            self.assertEqual(ok_proc.returncode, 0)

            bad_proc = subprocess.run(
                [
                    "openssl",
                    "pkeyutl",
                    "-verify",
                    "-pubin",
                    "-inkey",
                    pub_path,
                    "-in",
                    bad_digest_path,
                    "-sigfile",
                    sig_path,
                ],
                capture_output=True,
                check=False,
            )
            self.assertNotEqual(bad_proc.returncode, 0)


if __name__ == "__main__":
    unittest.main()

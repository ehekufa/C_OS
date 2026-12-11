import hashlib
import json
import tempfile
import unittest
from pathlib import Path

from tools.cxe import CxeError, HEADER, MAGIC, extract_file, pack_file, verify_package


class CxeContainerTests(unittest.TestCase):
    def setUp(self):
        self.temp_dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp_dir.cleanup)
        self.root = Path(self.temp_dir.name)

    def _round_trip(self, suffix, payload, platform):
        source = self.root / f"sample{suffix}"
        package = self.root / "sample.cxe"
        restored = self.root / f"restored{suffix}"
        source.write_bytes(payload)

        output, manifest = pack_file(source, package, "Sample App")
        self.assertEqual(output, package)
        self.assertEqual(manifest["version"], 2)
        self.assertEqual(manifest["application"]["source_platform"], platform)
        self.assertEqual(manifest["execution"]["target"], platform)
        expected_runtime = {"android": "android-apk", "windows": "windows-exe"}[platform]
        self.assertEqual(manifest["execution"]["runtime"], expected_runtime)
        self.assertEqual(manifest["execution"]["state"], "wrapped-only")
        self.assertEqual(verify_package(package), manifest)
        self.assertEqual(extract_file(package, restored), restored)
        self.assertEqual(restored.read_bytes(), payload)

    def test_apk_round_trip_is_byte_exact(self):
        self._round_trip(".apk", b"PK\x03\x04Android package\x00payload", "android")

    def test_exe_round_trip_is_byte_exact(self):
        self._round_trip(".exe", b"MZ\x90\x00Windows executable\x00payload", "windows")

    def test_native_i386_flat_image_round_trip(self):
        payload = bytes((0xB8, 0x01, 0x00, 0x00, 0x00, 0xCD, 0x80))
        source = self.root / "hello.bin"
        package = self.root / "hello.cxe"
        restored = self.root / "restored.bin"
        source.write_bytes(payload)

        output, manifest = pack_file(source, package)
        self.assertEqual(output, package)
        self.assertEqual(manifest["application"]["source_extension"], ".bin")
        self.assertEqual(manifest["application"]["source_platform"], "native-i386")
        self.assertEqual(manifest["execution"], {
            "target": "native-i386",
            "runtime": "c_os-cpl3",
            "architecture": "i386",
            "state": "sandboxed",
        })
        self.assertEqual(verify_package(package), manifest)
        extract_file(package, restored)
        self.assertEqual(restored.read_bytes(), payload)

    def test_native_i386_image_size_is_bounded(self):
        source = self.root / "empty.bin"
        source.write_bytes(b"")
        with self.assertRaisesRegex(CxeError, "between 1 byte and 1 MiB"):
            pack_file(source, self.root / "empty.cxe")

        source.write_bytes(b"x" * (1024 * 1024 + 1))
        with self.assertRaisesRegex(CxeError, "between 1 byte and 1 MiB"):
            pack_file(source, self.root / "oversized.cxe")

    def test_native_i386_manifest_must_not_claim_wrapped_only(self):
        source = self.root / "app.bin"
        package = self.root / "app.cxe"
        source.write_bytes(b"flat i386")
        pack_file(source, package)

        contents = package.read_bytes()
        magic, version, flags, manifest_size, payload_size, _manifest_hash, payload_hash = HEADER.unpack_from(contents)
        manifest_start = HEADER.size
        manifest = json.loads(contents[manifest_start:manifest_start + manifest_size])
        manifest["execution"]["state"] = "wrapped-only"
        manifest_bytes = json.dumps(manifest, ensure_ascii=False, sort_keys=True,
                                    separators=(",", ":")).encode("utf-8")
        package.write_bytes(HEADER.pack(
            magic, version, flags, len(manifest_bytes), payload_size,
            hashlib.sha256(manifest_bytes).digest(), payload_hash,
        ) + manifest_bytes + contents[manifest_start + manifest_size:])
        with self.assertRaisesRegex(CxeError, "native-i386 packages require"):
            verify_package(package)

    def test_reads_legacy_v1_container(self):
        payload = b"legacy APK payload"
        package = self.root / "legacy.cxe"
        restored = self.root / "legacy-restored.apk"
        manifest = {
            "format": "cxe",
            "version": 1,
            "application": {
                "name": "Legacy",
                "source_file": "legacy.apk",
                "source_extension": ".apk",
                "source_platform": "android",
                "payload_size": len(payload),
                "payload_sha256": hashlib.sha256(payload).hexdigest(),
            },
        }
        manifest_bytes = json.dumps(
            manifest, ensure_ascii=False, sort_keys=True, separators=(",", ":")
        ).encode("utf-8")
        header = HEADER.pack(
            MAGIC, 1, 0, len(manifest_bytes), len(payload),
            hashlib.sha256(manifest_bytes).digest(), hashlib.sha256(payload).digest(),
        )
        package.write_bytes(header + manifest_bytes + payload)

        self.assertEqual(verify_package(package), manifest)
        extract_file(package, restored)
        self.assertEqual(restored.read_bytes(), payload)

    def test_rejects_unsupported_source_extension(self):
        source = self.root / "document.txt"
        source.write_text("not an app", encoding="utf-8")
        with self.assertRaisesRegex(CxeError, "unsupported input type"):
            pack_file(source)

    def test_detects_corrupted_payload(self):
        source = self.root / "bad.apk"
        package = self.root / "bad.cxe"
        source.write_bytes(b"APK payload that must be protected")
        pack_file(source, package)

        contents = bytearray(package.read_bytes())
        contents[-1] ^= 0x01
        package.write_bytes(contents)
        with self.assertRaisesRegex(CxeError, "payload SHA-256 mismatch"):
            verify_package(package)

    def test_extract_never_publishes_corrupted_payload(self):
        source = self.root / "bad.exe"
        package = self.root / "bad.cxe"
        destination = self.root / "restored.exe"
        source.write_bytes(b"MZ fake executable")
        pack_file(source, package)

        contents = bytearray(package.read_bytes())
        contents[-1] ^= 0x01
        package.write_bytes(contents)
        with self.assertRaisesRegex(CxeError, "refusing to extract corrupted data"):
            extract_file(package, destination)
        self.assertFalse(destination.exists())


if __name__ == "__main__":
    unittest.main()

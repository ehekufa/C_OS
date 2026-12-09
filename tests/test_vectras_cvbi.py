import json
import tempfile
import unittest
import zipfile
from pathlib import Path

from tools.package_vectras_cvbi import (
    CONFIG_NAME,
    DATA_DISK_NAME,
    DATA_DISK_SIZE_MIB,
    ISO_NAME,
    build_cvbi,
)


class VectrasCvbiPackageTests(unittest.TestCase):
    def test_builds_importable_cvbi_zip_with_configured_boot_media(self):
        with tempfile.TemporaryDirectory() as temp_dir:
            root = Path(temp_dir)
            iso = root / "source.iso"
            package = root / "c_os-vectras.cvbi"
            iso.write_bytes(b"test C_OS ISO payload")

            build_cvbi(iso, package)

            self.assertTrue(zipfile.is_zipfile(package))
            with zipfile.ZipFile(package) as archive:
                self.assertEqual(set(archive.namelist()), {CONFIG_NAME, ISO_NAME, DATA_DISK_NAME})
                config = json.loads(archive.read(CONFIG_NAME))
                self.assertEqual(config["arch"], "i386")
                self.assertEqual(config["machine"], 1)
                self.assertEqual(config["cpu"], 2)
                self.assertEqual(config["memory"], 256)
                self.assertEqual(config["graphicCard"], 2)
                self.assertEqual(config["drive"], DATA_DISK_NAME)
                self.assertEqual(config["cdrom"], ISO_NAME)
                self.assertEqual(config["bootFrom"], 2)
                self.assertFalse(config["isUseUefi"])
                self.assertEqual(archive.read(ISO_NAME), iso.read_bytes())
                self.assertEqual(
                    archive.getinfo(DATA_DISK_NAME).file_size,
                    DATA_DISK_SIZE_MIB * 1024 * 1024,
                )

    def test_rejects_missing_iso(self):
        with tempfile.TemporaryDirectory() as temp_dir:
            root = Path(temp_dir)
            with self.assertRaises(ValueError):
                build_cvbi(root / "missing.iso", root / "c_os-vectras.cvbi")


if __name__ == "__main__":
    unittest.main()

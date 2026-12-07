from __future__ import annotations

from pathlib import Path
import tempfile
import unittest

from tools.prepare_install_image import (
    ARCH_DEFAULT_LINE,
    INSTALL_VOLUME_ID,
    MAX_IMAGE_BYTES,
    PVD_OFFSET,
    PVD_SIGNATURE,
    PVD_VOLUME_ID_OFFSET,
    PVD_VOLUME_ID_SIZE,
    prepare,
)


class InstallImageTests(unittest.TestCase):
    def make_iso(self, path: Path, *, signature: bool = True,
                 default_count: int = 1, valid_pvd: bool = True) -> bytes:
        image = bytearray(36 * 1024)
        if signature:
            image[510:512] = b"\x55\xaa"
        image[PVD_OFFSET] = 1 if valid_pvd else 2
        image[PVD_OFFSET + 1:PVD_OFFSET + 6] = PVD_SIGNATURE
        image[PVD_OFFSET + 6] = 1
        for _ in range(default_count):
            image.extend(ARCH_DEFAULT_LINE)
        path.write_bytes(image)
        return bytes(image)

    def test_marks_valid_hybrid_iso_and_preserves_sector_alignment(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / "source.iso"
            output = root / "install.img"
            original = self.make_iso(source)
            prepare(source, output)

            result = output.read_bytes()
            self.assertEqual(len(result) % 512, 0)
            self.assertEqual(result[510:512], b"\x55\xaa")
            self.assertEqual(result[PVD_OFFSET + PVD_VOLUME_ID_OFFSET:
                                    PVD_OFFSET + PVD_VOLUME_ID_OFFSET + PVD_VOLUME_ID_SIZE],
                             INSTALL_VOLUME_ID.ljust(PVD_VOLUME_ID_SIZE, b" "))
            self.assertEqual(result[:PVD_OFFSET + PVD_VOLUME_ID_OFFSET],
                             original[:PVD_OFFSET + PVD_VOLUME_ID_OFFSET])
            self.assertEqual(result.count(ARCH_DEFAULT_LINE), 1)

    def test_rejects_image_that_fills_reserved_data_boundary(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / "source.iso"
            output = root / "install.img"
            with source.open("wb") as image:
                image.truncate(MAX_IMAGE_BYTES)
            with self.assertRaisesRegex(ValueError, "must be smaller"):
                prepare(source, output)
            self.assertFalse(output.exists())

    def test_rejects_missing_hybrid_mbr_signature(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / "source.iso"
            output = root / "install.img"
            self.make_iso(source, signature=False)
            with self.assertRaisesRegex(ValueError, "hybrid MBR"):
                prepare(source, output)
            self.assertFalse(output.exists())

    def test_rejects_invalid_pvd_and_missing_architecture_default(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / "source.iso"
            output = root / "install.img"
            self.make_iso(source, valid_pvd=False)
            with self.assertRaisesRegex(ValueError, "primary volume descriptor"):
                prepare(source, output)
            self.make_iso(source, default_count=0)
            with self.assertRaisesRegex(ValueError, "missing.*set default=0"):
                prepare(source, output)
            self.assertFalse(output.exists())

    def test_accepts_config_copy_embedded_multiple_times_by_grub(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / "source.iso"
            output = root / "install.img"
            self.make_iso(source, default_count=2)

            prepare(source, output)

            self.assertEqual(output.read_bytes().count(ARCH_DEFAULT_LINE), 2)


if __name__ == "__main__":
    unittest.main()

from __future__ import annotations

from pathlib import Path
import tempfile
import unittest

from tools.package_hdd_image import (
    DISK_SIZE_BYTES,
    PARTITION_TABLE_OFFSET,
    V86_BOOT_PARTITION_START_LBA,
    V86_DATA_PARTITION_START_LBA,
    package,
)
from tools.prepare_install_image import (
    INSTALL_VOLUME_ID,
    PVD_OFFSET,
    PVD_SIGNATURE,
    PVD_VOLUME_ID_OFFSET,
    PVD_VOLUME_ID_SIZE,
)


class PackageHddImageTests(unittest.TestCase):
    def make_install_image(self, path: Path, *, mbr_signature: bool = True,
                           volume_id: bytes = INSTALL_VOLUME_ID,
                           valid_pvd: bool = True) -> bytes:
        image = bytearray(36 * 1024)
        if mbr_signature:
            image[510:512] = b"\x55\xaa"
        image[PVD_OFFSET] = 1 if valid_pvd else 2
        image[PVD_OFFSET + 1:PVD_OFFSET + 6] = PVD_SIGNATURE
        image[PVD_OFFSET + 6] = 1
        image[PVD_OFFSET + PVD_VOLUME_ID_OFFSET:
              PVD_OFFSET + PVD_VOLUME_ID_OFFSET + PVD_VOLUME_ID_SIZE] = (
                  volume_id.ljust(PVD_VOLUME_ID_SIZE, b" ")
              )
        path.write_bytes(image)
        return bytes(image)

    def test_packages_hybrid_boot_image_into_128_mib_raw_disk(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            boot_image = root / "c_os-installed.img"
            raw_disk = root / "c_os-hdd.raw"
            expected_boot_image = self.make_install_image(boot_image)

            package(boot_image, raw_disk)

            self.assertEqual(raw_disk.stat().st_size, DISK_SIZE_BYTES)
            with raw_disk.open("rb") as disk:
                self.assertEqual(disk.read(len(expected_boot_image)), expected_boot_image)
                disk.seek(len(expected_boot_image))
                self.assertEqual(disk.read(512), bytes(512))
                disk.seek(DISK_SIZE_BYTES - 1)
                self.assertEqual(disk.read(1), b"\0")

    def test_v86_profile_has_active_partition_and_signed_partition_boot_sector(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            boot_image = root / "c_os-installed.img"
            raw_disk = root / "c_os-hdd-v86.raw"
            self.make_install_image(boot_image)

            package(boot_image, raw_disk, v86_compat=True)

            with raw_disk.open("rb") as disk:
                mbr = disk.read(512)
                self.assertEqual(mbr[510:512], b"\x55\xaa")
                first_partition = mbr[PARTITION_TABLE_OFFSET:PARTITION_TABLE_OFFSET + 16]
                self.assertEqual(first_partition[0], 0x80)
                self.assertEqual(first_partition[4], 0x83)
                start_lba = int.from_bytes(first_partition[8:12], "little")
                sector_count = int.from_bytes(first_partition[12:16], "little")
                self.assertEqual(start_lba, V86_BOOT_PARTITION_START_LBA)
                self.assertEqual(sector_count, V86_DATA_PARTITION_START_LBA - start_lba)

                second_partition = mbr[PARTITION_TABLE_OFFSET + 16:PARTITION_TABLE_OFFSET + 32]
                self.assertEqual(second_partition[4], 0x83)
                self.assertEqual(
                    int.from_bytes(second_partition[8:12], "little"),
                    V86_DATA_PARTITION_START_LBA,
                )

                vbr = disk.read(512)
                self.assertEqual(vbr[510:512], b"\x55\xaa")
                self.assertEqual(vbr[:PARTITION_TABLE_OFFSET], mbr[:PARTITION_TABLE_OFFSET])

    def test_rejects_unmarked_or_non_hybrid_boot_images(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            boot_image = root / "bad.img"
            output = root / "c_os-hdd.raw"

            self.make_install_image(boot_image, mbr_signature=False)
            with self.assertRaisesRegex(ValueError, "hybrid MBR"):
                package(boot_image, output)

            self.make_install_image(boot_image, volume_id=b"OTHER")
            with self.assertRaisesRegex(ValueError, "install volume marker"):
                package(boot_image, output)

            self.make_install_image(boot_image, valid_pvd=False)
            with self.assertRaisesRegex(ValueError, "primary volume descriptor"):
                package(boot_image, output)

            self.assertFalse(output.exists())

    def test_rejects_boot_image_that_exceeds_reserved_boot_region(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            boot_image = root / "oversized.img"
            output = root / "c_os-hdd.raw"
            with boot_image.open("wb") as image:
                image.truncate(64 * 1024 * 1024)

            with self.assertRaisesRegex(ValueError, "must be smaller"):
                package(boot_image, output)
            self.assertFalse(output.exists())


if __name__ == "__main__":
    unittest.main()

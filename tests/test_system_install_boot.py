from __future__ import annotations

from pathlib import Path
import sys
import tempfile
import unittest

from system_install_boot_test import (
    ARCH_DEFAULT_PREFIX,
    BOOT_REGION_BYTES,
    DATA_REGION_OFFSET,
    INSTALL_VOLUME_ID,
    PVD_ID_OFFSET,
    PVD_SECTOR,
    SECTOR_SIZE,
    run_phase,
    set_installed_default_architecture,
    verify_installed_image,
)


class SystemInstallBootHelpersTests(unittest.TestCase):
    def setUp(self) -> None:
        self.temporary = tempfile.TemporaryDirectory()
        self.disk = Path(self.temporary.name) / "test-disk.raw"
        with self.disk.open("wb") as image:
            image.truncate(128 * 1024 * 1024)
        with self.disk.open("r+b") as image:
            image.seek(510)
            image.write(b"\x55\xaa")
            pvd = bytearray(SECTOR_SIZE)
            pvd[0] = 1
            pvd[1:6] = b"CD001"
            pvd[6] = 1
            pvd[PVD_ID_OFFSET:PVD_ID_OFFSET + len(INSTALL_VOLUME_ID)] = INSTALL_VOLUME_ID
            image.seek(PVD_SECTOR * SECTOR_SIZE)
            image.write(pvd)
            image.seek(1024)
            image.write(b"set default=1\n")
            image.seek(2048)
            image.write(b"set default=1\n")

    def tearDown(self) -> None:
        self.temporary.cleanup()

    def test_verifies_and_switches_bundled_kernel_default(self) -> None:
        x64_boot_area = verify_installed_image(self.disk, "x86_64")
        i386_boot_area = set_installed_default_architecture(self.disk, "i386")
        value_offsets = (
            1024 + len(ARCH_DEFAULT_PREFIX),
            2048 + len(ARCH_DEFAULT_PREFIX),
        )

        self.assertEqual(len(x64_boot_area), BOOT_REGION_BYTES)
        self.assertEqual(x64_boot_area.count(b"set default=1\n"), 2)
        self.assertEqual(i386_boot_area.count(b"set default=0\n"), 2)
        for value_offset in value_offsets:
            self.assertEqual(i386_boot_area[value_offset:value_offset + 1], b"0")
        self.assertEqual(i386_boot_area[:value_offsets[0]], x64_boot_area[:value_offsets[0]])
        self.assertEqual(
            i386_boot_area[value_offsets[0] + 1:value_offsets[1]],
            x64_boot_area[value_offsets[0] + 1:value_offsets[1]],
        )
        self.assertEqual(
            i386_boot_area[value_offsets[1] + 1:],
            x64_boot_area[value_offsets[1] + 1:],
        )
        self.assertEqual(verify_installed_image(self.disk, "i386"), i386_boot_area)

    def test_rejects_writes_in_reserved_c_osfs_region(self) -> None:
        with self.disk.open("r+b") as image:
            image.seek(DATA_REGION_OFFSET + 17)
            image.write(b"\xA5")

        with self.assertRaisesRegex(RuntimeError, "reserved C_OSFS data region"):
            verify_installed_image(self.disk, "x86_64")

    def test_rejects_inconsistent_grub_default_copies(self) -> None:
        with self.disk.open("r+b") as image:
            image.seek(2048 + len(ARCH_DEFAULT_PREFIX))
            image.write(b"0")

        with self.assertRaisesRegex(RuntimeError, "do not consistently select x86_64"):
            verify_installed_image(self.disk, "x86_64")

    def test_run_phase_preserves_qemu_stderr_when_boot_fails(self) -> None:
        log = Path(self.temporary.name) / "qemu-serial.log"
        command = [
            sys.executable,
            "-c",
            "import sys; sys.stderr.write('simulated QEMU startup failure\\n'); sys.exit(7)",
        ]

        with self.assertRaises(RuntimeError) as failure:
            run_phase(command, log, ("boot-ready",), 5, "mock boot")

        self.assertIn("QEMU exited during mock boot", str(failure.exception))
        self.assertIn("QEMU stderr:\nsimulated QEMU startup failure", str(failure.exception))


if __name__ == "__main__":
    unittest.main()

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]


class AlpineNetworkingTests(unittest.TestCase):
    def test_live_image_keeps_a_real_dhcp_stack(self):
        profile = (ROOT / "tools/alpine/mkimg.zz_c_os.sh").read_text()
        match = re.search(r'\tapks="\n(.*?)\n\t"', profile, re.DOTALL)
        self.assertIsNotNone(match, "C_OS profile APK list was not found")
        packages = set(match.group(1).split())

        self.assertIn("ifupdown-ng", packages)
        self.assertIn("iproute2-minimal", packages)
        self.assertIn("dhcpcd", packages)
        # network-extras pulls vlan, which conflicts with Alpine's preferred
        # ifupdown-ng provider required by OpenRC's networking service.
        self.assertNotIn("network-extras", packages)

    def test_live_overlay_enables_dhcp_for_the_virtual_ethernet_interface(self):
        overlay = (ROOT / "tools/alpine/genapkovl-cos.sh").read_text()

        self.assertIn("auto eth0", overlay)
        self.assertIn("iface eth0 inet dhcp", overlay)
        self.assertIn("rc_add networking default", overlay)
        self.assertIn("rc_add c-os-network-status default", overlay)
        self.assertIn("C_OS_NETWORK_IPV4=", overlay)

    def test_qemu_smoke_requires_the_guest_to_receive_a_dhcp_lease(self):
        smoke_test = (ROOT / "tools/alpine/qemu_smoke.py").read_text()

        self.assertIn("C_OS_NETWORK_NO_IPV4", smoke_test)
        self.assertIn("C_OS_NETWORK_IPV4=", smoke_test)

    def test_launcher_reports_whether_dhcp_really_assigned_an_address(self):
        launcher = (ROOT / "tools/alpine/c-os-launcher").read_text()

        self.assertIn("rc-service networking restart", launcher)
        self.assertIn("ip -o -4 addr show scope global", launcher)
        self.assertIn("DHCP did not provide an IPv4 address", launcher)
        self.assertNotIn("Wired DHCP was requested", launcher)
        self.assertNotIn("rc-service dhcpcd restart", launcher)


if __name__ == "__main__":
    unittest.main()

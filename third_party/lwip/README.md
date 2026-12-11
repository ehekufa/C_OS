# lwIP vendored subset

This directory contains the upstream lwIP 2.2.1 release sources used by C_OS. The upstream license is in `COPYING`; each source file retains its upstream copyright header.

C_OS builds a freestanding `NO_SYS=1` IPv4 configuration: DHCP, DNS, ARP, ICMP, UDP, TCP, and Ethernet. Port options live in `kernel/include/lwipopts.h`, compiler/packing hooks in `kernel/include/arch/cc.h`, and the C_OS `sys_now()`/network glue in `kernel/core/network.c`; PCI frames are supplied by `kernel/drivers/e1000.c` with `kernel/drivers/ne2k.c` as fallback.

#include "pci.h"
#include "io.h"
#include "string.h"

static pci_device_t devices[MAX_PCI_DEVICES];
static int          device_count = 0;

uint32_t pci_config_read32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset) {
    uint32_t addr = (1U << 31)
                  | ((uint32_t)bus  << 16)
                  | ((uint32_t)(slot & 0x1F) << 11)
                  | ((uint32_t)(func & 0x07) << 8)
                  | ((uint32_t)(offset & 0xFC));
    outl(0xCF8, addr);
    return inl(0xCFC);
}

void pci_config_write32(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset, uint32_t val) {
    uint32_t addr = (1U << 31)
                  | ((uint32_t)bus  << 16)
                  | ((uint32_t)(slot & 0x1F) << 11)
                  | ((uint32_t)(func & 0x07) << 8)
                  | ((uint32_t)(offset & 0xFC));
    outl(0xCF8, addr);
    outl(0xCFC, val);
}

void pci_init(void) {
    device_count = 0;
    memset(devices, 0, sizeof(devices));

    for (uint16_t bus = 0; bus < 8; bus++) {
        for (uint8_t slot = 0; slot < 32; slot++) {
            uint32_t id0 = pci_config_read32((uint8_t)bus, slot, 0, 0x00);
            uint16_t vendor0 = (uint16_t)(id0 & 0xFFFF);
            if (vendor0 == 0xFFFF || vendor0 == 0x0000) continue;

            uint32_t hdr = pci_config_read32((uint8_t)bus, slot, 0, 0x0C);
            uint8_t max_func = ((hdr >> 16) & 0x80) ? 8 : 1;

            for (uint8_t func = 0; func < max_func; func++) {
                uint32_t id = pci_config_read32((uint8_t)bus, slot, func, 0x00);
                uint16_t vendor = (uint16_t)(id & 0xFFFF);
                if (vendor == 0xFFFF || vendor == 0x0000) continue;

                if (device_count < MAX_PCI_DEVICES) {
                    uint32_t cls  = pci_config_read32((uint8_t)bus, slot, func, 0x08);
                    uint32_t bar0 = pci_config_read32((uint8_t)bus, slot, func, 0x10);
                    pci_device_t* d = &devices[device_count++];
                    d->bus        = (uint8_t)bus;
                    d->slot       = slot;
                    d->func       = func;
                    d->vendor_id  = vendor;
                    d->device_id  = (uint16_t)((id >> 16) & 0xFFFF);
                    d->class_code = (uint8_t)((cls >> 24) & 0xFF);
                    d->subclass   = (uint8_t)((cls >> 16) & 0xFF);
                    d->prog_if    = (uint8_t)((cls >> 8) & 0xFF);
                    d->bar0       = bar0;
                }
            }
        }
    }
}

int pci_get_device_count(void) {
    return device_count;
}

const pci_device_t* pci_get_device(int idx) {
    if (idx < 0 || idx >= device_count) return NULL;
    return &devices[idx];
}

const char* pci_class_name(uint8_t class_code, uint8_t subclass) {
    switch (class_code) {
        case 0x01:
            if (subclass == 0x01) return "IDE Storage Controller";
            if (subclass == 0x06) return "SATA AHCI Controller";
            return "Mass Storage Controller";
        case 0x02:
            return "Ethernet Network Adapter";
        case 0x03:
            return "VGA Compatible Graphics";
        case 0x04:
            return "Multimedia Audio Device";
        case 0x06:
            if (subclass == 0x00) return "PCI Host Bridge";
            if (subclass == 0x01) return "ISA Bridge";
            if (subclass == 0x80) return "ACPI Bridge";
            return "PCI System Bridge";
        case 0x0C:
            if (subclass == 0x03) return "USB Host Controller";
            return "Serial Bus Controller";
        default:
            return "System Peripheral";
    }
}

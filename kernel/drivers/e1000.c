#include "e1000.h"
#include "pci.h"
#include "pmm.h"
#include "string.h"

#define E1000_VENDOR_INTEL       0x8086
#define E1000_DEVICE_82540EM     0x100E
#define E1000_DEVICE_82543GC     0x1004
#define E1000_DEVICE_82545EM     0x100F

#define E1000_REG_CTRL           0x0000
#define E1000_REG_EERD           0x0014
#define E1000_REG_ICR            0x00C0
#define E1000_REG_IMC            0x00D8
#define E1000_REG_RCTL           0x0100
#define E1000_REG_RAL            0x5400
#define E1000_REG_RAH            0x5404
#define E1000_REG_TCTL           0x0400
#define E1000_REG_TIPG           0x0410
#define E1000_REG_RDBAL          0x2800
#define E1000_REG_RDBAH          0x2804
#define E1000_REG_RDLEN          0x2808
#define E1000_REG_RDH            0x2810
#define E1000_REG_RDT            0x2818
#define E1000_REG_TDBAL          0x3800
#define E1000_REG_TDBAH          0x3804
#define E1000_REG_TDLEN          0x3808
#define E1000_REG_TDH            0x3810
#define E1000_REG_TDT            0x3818

#define E1000_CTRL_RST           0x04000000U
#define E1000_CTRL_SLU           0x00000040U
#define E1000_EERD_START         0x00000001U
#define E1000_EERD_DONE          0x00000010U
#define E1000_EERD_ADDR_SHIFT    8
#define E1000_EERD_DATA_SHIFT    16
#define E1000_RCTL_EN            0x00000002U
#define E1000_RCTL_BAM           0x00008000U
#define E1000_RCTL_SECRC         0x04000000U
#define E1000_TCTL_EN            0x00000002U
#define E1000_TCTL_PSP           0x00000008U
#define E1000_TXD_STAT_DD        0x01
#define E1000_TXD_CMD_EOP        0x01
#define E1000_TXD_CMD_IFCS       0x02
#define E1000_TXD_CMD_RS         0x08
#define E1000_RXD_STAT_DD        0x01
#define E1000_RXD_STAT_EOP       0x02

#define E1000_RING_SIZE          8
#define E1000_BUFFER_SIZE        2048
#define E1000_MAX_FRAME          1536
#define E1000_POLL_BUDGET        16

/* The Intel 8254x descriptor format is 16 bytes in legacy 32-bit mode. */
typedef struct __attribute__((packed, aligned(16))) e1000_rx_desc {
    uint64_t address;
    uint16_t length;
    uint16_t checksum;
    volatile uint8_t status;
    volatile uint8_t errors;
    uint16_t special;
} e1000_rx_desc_t;

typedef struct __attribute__((packed, aligned(16))) e1000_tx_desc {
    uint64_t address;
    uint16_t length;
    uint8_t checksum_offset;
    uint8_t command;
    volatile uint8_t status;
    uint8_t checksum_start;
    uint16_t special;
} e1000_tx_desc_t;

_Static_assert(sizeof(e1000_rx_desc_t) == 16, "E1000 RX descriptor must be 16 bytes");
_Static_assert(sizeof(e1000_tx_desc_t) == 16, "E1000 TX descriptor must be 16 bytes");

static volatile uint32_t* g_registers;
static uint8_t g_mac[6];
static e1000_rx_desc_t g_rx_ring[E1000_RING_SIZE] __attribute__((aligned(128)));
static e1000_tx_desc_t g_tx_ring[E1000_RING_SIZE] __attribute__((aligned(128)));
static uint8_t g_rx_buffers[E1000_RING_SIZE][E1000_BUFFER_SIZE] __attribute__((aligned(16)));
static uint8_t g_tx_buffers[E1000_RING_SIZE][E1000_BUFFER_SIZE] __attribute__((aligned(16)));
static e1000_rx_callback_t g_rx_callback;
static uint8_t g_rx_head;
static uint8_t g_tx_tail;
static bool g_ready;

static uint32_t reg_read(uint32_t offset) {
    if (!g_registers) return 0xFFFFFFFFU;
    return g_registers[offset >> 2];
}

static void reg_write(uint32_t offset, uint32_t value) {
    if (g_registers) g_registers[offset >> 2] = value;
}

static void dma_publish(void) {
    /* Keep descriptor/buffer writes visible before a device is told to consume them. */
    __asm__ volatile ("" : : : "memory");
}

static bool supported_device(uint16_t device_id) {
    return device_id == E1000_DEVICE_82540EM ||
           device_id == E1000_DEVICE_82543GC ||
           device_id == E1000_DEVICE_82545EM;
}

static bool find_adapter(void) {
    for (int i = 0; i < pci_get_device_count(); ++i) {
        const pci_device_t* device = pci_get_device(i);
        if (!device || device->class_code != 0x02 ||
            device->vendor_id != E1000_VENDOR_INTEL ||
            !supported_device(device->device_id)) {
            continue;
        }

        uint32_t bar0 = device->bar0;
        if (bar0 == 0xFFFFFFFFU || (bar0 & 1U) != 0) continue;
        uint32_t bar_type = bar0 & 0x06U;
        if (bar_type != 0x00U && bar_type != 0x04U) continue;
        if (bar_type == 0x04U &&
            pci_config_read32(device->bus, device->slot, device->func, 0x14) != 0) {
            continue; /* This driver uses the kernel's low, identity-mapped DMA window. */
        }

        uintptr_t base = (uintptr_t)(bar0 & ~0x0FU);
        if (base == 0 || base > UINT32_MAX - 0x6000U) continue;
        uint32_t command_status = pci_config_read32(device->bus, device->slot,
                                                    device->func, 0x04);
        uint32_t command = (command_status & 0xFFFFU) | 0x0006U;
        pci_config_write32(device->bus, device->slot, device->func, 0x04,
                           (command_status & 0xFFFF0000U) | command);
        g_registers = (volatile uint32_t*)base;
        return true;
    }
    return false;
}

static bool dma_address_valid(const void* address, size_t length) {
    uintptr_t start = (uintptr_t)address;
    if (length == 0 || start > UINT32_MAX) return false;
    return length - 1U <= (size_t)(UINT32_MAX - start);
}

static bool eeprom_read_word(uint8_t address, uint16_t* value_out) {
    if (!value_out || !g_registers) return false;
    reg_write(E1000_REG_EERD,
              E1000_EERD_START | ((uint32_t)address << E1000_EERD_ADDR_SHIFT));
    for (uint32_t spins = 0; spins < 200000U; ++spins) {
        uint32_t value = reg_read(E1000_REG_EERD);
        if (value & E1000_EERD_DONE) {
            *value_out = (uint16_t)(value >> E1000_EERD_DATA_SHIFT);
            return true;
        }
    }
    return false;
}

static bool mac_is_valid(void) {
    bool all_zero = true;
    bool all_ones = true;
    for (uint8_t i = 0; i < sizeof(g_mac); ++i) {
        if (g_mac[i] != 0) all_zero = false;
        if (g_mac[i] != 0xFF) all_ones = false;
    }
    return !all_zero && !all_ones && (g_mac[0] & 1U) == 0;
}

static bool read_mac_address(void) {
    uint32_t low = reg_read(E1000_REG_RAL);
    uint32_t high = reg_read(E1000_REG_RAH);
    g_mac[0] = (uint8_t)low;
    g_mac[1] = (uint8_t)(low >> 8);
    g_mac[2] = (uint8_t)(low >> 16);
    g_mac[3] = (uint8_t)(low >> 24);
    g_mac[4] = (uint8_t)high;
    g_mac[5] = (uint8_t)(high >> 8);

    if (!mac_is_valid()) {
        for (uint8_t i = 0; i < 3; ++i) {
            uint16_t word = 0;
            if (!eeprom_read_word(i, &word)) return false;
            g_mac[i * 2U] = (uint8_t)word;
            g_mac[i * 2U + 1U] = (uint8_t)(word >> 8);
        }
        if (!mac_is_valid()) return false;
    }

    low = (uint32_t)g_mac[0] | ((uint32_t)g_mac[1] << 8) |
          ((uint32_t)g_mac[2] << 16) | ((uint32_t)g_mac[3] << 24);
    high = (uint32_t)g_mac[4] | ((uint32_t)g_mac[5] << 8) | 0x80000000U;
    reg_write(E1000_REG_RAL, low);
    reg_write(E1000_REG_RAH, high);
    return true;
}

bool e1000_init(void) {
    g_ready = false;
    g_registers = NULL;
    g_rx_callback = NULL;
    g_rx_head = 0;
    g_tx_tail = 0;
    memset(g_mac, 0, sizeof(g_mac));
    memset(g_rx_ring, 0, sizeof(g_rx_ring));
    memset(g_tx_ring, 0, sizeof(g_tx_ring));
    memset(g_rx_buffers, 0, sizeof(g_rx_buffers));
    memset(g_tx_buffers, 0, sizeof(g_tx_buffers));

    if (!find_adapter()) return false;
    if (!dma_address_valid(g_rx_ring, sizeof(g_rx_ring)) ||
        !dma_address_valid(g_tx_ring, sizeof(g_tx_ring)) ||
        !dma_address_valid(g_rx_buffers, sizeof(g_rx_buffers)) ||
        !dma_address_valid(g_tx_buffers, sizeof(g_tx_buffers))) {
        g_registers = NULL;
        return false;
    }

    /* Reset the controller, then use only polled I/O (no NIC IRQ wiring required). */
    reg_write(E1000_REG_IMC, 0xFFFFFFFFU);
    (void)reg_read(E1000_REG_ICR);
    reg_write(E1000_REG_CTRL, E1000_CTRL_RST);
    bool reset_done = false;
    for (uint32_t spins = 0; spins < 200000U; ++spins) {
        if ((reg_read(E1000_REG_CTRL) & E1000_CTRL_RST) == 0) {
            reset_done = true;
            break;
        }
    }
    if (!reset_done || !read_mac_address()) {
        g_registers = NULL;
        return false;
    }

    for (uint8_t i = 0; i < E1000_RING_SIZE; ++i) {
        g_rx_ring[i].address = (uint32_t)(uintptr_t)g_rx_buffers[i];
        g_rx_ring[i].status = 0;
        g_rx_ring[i].errors = 0;

        g_tx_ring[i].address = (uint32_t)(uintptr_t)g_tx_buffers[i];
        g_tx_ring[i].status = E1000_TXD_STAT_DD;
    }

    dma_publish();
    reg_write(E1000_REG_IMC, 0xFFFFFFFFU);
    (void)reg_read(E1000_REG_ICR);

    reg_write(E1000_REG_RDBAL, (uint32_t)(uintptr_t)g_rx_ring);
    reg_write(E1000_REG_RDBAH, 0);
    reg_write(E1000_REG_RDLEN, sizeof(g_rx_ring));
    reg_write(E1000_REG_RDH, 0);
    reg_write(E1000_REG_RDT, E1000_RING_SIZE - 1U);

    reg_write(E1000_REG_TDBAL, (uint32_t)(uintptr_t)g_tx_ring);
    reg_write(E1000_REG_TDBAH, 0);
    reg_write(E1000_REG_TDLEN, sizeof(g_tx_ring));
    reg_write(E1000_REG_TDH, 0);
    reg_write(E1000_REG_TDT, 0);

    reg_write(E1000_REG_TIPG, 0x0060200AU);
    reg_write(E1000_REG_TCTL, E1000_TCTL_EN | E1000_TCTL_PSP |
              (0x0FU << 4) | (0x40U << 12));
    reg_write(E1000_REG_RCTL, E1000_RCTL_EN | E1000_RCTL_BAM | E1000_RCTL_SECRC);
    reg_write(E1000_REG_CTRL, reg_read(E1000_REG_CTRL) | E1000_CTRL_SLU);

    g_ready = true;
    return true;
}

bool e1000_is_ready(void) {
    return g_ready;
}

const uint8_t* e1000_get_mac(void) {
    return g_mac;
}

void e1000_set_rx_callback(e1000_rx_callback_t callback) {
    g_rx_callback = callback;
}

bool e1000_send(const uint8_t* frame, uint16_t length) {
    if (!g_ready || !frame || length == 0 || length > E1000_MAX_FRAME) return false;

    uint8_t index = g_tx_tail;
    e1000_tx_desc_t* descriptor = &g_tx_ring[index];
    if ((descriptor->status & E1000_TXD_STAT_DD) == 0) return false;

    uint16_t wire_length = length < 60 ? 60 : length;
    uint8_t* buffer = g_tx_buffers[index];
    memset(buffer, 0, wire_length);
    memcpy(buffer, frame, length);
    descriptor->length = wire_length;
    descriptor->checksum_offset = 0;
    descriptor->checksum_start = 0;
    descriptor->special = 0;
    descriptor->command = E1000_TXD_CMD_EOP | E1000_TXD_CMD_IFCS | E1000_TXD_CMD_RS;
    descriptor->status = 0;

    g_tx_tail = (uint8_t)((index + 1U) % E1000_RING_SIZE);
    dma_publish();
    reg_write(E1000_REG_TDT, g_tx_tail);
    return true;
}

void e1000_poll(void) {
    if (!g_ready) return;
    for (uint8_t budget = 0; budget < E1000_POLL_BUDGET; ++budget) {
        e1000_rx_desc_t* descriptor = &g_rx_ring[g_rx_head];
        if ((descriptor->status & E1000_RXD_STAT_DD) == 0) break;

        uint16_t length = descriptor->length;
        if ((descriptor->status & E1000_RXD_STAT_EOP) != 0 &&
            length >= 14 && length <= E1000_BUFFER_SIZE && g_rx_callback) {
            g_rx_callback(g_rx_buffers[g_rx_head], length);
        }

        descriptor->length = 0;
        descriptor->checksum = 0;
        descriptor->errors = 0;
        descriptor->special = 0;
        descriptor->status = 0;
        dma_publish();
        reg_write(E1000_REG_RDT, g_rx_head);
        g_rx_head = (uint8_t)((g_rx_head + 1U) % E1000_RING_SIZE);
    }
}

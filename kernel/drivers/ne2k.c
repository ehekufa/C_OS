#include "ne2k.h"
#include "pci.h"
#include "io.h"
#include "pit.h"
#include "string.h"

#define NE2K_VENDOR_REALTEK      0x10EC
#define NE2K_DEVICE_8029         0x8029
#define NE2K_DEVICE_NE2000       0x8029

#define NE_CR                    0x00
#define NE_PSTART                0x01
#define NE_PSTOP                 0x02
#define NE_BNRY                  0x03
#define NE_TPSR                  0x04
#define NE_TBCR0                 0x05
#define NE_TBCR1                 0x06
#define NE_ISR                   0x07
#define NE_RSAR0                 0x08
#define NE_RSAR1                 0x09
#define NE_RBCR0                 0x0A
#define NE_RBCR1                 0x0B
#define NE_RCR                   0x0C
#define NE_TCR                   0x0D
#define NE_DCR                   0x0E
#define NE_IMR                   0x0F
#define NE_DATA                  0x10
#define NE_RESET                 0x1F

#define CR_STOP_PAGE0_DMA_ABORT  0x21
#define CR_START_PAGE0_DMA_ABORT 0x22
#define CR_START_PAGE1_DMA_ABORT 0x62
#define CR_START_DMA_READ        0x0A
#define CR_START_DMA_WRITE       0x12
#define CR_START_TX              0x26

#define ISR_RX                   0x01
#define ISR_TX                   0x02
#define ISR_RX_ERR               0x04
#define ISR_TX_ERR               0x08
#define ISR_OVER                 0x10
#define ISR_RDC                  0x40
#define ISR_RESET                0x80

#define RX_START_PAGE            0x4C
#define RX_STOP_PAGE             0x80
#define TX_START_PAGE            0x40
#define NE2K_MAX_FRAME           1536
#define NE2K_POLL_BUDGET         16

static uint16_t g_io_base;
static uint8_t  g_mac[6];
static bool     g_ready;
static bool     g_tx_busy;
static uint8_t  g_rx_frame[NE2K_MAX_FRAME];
static ne2k_rx_callback_t g_rx_cb;

static inline void reg_write(uint8_t reg, uint8_t value) {
    outb((uint16_t)(g_io_base + reg), value);
}

static inline uint8_t reg_read(uint8_t reg) {
    return inb((uint16_t)(g_io_base + reg));
}

static void set_dma(uint16_t address, uint16_t count) {
    reg_write(NE_RSAR0, (uint8_t)address);
    reg_write(NE_RSAR1, (uint8_t)(address >> 8));
    reg_write(NE_RBCR0, (uint8_t)count);
    reg_write(NE_RBCR1, (uint8_t)(count >> 8));
}

static bool wait_rdc(void) {
    uint32_t start = pit_get_ticks();
    for (uint32_t spins = 0; spins < 200000U; spins++) {
        if (reg_read(NE_ISR) & ISR_RDC) {
            reg_write(NE_ISR, ISR_RDC);
            return true;
        }
        if ((uint32_t)(pit_get_ticks() - start) > 20U) break;
    }
    return false;
}

static bool dma_read(uint16_t address, uint8_t* dst, uint16_t count) {
    if (!dst || count == 0) return false;
    uint16_t transfer_count = (uint16_t)((count + 1U) & ~1U);
    reg_write(NE_CR, CR_START_PAGE0_DMA_ABORT);
    reg_write(NE_ISR, ISR_RDC);
    set_dma(address, transfer_count);
    reg_write(NE_CR, CR_START_DMA_READ);

    for (uint16_t i = 0; i < transfer_count; i += 2) {
        uint16_t word = inw((uint16_t)(g_io_base + NE_DATA));
        if (i < count) dst[i] = (uint8_t)word;
        if (i + 1 < count) dst[i + 1] = (uint8_t)(word >> 8);
    }
    return wait_rdc();
}

static bool dma_write(uint16_t address, const uint8_t* src, uint16_t count) {
    if (!src || count == 0) return false;
    uint16_t transfer_count = (uint16_t)((count + 1U) & ~1U);
    reg_write(NE_CR, CR_START_PAGE0_DMA_ABORT);
    reg_write(NE_ISR, ISR_RDC);
    set_dma(address, transfer_count);
    reg_write(NE_CR, CR_START_DMA_WRITE);

    for (uint16_t i = 0; i < transfer_count; i += 2) {
        uint16_t word = i < count ? src[i] : 0;
        if (i + 1 < count) word |= (uint16_t)src[i + 1] << 8;
        outw((uint16_t)(g_io_base + NE_DATA), word);
    }
    return wait_rdc();
}

static bool find_adapter(void) {
    for (int i = 0; i < pci_get_device_count(); i++) {
        const pci_device_t* d = pci_get_device(i);
        if (!d || d->class_code != 0x02) continue;
        if (d->vendor_id != NE2K_VENDOR_REALTEK || d->device_id != NE2K_DEVICE_NE2000) continue;
        if (!(d->bar0 & 1U)) continue;

        g_io_base = (uint16_t)(d->bar0 & 0xFFFCU);
        uint32_t command = pci_config_read32(d->bus, d->slot, d->func, 0x04);
        pci_config_write32(d->bus, d->slot, d->func, 0x04, command | 0x00000001U);
        return g_io_base != 0;
    }
    return false;
}

bool ne2k_init(void) {
    g_ready = false;
    g_tx_busy = false;
    g_io_base = 0;
    memset(g_mac, 0, sizeof(g_mac));
    if (!find_adapter()) return false;

    /* A read of the reset port signals reset completion on the 8390. */
    uint8_t reset_value = reg_read(NE_RESET);
    reg_write(NE_RESET, reset_value);
    bool reset_seen = false;
    for (uint32_t spins = 0; spins < 200000U; spins++) {
        if (reg_read(NE_ISR) & ISR_RESET) {
            reset_seen = true;
            break;
        }
    }
    if (!reset_seen) return false;

    reg_write(NE_CR, CR_STOP_PAGE0_DMA_ABORT);
    reg_write(NE_DCR, 0x49);             /* 16-bit remote DMA, normal byte order */
    reg_write(NE_RBCR0, 0);
    reg_write(NE_RBCR1, 0);
    reg_write(NE_RCR, 0x20);             /* Monitor while configuring */
    reg_write(NE_TCR, 0x02);             /* Internal loopback during initialization */
    reg_write(NE_TPSR, TX_START_PAGE);
    reg_write(NE_PSTART, RX_START_PAGE);
    reg_write(NE_PSTOP, RX_STOP_PAGE);
    reg_write(NE_BNRY, RX_START_PAGE);
    reg_write(NE_IMR, 0);                /* Polled I/O: do not raise NIC interrupts */
    reg_write(NE_ISR, 0xFF);

    reg_write(NE_CR, CR_START_PAGE1_DMA_ABORT);
    for (uint8_t i = 0; i < 6; i++) g_mac[i] = reg_read((uint8_t)(NE_PSTART + i));
    reg_write(NE_ISR, RX_START_PAGE);    /* Page 1 offset 7 is CURR */
    for (uint8_t i = 0; i < 8; i++) reg_write((uint8_t)(0x08 + i), 0xFF);

    reg_write(NE_CR, CR_START_PAGE0_DMA_ABORT);
    reg_write(NE_TCR, 0x00);
    reg_write(NE_RCR, 0x04);             /* Accept broadcast; unicast filtered by PAR */
    reg_write(NE_ISR, 0xFF);
    reg_write(NE_CR, CR_START_PAGE0_DMA_ABORT);
    g_ready = (g_mac[0] != 0 && g_mac[0] != 0xFF);
    return g_ready;
}

bool ne2k_is_ready(void) {
    return g_ready;
}

const uint8_t* ne2k_get_mac(void) {
    return g_mac;
}

void ne2k_set_rx_callback(ne2k_rx_callback_t callback) {
    g_rx_cb = callback;
}

bool ne2k_send(const uint8_t* frame, uint16_t length) {
    if (!g_ready || !frame || length == 0 || length > NE2K_MAX_FRAME) return false;

    uint16_t wire_len = length < 60 ? 60 : length;
    uint8_t tx_buffer[NE2K_MAX_FRAME + 1];
    memset(tx_buffer, 0, wire_len);
    memcpy(tx_buffer, frame, length);

    if (g_tx_busy) {
        uint32_t start = pit_get_ticks();
        bool completed = false;
        for (uint32_t spins = 0; spins < 200000U; spins++) {
            uint8_t status = reg_read(NE_ISR);
            if (status & (ISR_TX | ISR_TX_ERR)) {
                reg_write(NE_ISR, ISR_TX | ISR_TX_ERR);
                completed = true;
                g_tx_busy = false;
                break;
            }
            if ((uint32_t)(pit_get_ticks() - start) > 100U) return false;
        }
        if (!completed) return false;
    }

    if (!dma_write((uint16_t)(TX_START_PAGE << 8), tx_buffer, wire_len)) return false;

    reg_write(NE_TPSR, TX_START_PAGE);
    reg_write(NE_TBCR0, (uint8_t)wire_len);
    reg_write(NE_TBCR1, (uint8_t)(wire_len >> 8));
    reg_write(NE_ISR, ISR_TX | ISR_TX_ERR);
    reg_write(NE_CR, CR_START_TX);
    g_tx_busy = true;
    return true;
}

static uint8_t get_current_page(void) {
    reg_write(NE_CR, CR_START_PAGE1_DMA_ABORT);
    uint8_t current = reg_read(NE_ISR);  /* Page 1 offset 7 = CURR */
    reg_write(NE_CR, CR_START_PAGE0_DMA_ABORT);
    return current;
}

static uint8_t previous_page(uint8_t page) {
    return page == RX_START_PAGE ? (uint8_t)(RX_STOP_PAGE - 1) : (uint8_t)(page - 1);
}

static uint8_t next_page(uint8_t page) {
    return page + 1 >= RX_STOP_PAGE ? RX_START_PAGE : (uint8_t)(page + 1);
}

static bool ring_read(uint16_t address, uint8_t* dst, uint16_t count) {
    const uint16_t ring_start = (uint16_t)(RX_START_PAGE << 8);
    const uint16_t ring_end = (uint16_t)(RX_STOP_PAGE << 8);
    if (!dst || address < ring_start || address >= ring_end) return false;

    while (count) {
        uint16_t bytes_to_end = (uint16_t)(ring_end - address);
        uint16_t chunk = count < bytes_to_end ? count : bytes_to_end;
        if (!dma_read(address, dst, chunk)) return false;
        dst += chunk;
        count = (uint16_t)(count - chunk);
        address = ring_start;
    }
    return true;
}

static void recover_overrun(void) {
    reg_write(NE_CR, CR_STOP_PAGE0_DMA_ABORT);
    reg_write(NE_TCR, 0x02);
    reg_write(NE_CR, CR_START_PAGE0_DMA_ABORT);
    reg_write(NE_TCR, 0x00);
    reg_write(NE_BNRY, previous_page(get_current_page()));
    reg_write(NE_ISR, ISR_OVER | ISR_RX | ISR_RX_ERR);
}

void ne2k_poll(void) {
    if (!g_ready) return;

    uint8_t status = reg_read(NE_ISR);
    if (status & ISR_OVER) {
        recover_overrun();
        status = reg_read(NE_ISR);
    }

    uint8_t current = get_current_page();
    uint8_t boundary = reg_read(NE_BNRY);
    for (uint8_t budget = 0; budget < NE2K_POLL_BUDGET; budget++) {
        uint8_t page = next_page(boundary);
        if (page == current) break;

        uint8_t header[4];
        if (!ring_read((uint16_t)(page << 8), header, sizeof(header))) break;
        uint8_t next = header[1];
        uint16_t count = (uint16_t)header[2] | ((uint16_t)header[3] << 8);
        if (next < RX_START_PAGE || next >= RX_STOP_PAGE || count < 18 || count > NE2K_MAX_FRAME + 4) {
            reg_write(NE_BNRY, previous_page(current));
            boundary = previous_page(current);
            break;
        }

        uint16_t frame_len = (uint16_t)(count - 4); /* 8390 count includes FCS */
        if ((header[0] & 0x01) && frame_len <= NE2K_MAX_FRAME) {
            if (ring_read((uint16_t)((page << 8) + 4), g_rx_frame, frame_len) && g_rx_cb) {
                g_rx_cb(g_rx_frame, frame_len);
            }
        }

        boundary = previous_page(next);
        reg_write(NE_BNRY, boundary);
        current = get_current_page();
    }

    /* Acknowledge receive/error counters; TX completion is consumed by ne2k_send(). */
    status = reg_read(NE_ISR);
    reg_write(NE_ISR, status & (ISR_RX | ISR_RX_ERR));
}

#include "network.h"
#include "http_client.h"
#include "ne2k.h"
#include "e1000.h"
#include "pit.h"
#include "io.h"
#include "serial.h"
#include "stdio.h"
#include "string.h"

#include "lwip/init.h"
#include "lwip/timeouts.h"
#include "lwip/netif.h"
#include "lwip/etharp.h"
#include "lwip/dhcp.h"
#include "lwip/ip4_addr.h"
#include "netif/ethernet.h"

static struct netif g_netif;
static bool g_started;
static bool g_lwip_ready;
static bool g_dhcp_started;
static bool g_online_reported;

typedef enum {
    NETWORK_DRIVER_NONE = 0,
    NETWORK_DRIVER_E1000,
    NETWORK_DRIVER_NE2K
} network_driver_t;

static network_driver_t g_driver;
static uint32_t g_rand_state = 0xC05A11CEU;

#ifdef VECTRAS_BOOT_TEST
static bool g_internet_smoke_started;
static bool g_internet_smoke_finished;
static uint32_t g_internet_smoke_start_tick;

static void network_internet_smoke_poll(void) {
    if (g_internet_smoke_finished) return;
    if (!g_internet_smoke_started) {
        if (!network_is_ready()) return;
        g_internet_smoke_started = true;
        g_internet_smoke_start_tick = pit_get_ticks();
        serial_log("NET", "internet-http-started");
        if (!http_client_start("http://example.com/")) {
            serial_log("NET", "internet-http-failed");
            serial_log("NET", http_client_state_text());
            g_internet_smoke_finished = true;
        }
        return;
    }

    http_client_state_t state = http_client_state();
    if (state == HTTP_CLIENT_COMPLETE) {
        size_t body_length = 0;
        const char* body = http_client_response_body(&body_length);
        bool page_matches = body && strstr(body, "Example Domain") != NULL;
        (void)body_length;
        serial_log("NET", http_client_response_code() == 200 && page_matches
            ? "internet-http-ready" : "internet-http-failed");
        g_internet_smoke_finished = true;
    } else if (state == HTTP_CLIENT_ERROR) {
        serial_log("NET", "internet-http-failed");
        serial_log("NET", http_client_state_text());
        g_internet_smoke_finished = true;
    } else if ((uint32_t)(pit_get_ticks() - g_internet_smoke_start_tick) >= 90000U) {
        serial_log("NET", "internet-http-timeout");
        g_internet_smoke_finished = true;
    }
}
#endif

static const uint8_t* ethernet_mac(void) {
    if (g_driver == NETWORK_DRIVER_E1000) return e1000_get_mac();
    if (g_driver == NETWORK_DRIVER_NE2K) return ne2k_get_mac();
    return NULL;
}

static bool ethernet_send(const uint8_t* frame, uint16_t length) {
    if (g_driver == NETWORK_DRIVER_E1000) return e1000_send(frame, length);
    if (g_driver == NETWORK_DRIVER_NE2K) return ne2k_send(frame, length);
    return false;
}

static void ethernet_set_rx_callback(ne2k_rx_callback_t callback) {
    if (g_driver == NETWORK_DRIVER_E1000)
        e1000_set_rx_callback((e1000_rx_callback_t)callback);
    else if (g_driver == NETWORK_DRIVER_NE2K)
        ne2k_set_rx_callback(callback);
}

static void ethernet_poll(void) {
    if (g_driver == NETWORK_DRIVER_E1000) e1000_poll();
    else if (g_driver == NETWORK_DRIVER_NE2K) ne2k_poll();
}

uint32_t cos_lwip_random_u32(void) {
    /* lwIP uses this for transaction identifiers, not cryptographic material. */
    uint32_t x = g_rand_state ^ pit_get_ticks();
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    if (x == 0) x = 0x9E3779B9U;
    g_rand_state = x;
    return x;
}

void cos_lwip_assert(const char* message, const char* file, int line) {
    printf("lwIP assertion: %s (%s:%d)\n", message ? message : "?", file ? file : "?", line);
    cpu_cli();
    for (;;) cpu_hlt();
}

/* NO_SYS=1 still needs a millisecond clock for TCP, DHCP, DNS and ARP timers. */
u32_t sys_now(void) {
    return pit_get_ticks();
}

u32_t sys_jiffies(void) {
    return pit_get_ticks();
}

static err_t ethernetif_init(struct netif* netif) {
    if (!netif) return ERR_ARG;

    netif->name[0] = 'e';
    netif->name[1] = 'n';
    netif->output = etharp_output;
    netif->linkoutput = NULL; /* Assigned after MAC initialization below. */
    netif->mtu = 1500;
    netif->hwaddr_len = ETH_HWADDR_LEN;
    const uint8_t* mac = ethernet_mac();
    if (!mac) return ERR_IF;
    memcpy(netif->hwaddr, mac, ETH_HWADDR_LEN);
    netif->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP | NETIF_FLAG_ETHERNET;
    return ERR_OK;
}

static err_t ethernetif_linkoutput(struct netif* netif, struct pbuf* p) {
    (void)netif;
    if (!p || p->tot_len == 0 || p->tot_len > 1536) return ERR_BUF;

    uint8_t frame[1536];
    u16_t copied = pbuf_copy_partial(p, frame, p->tot_len, 0);
    if (copied != p->tot_len) return ERR_BUF;
    return ethernet_send(frame, copied) ? ERR_OK : ERR_IF;
}

static void ethernetif_input(const uint8_t* frame, uint16_t length) {
    if (!g_lwip_ready || !frame || length < 14) return;

    struct pbuf* p = pbuf_alloc(PBUF_RAW, length, PBUF_POOL);
    if (!p) return;
    if (pbuf_take(p, frame, length) != ERR_OK) {
        pbuf_free(p);
        return;
    }

    /* ethernet_input owns and releases the pbuf, including on rejected frames. */
    (void)g_netif.input(p, &g_netif);
}

bool network_init(void) {
    if (g_started) return g_lwip_ready;
    g_started = true;

    if (e1000_init()) {
        g_driver = NETWORK_DRIVER_E1000;
        serial_log("NET", "e1000-ready");
    } else if (ne2k_init()) {
        g_driver = NETWORK_DRIVER_NE2K;
        serial_log("NET", "ne2000-ready");
    } else {
        serial_log("NET", "no-supported-ethernet-adapter");
        return false;
    }

    const uint8_t* mac = ethernet_mac();
    if (!mac) return false;
    for (uint8_t i = 0; i < ETH_HWADDR_LEN; i++) {
        g_rand_state = (g_rand_state << 5) ^ (g_rand_state >> 2) ^ mac[i];
    }
    g_rand_state ^= pit_get_ticks();

    lwip_init();
    g_lwip_ready = true;
    ethernet_set_rx_callback(ethernetif_input);

    ip4_addr_t ipaddr = {0};
    ip4_addr_t netmask = {0};
    ip4_addr_t gateway = {0};
    if (!netif_add(&g_netif, &ipaddr, &netmask, &gateway, NULL,
                   ethernetif_init, ethernet_input)) {
        g_lwip_ready = false;
        return false;
    }

    g_netif.linkoutput = ethernetif_linkoutput;
    netif_set_hostname(&g_netif, "c-os");
    netif_set_default(&g_netif);
    netif_set_up(&g_netif);
    netif_set_link_up(&g_netif);

    g_dhcp_started = dhcp_start(&g_netif) == ERR_OK;
    if (g_dhcp_started) serial_log("NET", "dhcp-started");
    return g_dhcp_started;
}

void network_poll(void) {
    if (!g_lwip_ready) return;
    ethernet_poll();
    sys_check_timeouts();
    http_client_poll();
    if (!g_online_reported && network_is_ready()) {
        g_online_reported = true;
        serial_log("NET", "dhcp-ready");
    }
#ifdef VECTRAS_BOOT_TEST
    network_internet_smoke_poll();
#endif
}

bool network_can_attempt(void) {
    return g_lwip_ready && g_dhcp_started;
}

bool network_is_ready(void) {
    return network_can_attempt() && dhcp_supplied_address(&g_netif);
}

const char* network_status_text(void) {
    if (!g_started) return "Network not started";
    if (g_driver == NETWORK_DRIVER_NONE) return "No supported Intel E1000 / NE2000 adapter";
    if (!g_lwip_ready) return "Network stack initialization failed";
    if (!g_dhcp_started) return "DHCP client failed to start";
    if (!dhcp_supplied_address(&g_netif)) return "Waiting for DHCP";
    return "Online";
}

bool network_get_ipv4(char* out, size_t out_size) {
    if (!out || out_size == 0 || !network_is_ready()) return false;
    return ip4addr_ntoa_r(netif_ip4_addr(&g_netif), out, (int)out_size) != NULL;
}

#include "network.h"
#include "http_client.h"
#include "ne2k.h"
#include "pit.h"
#include "io.h"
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

static uint32_t g_rand_state = 0xC05A11CEU;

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
    memcpy(netif->hwaddr, ne2k_get_mac(), ETH_HWADDR_LEN);
    netif->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP | NETIF_FLAG_ETHERNET;
    return ERR_OK;
}

static err_t ethernetif_linkoutput(struct netif* netif, struct pbuf* p) {
    (void)netif;
    if (!p || p->tot_len == 0 || p->tot_len > 1536) return ERR_BUF;

    uint8_t frame[1536];
    u16_t copied = pbuf_copy_partial(p, frame, p->tot_len, 0);
    if (copied != p->tot_len) return ERR_BUF;
    return ne2k_send(frame, copied) ? ERR_OK : ERR_IF;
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

    if (!ne2k_init()) return false;

    const uint8_t* mac = ne2k_get_mac();
    for (uint8_t i = 0; i < ETH_HWADDR_LEN; i++) {
        g_rand_state = (g_rand_state << 5) ^ (g_rand_state >> 2) ^ mac[i];
    }
    g_rand_state ^= pit_get_ticks();

    lwip_init();
    g_lwip_ready = true;
    ne2k_set_rx_callback(ethernetif_input);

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
    return g_dhcp_started;
}

void network_poll(void) {
    if (!g_lwip_ready) return;
    ne2k_poll();
    sys_check_timeouts();
    http_client_poll();
}

bool network_can_attempt(void) {
    return g_lwip_ready && g_dhcp_started;
}

bool network_is_ready(void) {
    return network_can_attempt() && dhcp_supplied_address(&g_netif);
}

const char* network_status_text(void) {
    if (!g_started) return "Network not started";
    if (!ne2k_is_ready()) return "No emulated NE2000 adapter";
    if (!g_lwip_ready) return "Network stack initialization failed";
    if (!g_dhcp_started) return "DHCP client failed to start";
    if (!dhcp_supplied_address(&g_netif)) return "Waiting for DHCP / v86 network relay";
    return "Online";
}

bool network_get_ipv4(char* out, size_t out_size) {
    if (!out || out_size == 0 || !network_is_ready()) return false;
    return ip4addr_ntoa_r(netif_ip4_addr(&g_netif), out, (int)out_size) != NULL;
}

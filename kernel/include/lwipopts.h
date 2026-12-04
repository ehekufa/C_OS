#ifndef COS_LWIPOPTS_H
#define COS_LWIPOPTS_H

/*
 * C_OS is a single-threaded, freestanding lwIP port.  Ethernet frames are
 * exchanged with the v86/Bochs NE2000-compatible PCI NIC; the host/emulator
 * supplies the virtual link and Internet gateway.
 */
#define NO_SYS                          1
#define SYS_LIGHTWEIGHT_PROT            0
#define LWIP_TIMERS                     1
#define LWIP_TIMERS_CUSTOM              0

#define LWIP_IPV4                       1
#define LWIP_IPV6                       0
#define LWIP_ETHERNET                   1
#define LWIP_ARP                        1
#define LWIP_ICMP                       1
#define LWIP_RAW                        0
#define LWIP_UDP                        1
#define LWIP_TCP                        1
#define LWIP_DHCP                       1
#define LWIP_DNS                        1
#define LWIP_IGMP                       0
#define LWIP_AUTOIP                     0
#define LWIP_NETIF_HOSTNAME             1
#define LWIP_NETIF_LINK_CALLBACK        1
#define LWIP_NETIF_STATUS_CALLBACK      1
#define LWIP_NETIF_API                  0
#define LWIP_SOCKET                     0
#define LWIP_NETCONN                    0
#define LWIP_TCPIP_CORE_LOCKING         0
#define LWIP_SINGLE_NETIF               1

/* altcp is used by the browser to share its HTTP callbacks between TCP and
 * Mbed TLS. Require a trusted, hostname-verified certificate for HTTPS. */
#define LWIP_ALTCP                      1
#define LWIP_ALTCP_TLS                  1
#define LWIP_ALTCP_TLS_MBEDTLS          1
#define ALTCP_MBEDTLS_AUTHMODE          2 /* MBEDTLS_SSL_VERIFY_REQUIRED */

#define MEM_ALIGNMENT                   4
#define MEM_SIZE                        (96 * 1024)
#define MEMP_MEM_MALLOC                 0
#define MEMP_NUM_PBUF                   32
#define MEMP_NUM_RAW_PCB                0
#define MEMP_NUM_UDP_PCB                4
#define MEMP_NUM_TCP_PCB                8
#define MEMP_NUM_TCP_PCB_LISTEN         2
#define MEMP_NUM_TCP_SEG                48
#define MEMP_NUM_SYS_TIMEOUT            10
#define MEMP_NUM_NETBUF                 0
#define MEMP_NUM_NETCONN                0
#define MEMP_NUM_TCPIP_MSG_API          0
#define MEMP_NUM_TCPIP_MSG_INPKT        0
#define MEMP_NUM_DHCP                   1
#define MEMP_NUM_DNS_API_MSG            0
#define MEMP_NUM_NETDB                  0
#define MEMP_NUM_LOCALHOSTLIST          0
#define PBUF_POOL_SIZE                  24
#define PBUF_POOL_BUFSIZE               1600
#define PBUF_LINK_HLEN                  16

#define TCP_MSS                         1460
#define TCP_WND                         (8 * TCP_MSS)
#define TCP_SND_BUF                     (8 * TCP_MSS)
#define TCP_SND_QUEUELEN                32
#define TCP_QUEUE_OOSEQ                 0
#define TCP_SNDLOWAT                    (TCP_SND_BUF / 2)
#define TCP_SNDQUEUELOWAT               8
#define TCP_MAXRTX                      8
#define TCP_SYNMAXRTX                   4
#define TCP_TMR_INTERVAL                250
#define TCP_MSL                         30000
#define TCP_FIN_WAIT_TIMEOUT            20000
#define TCP_SYN_RCVD_TIMEOUT            20000

#define LWIP_DHCP_DOES_ACD_CHECK        0
#define LWIP_DHCP_AUTOIP_COOP            0
#define LWIP_DHCP_GET_NTP_SRV            0
#define LWIP_DHCP_MAX_DNS_SERVERS        2
#define DNS_TABLE_SIZE                  4
#define DNS_MAX_NAME_LENGTH             128
#define LWIP_DNS_SECURE                 0

#define LWIP_STATS                      0
#define LWIP_STATS_DISPLAY              0
#define LWIP_DEBUG                      0
#define LWIP_CHECKSUM_CTRL_PER_NETIF    0
#define LWIP_CHECKSUM_ON_COPY           0
#define CHECKSUM_GEN_IP                 1
#define CHECKSUM_GEN_UDP                1
#define CHECKSUM_GEN_TCP                1
#define CHECKSUM_CHECK_IP               1
#define CHECKSUM_CHECK_UDP              1
#define CHECKSUM_CHECK_TCP              1
#define ETH_PAD_SIZE                    0
#define LWIP_PROVIDE_ERRNO              1

#endif

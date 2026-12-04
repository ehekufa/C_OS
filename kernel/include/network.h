#ifndef COS_NETWORK_H
#define COS_NETWORK_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Start the emulated Ethernet adapter and DHCP client. */
bool network_init(void);
void network_poll(void);
bool network_can_attempt(void);
bool network_is_ready(void);
const char* network_status_text(void);
bool network_get_ipv4(char* out, size_t out_size);

#ifdef __cplusplus
}
#endif

#endif

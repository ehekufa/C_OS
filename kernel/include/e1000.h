#ifndef COS_E1000_H
#define COS_E1000_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Intel PRO/1000 PCI adapters commonly offered by VirtualBox. */
typedef void (*e1000_rx_callback_t)(const uint8_t* frame, uint16_t length);

bool e1000_init(void);
bool e1000_is_ready(void);
const uint8_t* e1000_get_mac(void);
void e1000_set_rx_callback(e1000_rx_callback_t callback);
bool e1000_send(const uint8_t* frame, uint16_t length);
void e1000_poll(void);

#ifdef __cplusplus
}
#endif

#endif

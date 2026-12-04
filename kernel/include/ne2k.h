#ifndef COS_NE2K_H
#define COS_NE2K_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* v86 emulates a PCI Realtek 8029/NE2000 adapter. */
typedef void (*ne2k_rx_callback_t)(const uint8_t* frame, uint16_t length);

bool ne2k_init(void);
bool ne2k_is_ready(void);
const uint8_t* ne2k_get_mac(void);
void ne2k_set_rx_callback(ne2k_rx_callback_t callback);
bool ne2k_send(const uint8_t* frame, uint16_t length);
void ne2k_poll(void);

#ifdef __cplusplus
}
#endif

#endif

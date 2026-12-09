#ifndef COS_SPEAKER_H
#define COS_SPEAKER_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

void speaker_play_tone(uint32_t freq_hz);
void speaker_stop(void);
void speaker_beep_ms(uint32_t freq_hz, uint32_t duration_ms);
void speaker_set_muted(bool muted);
bool speaker_is_muted(void);
void speaker_set_volume(int vol); /* 0..100 */
int  speaker_get_volume(void);

#ifdef __cplusplus
}
#endif

#endif

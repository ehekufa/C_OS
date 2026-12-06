#ifndef COS_RAN_MINESWEEPER_H
#define COS_RAN_MINESWEEPER_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Trusted Minesweeper rule functions compiled from apps/minesweeper.rn. */
int64_t cos_ran_minesweeper_is_mine(int64_t seed, int64_t cell);
int64_t cos_ran_minesweeper_adjacent_mines(int64_t seed, int64_t cell);
int64_t cos_ran_minesweeper_board_mine_count(int64_t seed);

#ifdef __cplusplus
}
#endif

#endif

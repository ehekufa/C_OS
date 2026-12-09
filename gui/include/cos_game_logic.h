#ifndef COS_GAME_LOGIC_H
#define COS_GAME_LOGIC_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum cos_2048_direction {
    COS_2048_LEFT = 0,
    COS_2048_RIGHT,
    COS_2048_UP,
    COS_2048_DOWN
} cos_2048_direction_t;

typedef struct cos_2048_state {
    uint16_t tiles[16];
    uint32_t score;
    uint32_t random_state;
    uint8_t won;
    uint8_t game_over;
} cos_2048_state_t;

void cos_2048_reset(cos_2048_state_t* state, uint32_t seed);
/* Returns nonzero when the board changed; valid moves spawn one new tile. */
int cos_2048_move(cos_2048_state_t* state, cos_2048_direction_t direction);

typedef enum cos_tictactoe_status {
    COS_TICTACTOE_RUNNING = 0,
    COS_TICTACTOE_PLAYER_WON,
    COS_TICTACTOE_COMPUTER_WON,
    COS_TICTACTOE_DRAW
} cos_tictactoe_status_t;

typedef struct cos_tictactoe_state {
    uint8_t cells[9]; /* 0 = empty, 1 = player X, 2 = computer O. */
    cos_tictactoe_status_t status;
} cos_tictactoe_state_t;

void cos_tictactoe_reset(cos_tictactoe_state_t* state);
/* A legal player move is followed by a deterministic computer response. */
int cos_tictactoe_play(cos_tictactoe_state_t* state, int cell);

#ifdef __cplusplus
}
#endif

#endif /* COS_GAME_LOGIC_H */

#include "cos_game_logic.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>

static uint32_t tile_sum(const cos_2048_state_t* state) {
    uint32_t sum = 0;
    for (int i = 0; i < 16; ++i) sum += state->tiles[i];
    return sum;
}

static void test_2048_reset_and_merge(void) {
    cos_2048_state_t first;
    cos_2048_state_t second;
    cos_2048_reset(&first, 1234U);
    cos_2048_reset(&second, 1234U);
    assert(tile_sum(&first) >= 4U && tile_sum(&first) <= 8U);
    for (int i = 0; i < 16; ++i) assert(first.tiles[i] == second.tiles[i]);

    for (int i = 0; i < 16; ++i) first.tiles[i] = 0;
    first.score = 0;
    first.game_over = 0;
    first.won = 0;
    first.random_state = 1U;
    first.tiles[0] = 2;
    first.tiles[1] = 2;
    first.tiles[2] = 2;
    first.tiles[3] = 2;
    assert(cos_2048_move(&first, COS_2048_LEFT));
    assert(first.tiles[0] == 4 && first.tiles[1] == 4);
    assert(first.score == 8);
    assert(tile_sum(&first) == 10U); /* Eight after merges plus one spawned two. */
}

static void test_2048_noop_and_win(void) {
    cos_2048_state_t state = {0};
    state.random_state = 7U;
    state.tiles[0] = 2;
    assert(!cos_2048_move(&state, COS_2048_LEFT));
    assert(state.tiles[0] == 2);

    for (int i = 0; i < 16; ++i) state.tiles[i] = 0;
    state.score = 0;
    state.game_over = 0;
    state.won = 0;
    state.tiles[0] = 1024;
    state.tiles[1] = 1024;
    assert(cos_2048_move(&state, COS_2048_LEFT));
    assert(state.won);
    assert(state.score == 2048U);

    for (int i = 0; i < 16; ++i)
        state.tiles[i] = (uint16_t)(((i + i / 4) & 1) ? 4 : 2);
    state.game_over = 0;
    assert(!cos_2048_move(&state, COS_2048_LEFT));
    assert(state.game_over);
}

static void test_tictactoe_computer_blocks_and_terminal_state(void) {
    cos_tictactoe_state_t game;
    cos_tictactoe_reset(&game);
    assert(cos_tictactoe_play(&game, 0));
    assert(game.cells[0] == 1);
    assert(game.cells[4] == 2); /* The computer takes the center. */

    game.cells[1] = 1;
    game.cells[4] = 2;
    assert(cos_tictactoe_play(&game, 6));
    assert(game.cells[2] == 2); /* The computer blocks the top row. */
    assert(game.status == COS_TICTACTOE_RUNNING);
    assert(!cos_tictactoe_play(&game, 2)); /* Occupied squares cannot be replayed. */

    cos_tictactoe_reset(&game);
    game.cells[0] = 1;
    game.cells[1] = 1;
    assert(cos_tictactoe_play(&game, 2));
    assert(game.status == COS_TICTACTOE_PLAYER_WON);
    assert(!cos_tictactoe_play(&game, 3));
}

int main(void) {
    test_2048_reset_and_merge();
    test_2048_noop_and_win();
    test_tictactoe_computer_blocks_and_terminal_state();
    puts("C_OS game logic tests passed");
    return 0;
}

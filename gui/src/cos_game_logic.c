#include "cos_game_logic.h"

static uint32_t next_random(uint32_t* state) {
    *state = *state * 1664525U + 1013904223U;
    return *state;
}

static int spawn_tile(cos_2048_state_t* state) {
    int empty[16];
    int count = 0;
    for (int i = 0; i < 16; ++i) {
        if (state->tiles[i] == 0) empty[count++] = i;
    }
    if (count == 0) return 0;
    const uint32_t choice = next_random(&state->random_state);
    const int cell = empty[choice % (uint32_t)count];
    state->tiles[cell] = (next_random(&state->random_state) % 10U == 0U) ? 4U : 2U;
    return 1;
}

static void refresh_2048_status(cos_2048_state_t* state) {
    int has_empty = 0;
    int has_move = 0;
    for (int row = 0; row < 4; ++row) {
        for (int column = 0; column < 4; ++column) {
            const int cell = row * 4 + column;
            const uint16_t value = state->tiles[cell];
            if (value == 0) has_empty = 1;
            if (value >= 2048U) state->won = 1;
            if (column < 3 && value != 0 && value == state->tiles[cell + 1])
                has_move = 1;
            if (row < 3 && value != 0 && value == state->tiles[cell + 4])
                has_move = 1;
        }
    }
    state->game_over = (uint8_t)(!has_empty && !has_move);
}

void cos_2048_reset(cos_2048_state_t* state, uint32_t seed) {
    if (!state) return;
    for (int i = 0; i < 16; ++i) state->tiles[i] = 0;
    state->score = 0;
    state->random_state = seed ? seed : 0xC05A2048U;
    state->won = 0;
    state->game_over = 0;
    (void)spawn_tile(state);
    (void)spawn_tile(state);
    refresh_2048_status(state);
}

static int line_cell(cos_2048_direction_t direction, int line, int offset) {
    switch (direction) {
        case COS_2048_LEFT:  return line * 4 + offset;
        case COS_2048_RIGHT: return line * 4 + (3 - offset);
        case COS_2048_UP:    return offset * 4 + line;
        case COS_2048_DOWN:  return (3 - offset) * 4 + line;
        default:             return -1;
    }
}

int cos_2048_move(cos_2048_state_t* state, cos_2048_direction_t direction) {
    if (!state || direction < COS_2048_LEFT || direction > COS_2048_DOWN ||
        state->game_over) return 0;

    int changed = 0;
    for (int line = 0; line < 4; ++line) {
        uint16_t packed[4];
        uint16_t output[4] = {0, 0, 0, 0};
        int packed_count = 0;
        for (int offset = 0; offset < 4; ++offset) {
            const int cell = line_cell(direction, line, offset);
            if (state->tiles[cell] != 0) packed[packed_count++] = state->tiles[cell];
        }

        int output_count = 0;
        for (int i = 0; i < packed_count; ++i) {
            uint16_t value = packed[i];
            if (i + 1 < packed_count && packed[i] == packed[i + 1] && value < 32768U) {
                value = (uint16_t)(value * 2U);
                state->score += value;
                ++i;
            }
            output[output_count++] = value;
        }

        for (int offset = 0; offset < 4; ++offset) {
            const int cell = line_cell(direction, line, offset);
            if (state->tiles[cell] != output[offset]) changed = 1;
            state->tiles[cell] = output[offset];
        }
    }

    if (changed) (void)spawn_tile(state);
    refresh_2048_status(state);
    return changed;
}

void cos_tictactoe_reset(cos_tictactoe_state_t* state) {
    if (!state) return;
    for (int i = 0; i < 9; ++i) state->cells[i] = 0;
    state->status = COS_TICTACTOE_RUNNING;
}

static cos_tictactoe_status_t tictactoe_result(const uint8_t cells[9]) {
    static const uint8_t lines[8][3] = {
        {0, 1, 2}, {3, 4, 5}, {6, 7, 8},
        {0, 3, 6}, {1, 4, 7}, {2, 5, 8},
        {0, 4, 8}, {2, 4, 6}
    };
    for (int line = 0; line < 8; ++line) {
        const uint8_t mark = cells[lines[line][0]];
        if (mark != 0 && mark == cells[lines[line][1]] && mark == cells[lines[line][2]])
            return mark == 1 ? COS_TICTACTOE_PLAYER_WON : COS_TICTACTOE_COMPUTER_WON;
    }
    for (int i = 0; i < 9; ++i) if (cells[i] == 0) return COS_TICTACTOE_RUNNING;
    return COS_TICTACTOE_DRAW;
}

static int tictactoe_choose_computer_move(const uint8_t cells[9]) {
    /* Win immediately when possible; otherwise block an immediate player win. */
    for (uint8_t mark = 2; mark >= 1; --mark) {
        for (int cell = 0; cell < 9; ++cell) {
            if (cells[cell] != 0) continue;
            uint8_t candidate[9];
            for (int i = 0; i < 9; ++i) candidate[i] = cells[i];
            candidate[cell] = mark;
            const cos_tictactoe_status_t result = tictactoe_result(candidate);
            if ((mark == 2 && result == COS_TICTACTOE_COMPUTER_WON) ||
                (mark == 1 && result == COS_TICTACTOE_PLAYER_WON)) return cell;
        }
        if (mark == 1) break;
    }
    if (cells[4] == 0) return 4;
    static const uint8_t preferred[8] = {0, 2, 6, 8, 1, 3, 5, 7};
    for (int i = 0; i < 8; ++i)
        if (cells[preferred[i]] == 0) return preferred[i];
    return -1;
}

int cos_tictactoe_play(cos_tictactoe_state_t* state, int cell) {
    if (!state || cell < 0 || cell >= 9 || state->status != COS_TICTACTOE_RUNNING ||
        state->cells[cell] != 0) return 0;

    state->cells[cell] = 1;
    state->status = tictactoe_result(state->cells);
    if (state->status != COS_TICTACTOE_RUNNING) return 1;

    const int computer_cell = tictactoe_choose_computer_move(state->cells);
    if (computer_cell >= 0) state->cells[computer_cell] = 2;
    state->status = tictactoe_result(state->cells);
    return 1;
}

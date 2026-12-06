#include <assert.h>
#include <stdio.h>

#include "ran_minesweeper.h"
#include "serial.h"

/* Runtime faults are not expected in this bounded, fixed-input test. */
void serial_log(const char* tag, const char* message) {
    (void)tag;
    (void)message;
}

int main(void) {
    static const int64_t seeds[] = {1, 7, 12345, 2147483646};
    assert(cos_ran_minesweeper_is_mine(12345, -1) == 0);
    assert(cos_ran_minesweeper_is_mine(12345, 81) == 0);
    assert(cos_ran_minesweeper_adjacent_mines(12345, -1) == 0);
    assert(cos_ran_minesweeper_adjacent_mines(12345, 81) == 0);
    for (size_t s = 0; s < sizeof(seeds) / sizeof(seeds[0]); ++s) {
        const int64_t seed = seeds[s];
        assert(cos_ran_minesweeper_board_mine_count(seed) == 10);
        int count = 0;
        for (int cell = 0; cell < 81; ++cell) {
            const int row = cell / 9;
            const int column = cell % 9;
            int64_t mine = cos_ran_minesweeper_is_mine(seed, cell);
            int64_t adjacent = cos_ran_minesweeper_adjacent_mines(seed, cell);
            assert(mine == 0 || mine == 1);
            assert(adjacent >= 0 && adjacent <= 8);
            count += (int)mine;

            int expected_adjacent = 0;
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    const int next_row = row + dy;
                    const int next_column = column + dx;
                    if ((dx != 0 || dy != 0) && next_row >= 0 && next_row < 9 &&
                        next_column >= 0 && next_column < 9) {
                        expected_adjacent +=
                            (int)cos_ran_minesweeper_is_mine(seed, next_row * 9 + next_column);
                    }
                }
            }
            assert(adjacent == expected_adjacent);
        }
        assert(count == 10);
    }
    puts("Ran Minesweeper rules passed (exactly 10 distinct mines per seed)");
    return 0;
}

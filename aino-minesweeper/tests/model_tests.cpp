// 规则层回归测试：不创建窗口，直接跑模型。
#include "../model.hpp"

#include <cstdio>
#include <cstdlib>
#include <vector>

using minesweeper::Cell;
using minesweeper::Difficulty;
using minesweeper::Game;
using minesweeper::Status;

static int failures = 0;

#define CHECK(condition, message)                                                       \
    do {                                                                                \
        if (!(condition)) {                                                             \
            std::printf("  [FAIL] %s  (%s:%d)\n", (message), __FILE__, __LINE__);       \
            ++failures;                                                                 \
        }                                                                               \
    } while (0)

static std::vector<Difficulty> difficulties() {
    return {minesweeper::beginner_difficulty(), minesweeper::intermediate_difficulty(),
            minesweeper::expert_difficulty()};
}

static bool has_mine_near(const Game& game, int row, int col) {
    for (int dr = -1; dr <= 1; ++dr) {
        for (int dc = -1; dc <= 1; ++dc) {
            const Cell* cell = game.cell_at(row + dr, col + dc);
            if (cell && cell->mine)
                return true;
        }
    }
    return false;
}

static void test_first_click_is_blank() {
    std::printf("first click is always an empty 3x3\n");
    for (const Difficulty& difficulty : difficulties()) {
        for (std::uint32_t seed = 1; seed <= 40; ++seed) {
            Game game(difficulty, seed);
            CHECK(game.status() == Status::Ready, "new game is ready");
            CHECK(!game.generated(), "board is generated lazily");
            const int row = int(seed) % difficulty.rows;
            const int col = int(seed * 7) % difficulty.cols;
            CHECK(game.reveal(row, col), "first reveal accepted");
            CHECK(game.status() == Status::Playing, "first click starts the game");
            CHECK(game.generated(), "first click generates mines");
            CHECK(game.cell(row, col).revealed, "first click is revealed");
            CHECK(game.cell(row, col).adjacent == 0, "first click cell is blank");
            CHECK(!has_mine_near(game, row, col), "3x3 around first click is clear");
            CHECK(game.opened() >= 1, "first click opens at least one cell");
            CHECK(game.bbbv() >= 1, "3BV is positive");
        }
    }
}

static void test_flagging_and_direct_open() {
    std::printf("flagging, unflagging, direct open of a flag\n");
    Game game(minesweeper::beginner_difficulty(), 7);
    CHECK(game.toggle_flag(3, 3), "can flag before first click");
    CHECK(game.cell(3, 3).flagged, "flag set");
    CHECK(game.flags() == 1, "flag count increments");
    CHECK(game.toggle_flag(3, 3), "can unflag");
    CHECK(!game.cell(3, 3).flagged, "flag cleared");
    CHECK(game.flags() == 0, "flag count decrements");

    CHECK(game.toggle_flag(4, 4), "flag first click cell");
    CHECK(game.reveal(4, 4), "left click on a flag is accepted");
    CHECK(!game.cell(4, 4).flagged, "direct open clears the flag");
    CHECK(game.cell(4, 4).revealed, "direct open reveals the cell");
    CHECK(game.cell(4, 4).adjacent == 0, "direct open is still the safe first click");
    CHECK(game.flags() == 0, "flag count stays consistent");

    const Cell* open = game.cell_at(4, 4);
    CHECK(open && game.toggle_flag(4, 4) == false, "revealed cells cannot be flagged");
}

static void test_right_click_has_no_question_state() {
    std::printf("right click only toggles between clear and flag\n");
    Game game(minesweeper::beginner_difficulty(), 11);
    for (int i = 0; i < 5; ++i) {
        CHECK(game.toggle_flag(2, 2), "toggle accepted");
        CHECK(game.cell(2, 2).flagged == (i % 2 == 0), "only two visual states");
    }
}

static void test_chord() {
    std::printf("quick-open (chord) with matching and wrong flags\n");
    bool exercised = false;
    for (std::uint32_t seed = 1; seed <= 200 && !exercised; ++seed) {
        Game game(minesweeper::beginner_difficulty(), seed);
        game.reveal(4, 4);
        if (game.status() != Status::Playing)
            continue;
        for (int row = 0; row < game.rows() && !exercised; ++row) {
            for (int col = 0; col < game.cols() && !exercised; ++col) {
                const Cell& center = game.cell(row, col);
                if (!center.revealed || center.adjacent <= 0)
                    continue;
                std::vector<std::pair<int, int>> mines, hidden;
                for (int dr = -1; dr <= 1; ++dr) {
                    for (int dc = -1; dc <= 1; ++dc) {
                        if (!dr && !dc)
                            continue;
                        const Cell* neighbor = game.cell_at(row + dr, col + dc);
                        if (!neighbor)
                            continue;
                        if (neighbor->mine && !neighbor->flagged)
                            mines.push_back({row + dr, col + dc});
                        if (!neighbor->mine && !neighbor->revealed && !neighbor->flagged)
                            hidden.push_back({row + dr, col + dc});
                    }
                }
                if (int(mines.size()) != center.adjacent || hidden.empty())
                    continue;
                for (auto [r, c] : mines)
                    game.toggle_flag(r, c);
                game.reveal(row, col);
                CHECK(game.status() == Status::Playing, "correct chord is safe");
                bool all_open = true;
                for (auto [r, c] : hidden) {
                    if (!game.cell(r, c).revealed)
                        all_open = false;
                }
                CHECK(all_open, "correct chord opens all unflagged neighbors");
                exercised = true;
            }
        }
    }
    CHECK(exercised, "chord scenario was exercised");

    // 错旗：数字旁插错一面旗，凑够数量后快速翻开应当踩雷。
    bool wrong_chord_exercised = false;
    for (std::uint32_t seed = 1; seed <= 200 && !wrong_chord_exercised; ++seed) {
        Game game(minesweeper::beginner_difficulty(), seed);
        game.reveal(4, 4);
        if (game.status() != Status::Playing)
            continue;
        for (int row = 0; row < game.rows() && !wrong_chord_exercised; ++row) {
            for (int col = 0; col < game.cols() && !wrong_chord_exercised; ++col) {
                const Cell& center = game.cell(row, col);
                if (!center.revealed || center.adjacent <= 0)
                    continue;
                int safe_hidden = 0;
                for (int dr = -1; dr <= 1; ++dr) {
                    for (int dc = -1; dc <= 1; ++dc) {
                        const Cell* neighbor = game.cell_at(row + dr, col + dc);
                        if (neighbor && !neighbor->mine && !neighbor->revealed &&
                            !neighbor->flagged)
                            ++safe_hidden;
                    }
                }
                if (safe_hidden == 0)
                    continue;
                // 只插 center.adjacent 个错旗会撞到“被标记的安全格不打开”，
                // 因此故意把一面旗插到安全格上，数量仍凑够，翻开时先碰雷。
                int placed = 0;
                for (int dr = -1; dr <= 1 && placed < center.adjacent; ++dr) {
                    for (int dc = -1; dc <= 1 && placed < center.adjacent; ++dc) {
                        const Cell* neighbor = game.cell_at(row + dr, col + dc);
                        if (neighbor && !neighbor->mine && !neighbor->revealed &&
                            !neighbor->flagged) {
                            game.toggle_flag(row + dr, col + dc);
                            ++placed;
                        }
                    }
                }
                if (placed != center.adjacent)
                    continue;
                game.reveal(row, col);
                CHECK(game.status() == Status::Lost, "wrong flags make chord explode");
                wrong_chord_exercised = true;
            }
        }
    }
    CHECK(wrong_chord_exercised, "wrong-flag chord scenario was exercised");
}

static void test_loss_and_win() {
    std::printf("loss, win, and automatic mine flags\n");
    for (std::uint32_t seed = 1; seed <= 20; ++seed) {
        Game lost(minesweeper::beginner_difficulty(), seed);
        lost.reveal(4, 4);
        int mine_row = -1, mine_col = -1;
        for (int row = 0; row < lost.rows() && mine_row < 0; ++row) {
            for (int col = 0; col < lost.cols(); ++col) {
                if (lost.cell(row, col).mine) {
                    mine_row = row;
                    mine_col = col;
                    break;
                }
            }
        }
        CHECK(mine_row >= 0, "board has mines");
        lost.reveal(mine_row, mine_col);
        CHECK(lost.status() == Status::Lost, "revealing a mine loses");
        CHECK(lost.exploded_at() == mine_row * lost.cols() + mine_col, "explosion position recorded");
    }

    for (const Difficulty& difficulty : difficulties()) {
        for (std::uint32_t seed = 1; seed <= 20; ++seed) {
            Game game(difficulty, seed);
            game.reveal(difficulty.rows / 2, difficulty.cols / 2);
            for (int row = 0; row < game.rows(); ++row) {
                for (int col = 0; col < game.cols(); ++col) {
                    if (!game.cell(row, col).mine && !game.cell(row, col).revealed)
                        game.reveal(row, col);
                }
            }
            CHECK(game.status() == Status::Won, "opening every safe cell wins");
            CHECK(game.opened() == game.safe_total(), "all safe cells opened");
            CHECK(game.flags() == game.mines(), "all mines auto-flagged on win");
            bool all_mines_flagged = true;
            for (int row = 0; row < game.rows(); ++row) {
                for (int col = 0; col < game.cols(); ++col) {
                    if (game.cell(row, col).mine && !game.cell(row, col).flagged)
                        all_mines_flagged = false;
                }
            }
            CHECK(all_mines_flagged, "auto flags are on mines");
            CHECK(game.reveal(0, 0) == false, "finished game rejects actions");
        }
    }
}

int main() {
    test_first_click_is_blank();
    test_flagging_and_direct_open();
    test_right_click_has_no_question_state();
    test_chord();
    test_loss_and_win();
    if (failures == 0) {
        std::printf("\nall model tests passed\n");
        return EXIT_SUCCESS;
    }
    std::printf("\n%d model test(s) failed\n", failures);
    return EXIT_FAILURE;
}

// aino 扫雷 —— 纯规则层，不依赖 UI，便于单元测试。
#pragma once

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <numeric>
#include <queue>
#include <random>
#include <string>
#include <vector>

namespace minesweeper {

struct Difficulty {
    std::string name;
    std::string short_name;
    int rows = 9;
    int cols = 9;
    int mines = 10;
};

inline Difficulty beginner_difficulty() { return {"初级", "9 × 9", 9, 9, 10}; }
inline Difficulty intermediate_difficulty() { return {"中级", "16 × 16", 16, 16, 40}; }
inline Difficulty expert_difficulty() { return {"高级", "30 × 16", 16, 30, 99}; }

enum class Status { Ready, Playing, Won, Lost };

struct Cell {
    bool mine = false;
    bool revealed = false;
    bool flagged = false;
    bool exploded = false;
    int adjacent = 0;
};

// 一局扫雷。所有“翻开/标记”动作都在调用当帧立即生效。
// 第一次左键翻开时才布置地雷，并保证点击格及周围 3×3 没有雷。
class Game {
public:
    using Clock = std::chrono::steady_clock;

    explicit Game(const Difficulty& difficulty = beginner_difficulty(), std::uint32_t seed = 0)
        : rng_(seed ? seed : std::random_device{}()) {
        reset(difficulty);
    }

    void reset(const Difficulty& difficulty) {
        difficulty_ = difficulty;
        rows_ = std::max(3, difficulty_.rows);
        cols_ = std::max(3, difficulty_.cols);
        mines_ = std::clamp(difficulty_.mines, 1, rows_ * cols_ - 1);
        cells_.assign(std::size_t(rows_ * cols_), Cell{});
        status_ = Status::Ready;
        start_ = Clock::time_point{};
        elapsed_ = 0.0;
        opened_ = 0;
        flags_ = 0;
        bbbv_ = 0;
        generated_ = false;
        exploded_at_ = -1;
    }

    void reset() { reset(difficulty_); }

    // 供逻辑测试复现实验；不参与正常 UI。
    void set_seed(std::uint32_t seed) { rng_.seed(seed); }

    // ---- 动作 ----
    // 左键：未翻开 -> 翻开；已翻开的数字 -> 快速翻开；带旗 -> 直接翻开。
    // 返回 false 只表示坐标越界或已终局，UI 可以忽略。
    bool reveal(int row, int col) {
        if (!inside(row, col) || finished())
            return false;

        if (status_ == Status::Ready) {
            const int index = row * cols_ + col;
            if (cells_[index].flagged) {
                cells_[index].flagged = false;
                --flags_;
            }
            generate(row, col);
            open_cell(row, col);
            settle();
            return true;
        }

        Cell& cell = cells_[row * cols_ + col];
        if (!cell.revealed) {
            if (cell.flagged) {
                cell.flagged = false;
                --flags_;
            }
            open_cell(row, col);
            settle();
            return true;
        }
        if (cell.adjacent > 0) {
            chord(row, col);
            settle();
            return true;
        }
        return true;
    }

    // 右键：只有未翻开的格子可标记/取消标记。没有问号状态。
    bool toggle_flag(int row, int col) {
        if (!inside(row, col) || finished())
            return false;
        Cell& cell = cells_[row * cols_ + col];
        if (cell.revealed)
            return false;
        cell.flagged = !cell.flagged;
        flags_ += cell.flagged ? 1 : -1;
        return true;
    }

    void sync() {
        if (status_ == Status::Playing && start_ != Clock::time_point{})
            elapsed_ = std::chrono::duration<double>(Clock::now() - start_).count();
    }

    // ---- 查询 ----
    int rows() const { return rows_; }
    int cols() const { return cols_; }
    int mines() const { return mines_; }
    int flags() const { return flags_; }
    int remaining_mines() const { return mines_ - flags_; }
    int opened() const { return opened_; }
    int safe_total() const { return rows_ * cols_ - mines_; }
    int bbbv() const { return bbbv_; }
    int exploded_at() const { return exploded_at_; }
    Status status() const { return status_; }
    bool generated() const { return generated_; }
    bool finished() const { return status_ == Status::Won || status_ == Status::Lost; }
    const Difficulty& difficulty() const { return difficulty_; }
    const Cell& cell(int row, int col) const { return cells_[std::size_t(row * cols_ + col)]; }
    const Cell* cell_at(int row, int col) const {
        return inside(row, col) ? &cells_[std::size_t(row * cols_ + col)] : nullptr;
    }
    double elapsed() const { return elapsed_; }

    // 失败后用于红色提示“错误标记”。
    bool wrong_flag(int row, int col) const {
        const Cell* c = cell_at(row, col);
        return c && status_ == Status::Lost && c->flagged && !c->mine;
    }

private:
    bool inside(int row, int col) const {
        return row >= 0 && row < rows_ && col >= 0 && col < cols_;
    }

    void generate(int safe_row, int safe_col) {
        generated_ = true;
        const int total = rows_ * cols_;
        std::vector<int> pool;
        pool.reserve(std::size_t(total));
        for (int index = 0; index < total; ++index) {
            const int row = index / cols_, col = index % cols_;
            if (std::abs(row - safe_row) <= 1 && std::abs(col - safe_col) <= 1)
                continue;
            pool.push_back(index);
        }
        // 极端密度下 3×3 保护会挤掉太多候选；保证点击格本身永远不是雷。
        if (int(pool.size()) < mines_) {
            pool.clear();
            for (int index = 0; index < total; ++index) {
                if (index != safe_row * cols_ + safe_col)
                    pool.push_back(index);
            }
        }
        std::shuffle(pool.begin(), pool.end(), rng_);
        for (int i = 0; i < mines_ && i < int(pool.size()); ++i)
            cells_[std::size_t(pool[std::size_t(i)])].mine = true;

        for (int row = 0; row < rows_; ++row) {
            for (int col = 0; col < cols_; ++col) {
                Cell& cell = cells_[std::size_t(row * cols_ + col)];
                int count = 0;
                for_each_neighbor(row, col, [&](int r, int c) {
                    if (cells_[std::size_t(r * cols_ + c)].mine)
                        ++count;
                });
                cell.adjacent = count;
            }
        }
        bbbv_ = compute_bbbv();
        status_ = Status::Playing;
        start_ = Clock::now();
    }

    void open_cell(int row, int col) {
        Cell& cell = cells_[std::size_t(row * cols_ + col)];
        if (cell.revealed || cell.flagged)
            return;
        if (cell.mine) {
            cell.revealed = true;
            cell.exploded = true;
            exploded_at_ = row * cols_ + col;
            status_ = Status::Lost;
            elapsed_ = start_ == Clock::time_point{}
                           ? 0.0
                           : std::chrono::duration<double>(Clock::now() - start_).count();
            return;
        }

        // 0 格用队列铺开；数字边界照常翻开，但不会继续穿透。
        std::queue<int> pending;
        cell.revealed = true;
        ++opened_;
        if (cell.adjacent == 0)
            pending.push(row * cols_ + col);
        while (!pending.empty() && status_ != Status::Lost) {
            const int index = pending.front();
            pending.pop();
            const int r = index / cols_, c = index % cols_;
            for_each_neighbor(r, c, [&](int nr, int nc) {
                Cell& next = cells_[std::size_t(nr * cols_ + nc)];
                if (next.revealed || next.flagged || next.mine)
                    return;
                next.revealed = true;
                ++opened_;
                if (next.adjacent == 0)
                    pending.push(nr * cols_ + nc);
            });
        }
    }

    void chord(int row, int col) {
        const Cell& center = cells_[std::size_t(row * cols_ + col)];
        int flagged = 0;
        for_each_neighbor(row, col, [&](int r, int c) {
            if (cells_[std::size_t(r * cols_ + c)].flagged)
                ++flagged;
        });
        if (flagged != center.adjacent)
            return;

        for_each_neighbor(row, col, [&](int r, int c) {
            if (status_ == Status::Lost)
                return;
            const Cell& next = cells_[std::size_t(r * cols_ + c)];
            if (!next.revealed && !next.flagged)
                open_cell(r, c);
        });
    }

    void settle() {
        if (status_ == Status::Lost || status_ == Status::Won)
            return;
        if (opened_ != safe_total())
            return;
        status_ = Status::Won;
        elapsed_ = start_ == Clock::time_point{}
                       ? 0.0
                       : std::chrono::duration<double>(Clock::now() - start_).count();
        for (Cell& cell : cells_) {
            if (cell.mine && !cell.flagged) {
                cell.flagged = true;
                ++flags_;
            }
        }
    }

    template <class Fn>
    void for_each_neighbor(int row, int col, Fn&& fn) const {
        for (int dr = -1; dr <= 1; ++dr) {
            for (int dc = -1; dc <= 1; ++dc) {
                if (dr == 0 && dc == 0)
                    continue;
                const int r = row + dr, c = col + dc;
                if (inside(r, c))
                    fn(r, c);
            }
        }
    }

    int compute_bbbv() const {
        const int total = rows_ * cols_;
        std::vector<char> seen(std::size_t(total), 0);
        int openings = 0, isolated_numbers = 0;
        auto zero_at = [&](int row, int col) {
            return inside(row, col) && cells_[std::size_t(row * cols_ + col)].adjacent == 0 &&
                   !cells_[std::size_t(row * cols_ + col)].mine;
        };

        for (int index = 0; index < total; ++index) {
            const Cell& cell = cells_[std::size_t(index)];
            if (cell.mine || cell.adjacent != 0 || seen[std::size_t(index)])
                continue;
            ++openings;
            std::queue<int> pending;
            pending.push(index);
            seen[std::size_t(index)] = 1;
            while (!pending.empty()) {
                const int current = pending.front();
                pending.pop();
                const int row = current / cols_, col = current % cols_;
                for_each_neighbor(row, col, [&](int r, int c) {
                    const int next = r * cols_ + c;
                    if (!seen[std::size_t(next)] && zero_at(r, c)) {
                        seen[std::size_t(next)] = 1;
                        pending.push(next);
                    }
                });
            }
        }

        for (int index = 0; index < total; ++index) {
            const Cell& cell = cells_[std::size_t(index)];
            if (cell.mine || cell.adjacent == 0)
                continue;
            const int row = index / cols_, col = index % cols_;
            bool touches_zero = false;
            for_each_neighbor(row, col, [&](int r, int c) {
                if (zero_at(r, c))
                    touches_zero = true;
            });
            if (!touches_zero)
                ++isolated_numbers;
        }
        return openings + isolated_numbers;
    }

    Difficulty difficulty_;
    int rows_ = 9;
    int cols_ = 9;
    int mines_ = 10;
    std::vector<Cell> cells_;
    Status status_ = Status::Ready;
    bool generated_ = false;
    int opened_ = 0;
    int flags_ = 0;
    int bbbv_ = 0;
    int exploded_at_ = -1;
    double elapsed_ = 0.0;
    Clock::time_point start_{};
    std::mt19937 rng_;
};

} // namespace minesweeper

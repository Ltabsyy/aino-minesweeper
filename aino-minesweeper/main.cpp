// aino 扫雷 —— aino 单头文件 UI 库示例
//
// 交互约定：
//   · 左键按下立即翻开；已翻开的数字在旗数正确时快速翻开；带旗格直接翻开。
//   · 右键按下立即标记/取消标记，没有问号状态。
//   · 按住左/右键拖动，经过的格子连续操作（每个格子每次拖动只处理一次）。
//   · Ctrl + 滚轮缩放，Ctrl + 左键拖动地图。
//   · 第一次翻开保证是空格，并保证周围 3×3 无雷。
#define AINO_IMPLEMENTATION
#include "aino.hpp"

#include "model.hpp"

#ifdef _WIN32
#include <dwmapi.h>
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using aino::Color;
using aino::Cursor;
using aino::Rect;
using aino::Style;
using aino::Ui;
using aino::Window;
using aino::WindowConfig;
using aino::Vec2;

namespace {

constexpr float kBaseCell = 34.0f;
constexpr float kSidebar = 232.0f;
constexpr float kPagePad = 28.0f;
constexpr float kMinZoom = 0.45f;
constexpr float kMaxZoom = 2.8f;

struct Palette {
    Color page;
    Color sidebar;
    Color stage;
    Color card;
    Color border;
    Color board_base;
    Color hidden_top;
    Color hidden_bottom;
    Color hidden_border;
    Color hidden_highlight;
    Color open_bg;
    Color open_border;
    Color open_highlight;
    Color number[9];
    Color flag;
    Color flag_dark;
    Color mine;
    Color shadow;
};

Palette make_palette(const aino::Theme& theme, bool dark) {
    Palette p{};
    if (!dark) {
        p.page = Color::hex(0xF5F5F7);
        p.sidebar = Color::hex(0xEFEFF2);
        p.stage = Color::hex(0xEBEBEF);
        p.card = Color::hex(0xFFFFFF);
        p.border = Color::rgba(0, 0, 0, 20);
        p.board_base = Color::hex(0xC9CBD3);
        p.hidden_top = Color::hex(0xFDFDFE);
        p.hidden_bottom = Color::hex(0xE4E5EA);
        p.hidden_border = Color::rgba(255, 255, 255, 215);
        p.hidden_highlight = Color::rgba(255, 255, 255, 220);
        p.open_bg = Color::hex(0xDEE0E6);
        p.open_border = Color::rgba(0, 0, 0, 20);
        p.open_highlight = Color::rgba(255, 255, 255, 70);
        p.number[0] = theme.label;
        p.number[1] = Color::hex(0x2468D8);
        p.number[2] = Color::hex(0x23824B);
        p.number[3] = Color::hex(0xD13B3B);
        p.number[4] = Color::hex(0x6244A8);
        p.number[5] = Color::hex(0x9A4E20);
        p.number[6] = Color::hex(0x167C7C);
        p.number[7] = Color::hex(0x2C2C30);
        p.number[8] = Color::hex(0x777780);
        p.flag = Color::hex(0xE23B3B);
        p.flag_dark = Color::hex(0xA82424);
        p.mine = Color::hex(0x303036);
        p.shadow = Color::rgba(0, 0, 0, 34);
    } else {
        p.page = Color::hex(0x1E1E20);
        p.sidebar = Color::hex(0x19191B);
        p.stage = Color::hex(0x202023);
        p.card = Color::hex(0x28282C);
        p.border = Color::rgba(255, 255, 255, 22);
        p.board_base = Color::hex(0x111113);
        p.hidden_top = Color::hex(0x3B3B42);
        p.hidden_bottom = Color::hex(0x2B2B31);
        p.hidden_border = Color::rgba(255, 255, 255, 22);
        p.hidden_highlight = Color::rgba(255, 255, 255, 32);
        p.open_bg = Color::hex(0x222226);
        p.open_border = Color::rgba(0, 0, 0, 70);
        p.open_highlight = Color::rgba(255, 255, 255, 10);
        p.number[0] = theme.label;
        p.number[1] = Color::hex(0x74A9FF);
        p.number[2] = Color::hex(0x5FD58A);
        p.number[3] = Color::hex(0xFF7A7A);
        p.number[4] = Color::hex(0xBE9DFF);
        p.number[5] = Color::hex(0xE8A26A);
        p.number[6] = Color::hex(0x5CD5D5);
        p.number[7] = Color::hex(0xE7E7EC);
        p.number[8] = Color::hex(0x9A9AA3);
        p.flag = Color::hex(0xFF5A5A);
        p.flag_dark = Color::hex(0xC93434);
        p.mine = Color::hex(0xE4E4EA);
        p.shadow = Color::rgba(0, 0, 0, 120);
    }
    return p;
}

std::string format_clock(double seconds) {
    const int total = std::max(0, int(std::floor(seconds + 0.0001)));
    char text[32];
    if (total >= 3600)
        std::snprintf(text, sizeof(text), "%d:%02d:%02d", total / 3600, (total / 60) % 60,
                      total % 60);
    else
        std::snprintf(text, sizeof(text), "%02d:%02d", total / 60, total % 60);
    return text;
}

std::string format_counter(int value) {
    char text[16];
    std::snprintf(text, sizeof(text), "%03d", value);
    return text;
}

const char* status_text(minesweeper::Status status) {
    switch (status) {
        case minesweeper::Status::Ready:   return "等待开始";
        case minesweeper::Status::Playing: return "进行中";
        case minesweeper::Status::Won:     return "已完成";
        case minesweeper::Status::Lost:    return "已结束";
    }
    return "";
}

struct Layout {
    Rect sidebar;
    Rect content;
    Rect title;
    Rect subtitle;
    Rect fit_button;
    Rect new_button;
    Rect status_row;
    Rect mine_chip;
    Rect bbbv_chip;
    Rect time_chip;
    Rect face;
    Rect viewport;
    Rect footer;

    Rect difficulty_row(int index) const {
        return Rect(16.0f, 114.0f + index * 48.0f, kSidebar - 32.0f, 44.0f);
    }
    Rect operations_card() const { return Rect(16.0f, 300.0f, kSidebar - 32.0f, 176.0f); }
    Rect stats_card(float height) const {
        return Rect(16.0f, height - 38.0f - 26.0f - 112.0f, kSidebar - 32.0f, 112.0f);
    }
};

Layout make_layout(const Ui& ui) {
    Layout l;
    const float width = ui.width();
    const float height = ui.height();
    l.sidebar = Rect(0, 0, kSidebar, height);
    l.content = Rect(kSidebar, 0, width - kSidebar, height);
    const float left = kSidebar + kPagePad;
    const float right = width - kPagePad;
    l.title = Rect(left, 20, 300, 34);
    l.subtitle = Rect(left, 54, right - left - 230, 20);
    l.fit_button = Rect(right - 204, 28, 96, 30);
    l.new_button = Rect(right - 100, 28, 100, 30);
    l.status_row = Rect(left, 92, right - left, 42);
    l.mine_chip = Rect(left, 92, 132, 42);
    l.bbbv_chip = Rect(left + 140, 92, 92, 42);
    l.time_chip = Rect(right - 132, 92, 132, 42);
    l.face = Rect::centered(l.status_row.cx(), l.status_row.cy(), 44, 44);
    l.viewport = Rect(left, 148, right - left, height - 148 - 46);
    l.footer = Rect(left, height - 36, right - left, 24);
    return l;
}

// ---------------------------------------------------------------------------
// 画笔小工具
// ---------------------------------------------------------------------------

void draw_flag(Ui& ui, float cx, float cy, float cell, const Color& color, const Color& dark) {
    const float pole_x = cx - cell * 0.10f;
    const float top = cy - cell * 0.27f;
    const float bottom = cy + cell * 0.23f;
    const float w = cell * 0.32f;
    const float lw = std::max(1.2f, cell * 0.045f);
    ui.draw_line(pole_x, top, pole_x, bottom, dark, lw);
    ui.draw_line(pole_x - cell * 0.16f, bottom, pole_x + cell * 0.16f, bottom, dark,
                 std::max(1.2f, cell * 0.05f));
    const int slices = 9;
    const float height = cell * 0.30f;
    for (int i = 0; i < slices; ++i) {
        const float t = (float(i) + 0.5f) / float(slices);
        const float half = 1.0f - std::fabs(2.0f * t - 1.0f);
        const float length = w * (0.28f + 0.72f * half);
        const float y = top + height * t;
        ui.draw_line(pole_x + lw * 0.5f, y, pole_x + lw * 0.5f + length, y, color,
                     std::max(1.2f, height / float(slices) + 0.35f));
    }
}

void draw_mine(Ui& ui, float cx, float cy, float cell, const Color& color, bool hot) {
    const float radius = cell * (hot ? 0.215f : 0.19f);
    const float outer = radius * 1.45f;
    const float lw = std::max(1.0f, cell * 0.035f);
    for (int i = 0; i < 8; ++i) {
        const float a = float(i) * 3.14159265f / 4.0f;
        ui.draw_line(cx + std::cos(a) * radius * 0.70f, cy + std::sin(a) * radius * 0.70f,
                     cx + std::cos(a) * outer, cy + std::sin(a) * outer, color, lw);
    }
    ui.fill_circle(cx, cy, radius, color);
    ui.fill_circle(cx - radius * 0.28f, cy - radius * 0.30f, std::max(0.8f, radius * 0.22f),
                   hot ? Color::rgba(255, 255, 255, 220) : Color::rgba(255, 255, 255, 160));
}

void draw_face(Ui& ui, const Rect& box, minesweeper::Status status, const Color& shadow) {
    const float r = box.w * 0.5f;
    const float cx = box.cx(), cy = box.cy();
    ui.fill_circle(cx, cy + 1.5f, r, shadow);
    ui.fill_circle(cx, cy, r, Color::hex(0xFFCE3A));
    ui.fill_circle(cx, cy - r * 0.40f, r * 0.78f, Color::hex(0xFFE37A).with_alpha(90));
    const Color ink = Color::hex(0x5B4400);
    const float eye = std::max(1.3f, r * 0.10f);
    if (status == minesweeper::Status::Lost) {
        const float d = r * 0.18f;
        const float ex = r * 0.32f;
        ui.draw_line(cx - ex - d, cy - r * 0.24f - d, cx - ex + d, cy - r * 0.24f + d, ink, 1.8f);
        ui.draw_line(cx - ex - d, cy - r * 0.24f + d, cx - ex + d, cy - r * 0.24f - d, ink, 1.8f);
        ui.draw_line(cx + ex - d, cy - r * 0.24f - d, cx + ex + d, cy - r * 0.24f + d, ink, 1.8f);
        ui.draw_line(cx + ex - d, cy - r * 0.24f + d, cx + ex + d, cy - r * 0.24f - d, ink, 1.8f);
        ui.draw_line(cx - r * 0.30f, cy + r * 0.36f, cx - r * 0.12f, cy + r * 0.28f, ink, 1.8f);
        ui.draw_line(cx - r * 0.12f, cy + r * 0.28f, cx + r * 0.12f, cy + r * 0.28f, ink, 1.8f);
        ui.draw_line(cx + r * 0.12f, cy + r * 0.28f, cx + r * 0.30f, cy + r * 0.36f, ink, 1.8f);
    } else if (status == minesweeper::Status::Won) {
        const Rect left_eye(cx - r * 0.54f, cy - r * 0.30f, r * 0.42f, r * 0.22f);
        const Rect right_eye(cx + r * 0.12f, cy - r * 0.30f, r * 0.42f, r * 0.22f);
        ui.fill_rect(left_eye, ink, r * 0.08f);
        ui.fill_rect(right_eye, ink, r * 0.08f);
        ui.draw_line(left_eye.right(), cy - r * 0.19f, right_eye.x, cy - r * 0.19f, ink, 1.7f);
        ui.draw_line(cx - r * 0.28f, cy + r * 0.34f, cx, cy + r * 0.43f, ink, 1.8f);
        ui.draw_line(cx, cy + r * 0.43f, cx + r * 0.28f, cy + r * 0.34f, ink, 1.8f);
    } else {
        ui.fill_circle(cx - r * 0.32f, cy - r * 0.22f, eye, ink);
        ui.fill_circle(cx + r * 0.32f, cy - r * 0.22f, eye, ink);
        const float yy = cy + r * 0.18f;
        ui.draw_line(cx - r * 0.38f, yy, cx - r * 0.20f, yy + r * 0.16f, ink, 1.8f);
        ui.draw_line(cx - r * 0.20f, yy + r * 0.16f, cx, yy + r * 0.20f, ink, 1.8f);
        ui.draw_line(cx, yy + r * 0.20f, cx + r * 0.20f, yy + r * 0.16f, ink, 1.8f);
        ui.draw_line(cx + r * 0.20f, yy + r * 0.16f, cx + r * 0.38f, yy, ink, 1.8f);
    }
}

#ifdef _WIN32
void apply_caption_theme(HWND hwnd, bool dark) {
    if (!hwnd)
        return;
    const BOOL enabled = dark ? TRUE : FALSE;
    // 20 是 Windows 10 2004+ 的属性号；19 覆盖更早的 1809+。
    if (FAILED(DwmSetWindowAttribute(hwnd, 20, &enabled, sizeof(enabled))))
        DwmSetWindowAttribute(hwnd, 19, &enabled, sizeof(enabled));
}

HWND find_app_window() {
    struct State {
        HWND hwnd = nullptr;
    } state;
    EnumThreadWindows(
        GetCurrentThreadId(),
        [](HWND window, LPARAM data) -> BOOL {
            char name[64]{};
            GetClassNameA(window, name, sizeof(name));
            if (std::strcmp(name, "AinoWindowClass") == 0) {
                reinterpret_cast<State*>(data)->hwnd = window;
                return FALSE;
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&state));
    return state.hwnd;
}
#endif

void draw_keycap(Ui& ui, const Rect& box, const std::string& text, const aino::Theme& theme) {
    ui.fill_rect(box, theme.fill3, 5.0f);
    ui.stroke_rect(box, theme.separator, 5.0f, 1.0f);
    ui.draw_text(text, box, theme.label2, Style().font(10.0f).semi_bold().center().middle());
}

void draw_stat_row(Ui& ui, const Rect& row, const std::string& label, const std::string& value,
                   const aino::Theme& theme, const Color& value_color) {
    ui.draw_text(label, Rect(row.x + 12, row.y, row.w * 0.55f, row.h), theme.label2,
                 Style().font(11.5f).left().middle());
    ui.draw_text(value, Rect(row.x + row.w * 0.45f - 12, row.y, row.w * 0.55f, row.h), value_color,
                 Style().font(12.0f).semi_bold().right().middle());
}

// ---------------------------------------------------------------------------
// 应用
// ---------------------------------------------------------------------------

class App {
public:
    App() : game_(minesweeper::beginner_difficulty()) {
        difficulties_ = {minesweeper::beginner_difficulty(), minesweeper::intermediate_difficulty(),
                         minesweeper::expert_difficulty()};
        seed_ = std::uint32_t(std::chrono::steady_clock::now().time_since_epoch().count());
        game_.set_seed(seed_);
        game_.reset(difficulties_[difficulty_]);
    }

    void set_dark(bool value) {
        dark_ = value;
        applied_dark_ = value;
    }
    bool dark() const { return dark_; }

    void frame(Ui& ui, Window& win) {
        game_.sync();
        Layout layout = make_layout(ui);
        if (fit_mode_)
            apply_fit(layout);

        handle_keyboard(ui);
        handle_sidebar(ui, layout);
        handle_board(ui, layout);

        draw(ui, layout);

        if (applied_dark_ != dark_) {
            win.set_theme(dark_ ? aino::Theme::dark() : aino::Theme::light());
            applied_dark_ = dark_;
        }

        if (game_.status() == minesweeper::Status::Playing)
            ui.request_frame_in(0.20f);
    }

private:
    struct Stroke {
        bool active = false;
        int last = -1;
        std::vector<uint8_t> seen;
    };

    // ---- 布局与坐标 ----
    float cell_size() const { return kBaseCell * zoom_; }

    Rect centered_board(const Layout& layout) const {
        const float size_x = float(game_.cols()) * cell_size();
        const float size_y = float(game_.rows()) * cell_size();
        return Rect(layout.viewport.cx() - size_x * 0.5f, layout.viewport.cy() - size_y * 0.5f,
                    size_x, size_y)
            .offset(pan_.x, pan_.y);
    }

    void apply_fit(const Layout& layout) {
        const float fit_x = (layout.viewport.w - 56.0f) / (float(game_.cols()) * kBaseCell);
        const float fit_y = (layout.viewport.h - 56.0f) / (float(game_.rows()) * kBaseCell);
        zoom_ = std::clamp(std::min(fit_x, fit_y), kMinZoom, 1.55f);
        pan_ = Vec2(0, 0);
    }

    void clamp_pan(const Layout& layout) {
        const float size_x = float(game_.cols()) * cell_size();
        const float size_y = float(game_.rows()) * cell_size();
        const float base_x = layout.viewport.cx() - size_x * 0.5f;
        const float base_y = layout.viewport.cy() - size_y * 0.5f;
        const float keep_x = std::min(120.0f, size_x * 0.72f);
        const float keep_y = std::min(120.0f, size_y * 0.72f);
        const float min_x = layout.viewport.x + keep_x - base_x - size_x;
        const float max_x = layout.viewport.right() - keep_x - base_x;
        const float min_y = layout.viewport.y + keep_y - base_y - size_y;
        const float max_y = layout.viewport.bottom() - keep_y - base_y;
        pan_.x = std::clamp(pan_.x, min_x, max_x);
        pan_.y = std::clamp(pan_.y, min_y, max_y);
    }

    bool cell_at(const Layout& layout, Vec2 point, int* row, int* col) const {
        if (!layout.viewport.contains(point))
            return false;
        const Rect board = centered_board(layout);
        if (!board.contains(point))
            return false;
        const float size = cell_size();
        const int c = int((point.x - board.x) / size);
        const int r = int((point.y - board.y) / size);
        if (r < 0 || r >= game_.rows() || c < 0 || c >= game_.cols())
            return false;
        *row = r;
        *col = c;
        return true;
    }

    // ---- 动作 ----
    void new_game() {
        game_.set_seed(++seed_);
        game_.reset(difficulties_[difficulty_]);
        fit_mode_ = true;
        pan_ = Vec2(0, 0);
        panning_ = false;
        left_stroke_ = Stroke{};
        right_stroke_ = Stroke{};
        hover_row_ = hover_col_ = -1;
    }

    void select_difficulty(int index) {
        if (index < 0 || index >= int(difficulties_.size()))
            return;
        difficulty_ = index;
        game_.set_seed(++seed_);
        game_.reset(difficulties_[difficulty_]);
        fit_mode_ = true;
        pan_ = Vec2(0, 0);
        panning_ = false;
        left_stroke_ = Stroke{};
        right_stroke_ = Stroke{};
        hover_row_ = hover_col_ = -1;
    }

    void reset_stroke(Stroke& stroke) {
        stroke.active = false;
        stroke.last = -1;
        std::fill(stroke.seen.begin(), stroke.seen.end(), uint8_t(0));
    }

    void start_stroke(Stroke& stroke, int index) {
        stroke.active = true;
        stroke.last = index;
        stroke.seen.assign(std::size_t(game_.rows() * game_.cols()), uint8_t(0));
        stroke.seen[std::size_t(index)] = 1;
    }

    void apply_cell(int row, int col, bool left) {
        if (left)
            game_.reveal(row, col);
        else
            game_.toggle_flag(row, col);
    }

    // 在两帧鼠标位置之间采样，避免快速拖动跳过格子。
    void walk_stroke(const Layout& layout, Stroke& stroke, Vec2 from, Vec2 to, bool left) {
        if (!stroke.active || layout.viewport.empty())
            return;
        const Vec2 delta = to - from;
        const float distance = std::sqrt(delta.x * delta.x + delta.y * delta.y);
        const float step = std::max(3.0f, cell_size() * 0.32f);
        const int count = std::max(1, int(std::ceil(distance / step)));
        for (int i = 1; i <= count; ++i) {
            const Vec2 point = from + delta * (float(i) / float(count));
            int row = -1, col = -1;
            if (!cell_at(layout, point, &row, &col))
                continue;
            const int index = row * game_.cols() + col;
            if (stroke.seen.empty() || stroke.seen[std::size_t(index)])
                continue;
            stroke.seen[std::size_t(index)] = 1;
            stroke.last = index;
            apply_cell(row, col, left);
        }
    }

    // ---- 输入 ----
    void handle_keyboard(Ui& ui) {
        const auto& in = ui.raw_input();
        if (in.key_pressed[aino::KEY_F2] || in.key_pressed['N'])
            new_game();
    }

    void handle_sidebar(Ui& ui, const Layout& layout) {
        const auto& in = ui.raw_input();
        if (in.pressed[0]) {
            for (int i = 0; i < int(difficulties_.size()); ++i) {
                if (layout.difficulty_row(i).contains(in.mouse)) {
                    select_difficulty(i);
                    break;
                }
            }
        }
        if (in.pressed[0] && layout.face.contains(in.mouse))
            new_game();
    }

    void handle_board(Ui& ui, const Layout& layout) {
        const auto& in = ui.raw_input();
        Vec2 mouse = in.mouse;

        // 悬停格；只在视口内显示。
        int row = -1, col = -1;
        if (cell_at(layout, mouse, &row, &col)) {
            hover_row_ = row;
            hover_col_ = col;
            ui.set_cursor(Cursor::Hand);
        } else {
            hover_row_ = hover_col_ = -1;
        }

        // Ctrl + 滚轮：以指针为锚点缩放。
        if (std::fabs(in.wheel) > 0.001f && in.ctrl()) {
            const float old_cell = cell_size();
            const Rect old_board = centered_board(layout);
            const bool anchor_inside = layout.viewport.contains(mouse);
            const Vec2 anchor = anchor_inside ? mouse : Vec2(layout.viewport.cx(), layout.viewport.cy());
            const float u = (anchor.x - old_board.x) / old_cell;
            const float v = (anchor.y - old_board.y) / old_cell;
            zoom_ = std::clamp(zoom_ * std::pow(1.13f, in.wheel), kMinZoom, kMaxZoom);
            fit_mode_ = false;
            const float new_cell = cell_size();
            const float base_x = layout.viewport.cx() - float(game_.cols()) * new_cell * 0.5f;
            const float base_y = layout.viewport.cy() - float(game_.rows()) * new_cell * 0.5f;
            pan_.x = anchor.x - u * new_cell - base_x;
            pan_.y = anchor.y - v * new_cell - base_y;
            clamp_pan(layout);
        }

        const bool over_board = layout.viewport.contains(mouse);
        bool started_stroke = false;

        // Ctrl + 左键：拖动地图。按下即进入平移，不触发格子操作。
        if (in.pressed[0] && in.ctrl() && over_board) {
            panning_ = true;
            pan_last_ = mouse;
            fit_mode_ = false;
            reset_stroke(left_stroke_);
        }
        if (panning_) {
            if (in.down[0]) {
                pan_.x += mouse.x - pan_last_.x;
                pan_.y += mouse.y - pan_last_.y;
                pan_last_ = mouse;
                clamp_pan(layout);
                ui.set_cursor(Cursor::Hand);
            } else {
                panning_ = false;
            }
            // 平移期间不处理格子拖动。
            return;
        }

        // Ctrl 中途按下：截断当前左键拖动，与 EGE 版行为一致。
        if (left_stroke_.active && in.ctrl())
            reset_stroke(left_stroke_);

        // 左键按下：当帧立即操作。
        if (in.pressed[0] && over_board && !in.ctrl()) {
            int r = -1, c = -1;
            if (cell_at(layout, mouse, &r, &c)) {
                const int index = r * game_.cols() + c;
                start_stroke(left_stroke_, index);
                apply_cell(r, c, true);
                started_stroke = true;
            }
        }
        // 右键按下：当帧立即标记/取消。
        if (in.pressed[1] && over_board) {
            int r = -1, c = -1;
            if (cell_at(layout, mouse, &r, &c)) {
                const int index = r * game_.cols() + c;
                start_stroke(right_stroke_, index);
                apply_cell(r, c, false);
                started_stroke = true;
            }
        }

        // 按住拖动：沿移动轨迹补齐经过的格子。按下这一帧的格子已经处理过，不重复采样。
        if (left_stroke_.active && !started_stroke) {
            if (in.down[0] && !in.ctrl()) {
                if (!left_stroke_.seen.empty()) {
                    walk_stroke(layout, left_stroke_, last_mouse_, mouse, true);
                    ui.set_cursor(Cursor::Hand);
                }
            } else {
                reset_stroke(left_stroke_);
            }
        }
        if (right_stroke_.active && !started_stroke) {
            if (in.down[1]) {
                if (!right_stroke_.seen.empty()) {
                    walk_stroke(layout, right_stroke_, last_mouse_, mouse, false);
                    ui.set_cursor(Cursor::Hand);
                }
            } else {
                reset_stroke(right_stroke_);
            }
        }

        last_mouse_ = mouse;
    }

    // ---- 绘制 ----
    void draw(Ui& ui, const Layout& layout) {
        const auto& theme = ui.theme();
        const bool dark = theme.is_dark();
        const Palette p = make_palette(theme, dark);

        ui.clear(p.page);
        ui.fill_rect(layout.sidebar, p.sidebar);
        ui.fill_rect(Rect(layout.sidebar.right() - 1, 0, 1, layout.sidebar.h), p.border);

        draw_sidebar(ui, layout, p);

        // 标题区
        ui.draw_text("扫雷", layout.title, theme.label, Style().font(26.0f).semi_bold().left().bottom());
        std::string subtitle;
        switch (game_.status()) {
            case minesweeper::Status::Ready:
                subtitle = game_.difficulty().short_name + " · " + std::to_string(game_.mines()) +
                           " 颗雷 · 第一下保证是空格";
                break;
            case minesweeper::Status::Playing:
                subtitle = game_.difficulty().short_name + " · 已翻开 " +
                           std::to_string(game_.opened()) + " / " +
                           std::to_string(game_.safe_total()) + " · " +
                           status_text(game_.status());
                break;
            case minesweeper::Status::Won:
                subtitle = game_.difficulty().short_name + " · 完成 · 用时 " +
                           format_clock(game_.elapsed());
                break;
            case minesweeper::Status::Lost:
                subtitle = game_.difficulty().short_name + " · 踩到雷了 · 按 N 再来一局";
                break;
        }
        ui.draw_text(subtitle, layout.subtitle, theme.label2, Style().font(12.0f).left().middle());

        if (ui.button("适应窗口", layout.fit_button, Style().font(12.0f).secondary())) {
            fit_mode_ = true;
            pan_ = Vec2(0, 0);
        }
        if (ui.button("新游戏", layout.new_button, Style().font(12.0f)))
            new_game();

        // 状态条
        draw_counter_chip(ui, layout.mine_chip, theme, p, "剩余雷",
                          format_counter(game_.remaining_mines()), false);
        draw_counter_chip(ui, layout.bbbv_chip, theme, p, "3BV",
                          game_.generated() ? std::to_string(game_.bbbv()) : "—", true);
        draw_counter_chip(ui, layout.time_chip, theme, p, "用时", format_clock(game_.elapsed()),
                          false);

        // 笑脸新游戏按钮
        const bool face_hover = ui.hovered(layout.face);
        if (face_hover)
            ui.set_cursor(Cursor::Hand);
        draw_face(ui, layout.face, game_.status(), p.shadow);
        if (face_hover)
            ui.stroke_rect(layout.face.outset(2.5f), theme.tint.with_alpha(120), layout.face.w * 0.5f,
                           1.5f);
        ui.tooltip(layout.face, "新游戏（N）");

        // 棋盘舞台
        ui.fill_rect(layout.viewport, p.stage, 16.0f);
        ui.stroke_rect(layout.viewport, p.border, 16.0f, 1.0f);
        draw_board(ui, layout, p);

        draw_footer(ui, layout, p);
        draw_result(ui, layout, p);
    }

    void draw_sidebar(Ui& ui, const Layout& layout, const Palette& p) {
        const auto& theme = ui.theme();

        // 品牌
        const Rect logo(24, 22, 38, 38);
        ui.fill_rect_grad(logo, Color::hex(0x4C9BFF), Color::hex(0x1E63D8), 10.0f);
        ui.stroke_rect(logo.inset(0.5f), Color::rgba(255, 255, 255, 50), 10.0f, 1.0f);
        draw_mine(ui, logo.cx(), logo.cy(), 30.0f, Color::rgba(255, 255, 255, 235), false);
        ui.draw_text("aino 扫雷", Rect(72, 20, 140, 24), theme.label,
                     Style().font(17.0f).semi_bold().left().middle());
        ui.draw_text("MINESWEEPER", Rect(72, 43, 140, 15), theme.label2,
                     Style().font(9.0f).semi_bold().left().middle());

        ui.draw_text("难度", Rect(24, 88, 100, 20), theme.label2,
                     Style().font(11.0f).semi_bold().left().middle());
        for (int i = 0; i < 3; ++i) {
            const Rect row = layout.difficulty_row(i);
            const bool selected = (i == difficulty_);
            const bool hover = ui.hovered(row);
            if (selected)
                ui.fill_rect(row, theme.tint.scaled_alpha(0.12f), 8.0f);
            else if (hover)
                ui.fill_rect(row, theme.fill3, 8.0f);
            if (selected)
                ui.fill_rect(Rect(row.x + 4, row.y + 12, 3, 20), theme.tint, 1.5f);
            const Color name_color = selected ? theme.tint : theme.label;
            ui.draw_text(difficulties_[i].name, Rect(row.x + 16, row.y + 5, 100, 18), name_color,
                         Style().font(13.0f).semi_bold().left().middle());
            ui.draw_text(std::to_string(difficulties_[i].mines) + " 雷",
                         Rect(row.x + 16, row.y + 23, 100, 14), theme.label2,
                         Style().font(10.0f).left().middle());
            ui.draw_text(difficulties_[i].short_name,
                         Rect(row.right() - 90, row.y, 74, row.h), theme.label2,
                         Style().font(11.0f).right().middle());
            if (hover)
                ui.set_cursor(Cursor::Hand);
        }

        ui.draw_text("操作", Rect(24, 276, 100, 20), theme.label2,
                     Style().font(11.0f).semi_bold().left().middle());
        const Rect ops = layout.operations_card();
        ui.fill_rect(ops, p.card, 12.0f);
        ui.stroke_rect(ops, p.border, 12.0f, 1.0f);
        struct Hint {
            const char* key;
            const char* text;
        };
        const Hint hints[] = {
            {"左键", "翻开 / 快速翻开"}, {"右键", "标记 / 取消标记"}, {"拖动", "连续操作"},
            {"Ctrl+滚轮", "缩放地图"},    {"Ctrl+左键", "拖动地图"},
        };
        for (int i = 0; i < 5; ++i) {
            const float y = ops.y + 9.0f + i * 31.0f;
            if (i > 0)
                ui.fill_rect(Rect(ops.x + 10, y - 1, ops.w - 20, 1), theme.separator.with_alpha(18));
            draw_keycap(ui, Rect(ops.x + 10, y + 3, 66, 20), hints[i].key, theme);
            ui.draw_text(hints[i].text, Rect(ops.x + 86, y, ops.w - 98, 26), theme.label,
                         Style().font(11.0f).left().middle());
        }

        const Rect stats = layout.stats_card(layout.sidebar.h);
        if (stats.y - ops.bottom() >= 80.0f) {
            const Rect tip(16, ops.bottom() + 18.0f, kSidebar - 32.0f, 54.0f);
            ui.fill_rect(tip, p.card, 12.0f);
            ui.stroke_rect(tip, p.border, 12.0f, 1.0f);
            ui.fill_rect(Rect(tip.x + 10, tip.y + 12, 3, 30), theme.green, 1.5f);
            ui.draw_text("第一下必为空", Rect(tip.x + 24, tip.y + 8, tip.w - 34, 18), theme.label,
                         Style().font(11.0f).semi_bold().left().middle());
            ui.draw_text("点击任意方格开始，周围 3×3 无雷", Rect(tip.x + 24, tip.y + 27, tip.w - 34, 18),
                         theme.label2, Style().font(9.5f).left().middle());
        }

        ui.draw_text("本局", Rect(24, stats.y - 24, 100, 20), theme.label2,
                     Style().font(11.0f).semi_bold().left().middle());
        ui.fill_rect(stats, p.card, 12.0f);
        ui.stroke_rect(stats, p.border, 12.0f, 1.0f);
        const std::string opened = std::to_string(game_.opened()) + " / " +
                                   std::to_string(game_.safe_total());
        const std::string density = [&] {
            char text[16];
            const double ratio = 100.0 * double(game_.mines()) /
                                 double(std::max(1, game_.rows() * game_.cols()));
            std::snprintf(text, sizeof(text), "%.1f%%", ratio);
            return std::string(text);
        }();
        const float row_h = stats.h / 3.0f;
        draw_stat_row(ui, Rect(stats.x, stats.y + row_h * 0.0f, stats.w, row_h), "已翻开", opened,
                      theme, theme.label);
        ui.fill_rect(Rect(stats.x + 12, stats.y + row_h, stats.w - 24, 1),
                     theme.separator.with_alpha(18));
        draw_stat_row(ui, Rect(stats.x, stats.y + row_h, stats.w, row_h), "雷密度", density, theme,
                      theme.label);
        ui.fill_rect(Rect(stats.x + 12, stats.y + row_h * 2.0f, stats.w - 24, 1),
                     theme.separator.with_alpha(18));
        draw_stat_row(ui, Rect(stats.x, stats.y + row_h * 2.0f, stats.w, row_h), "3BV",
                      game_.generated() ? std::to_string(game_.bbbv()) : "—", theme, theme.label);

        // 外观切换
        const Rect toggle(kSidebar - 58, layout.sidebar.h - 42, 38, 20);
        (void)ui.toggle(&dark_, toggle);
        if (ui.hovered(toggle))
            ui.set_cursor(Cursor::Hand);
        ui.draw_text("深色外观", Rect(24, layout.sidebar.h - 46, 140, 28), theme.label2,
                     Style().font(11.0f).left().middle());
    }

    void draw_counter_chip(Ui& ui, const Rect& box, const aino::Theme& theme, const Palette& p,
                           const std::string& label, const std::string& value, bool compact) {
        ui.fill_rect(box, p.card, 11.0f);
        ui.stroke_rect(box, p.border, 11.0f, 1.0f);
        const float label_x = box.x + 12.0f;
        const float value_x = box.right() - 12.0f;
        ui.draw_text(label, Rect(label_x, box.y + 6, 44, 12), theme.label2,
                     Style().font(9.5f).semi_bold().left().middle());
        const float size = compact ? 16.0f : 18.0f;
        const float width = ui.mono_width(value, size, 600);
        ui.draw_mono_text(value, value_x - width, box.y + 14, theme.label, size, 600);
    }

    void draw_board(Ui& ui, const Layout& layout, const Palette& p) {
        const auto& theme = ui.theme();
        const Rect board = centered_board(layout);
        const float cell = cell_size();
        const float gap = std::clamp(cell * 0.06f, 1.0f, 2.2f);
        const float radius = std::max(2.0f, cell * 0.16f);

        ui.push_clip(layout.viewport.inset(1.0f));
        ui.drop_shadow(board, 13.0f, 24.0f, p.shadow, 5.0f);
        ui.fill_rect(board, p.board_base, 13.0f);
        ui.stroke_rect(board, Color::rgba(0, 0, 0, 26), 13.0f, 1.0f);

        const int col0 = std::max(0, int(std::floor((layout.viewport.x - board.x) / cell)) - 1);
        const int col1 = std::min(game_.cols() - 1,
                                  int(std::ceil((layout.viewport.right() - board.x) / cell)) + 1);
        const int row0 = std::max(0, int(std::floor((layout.viewport.y - board.y) / cell)) - 1);
        const int row1 = std::min(game_.rows() - 1,
                                  int(std::ceil((layout.viewport.bottom() - board.y) / cell)) + 1);

        for (int row = row0; row <= row1; ++row) {
            for (int col = col0; col <= col1; ++col) {
                draw_cell(ui, p, board, row, col, cell, gap, radius,
                          hover_row_ == row && hover_col_ == col);
            }
        }
        ui.pop_clip();

        // win/loss 的柔和边框提示
        if (game_.status() == minesweeper::Status::Won)
            ui.stroke_rect(board.outset(1.5f), theme.green.with_alpha(130), 14.0f, 2.0f);
        else if (game_.status() == minesweeper::Status::Lost)
            ui.stroke_rect(board.outset(1.5f), theme.red.with_alpha(95), 14.0f, 2.0f);
    }

    void draw_cell(Ui& ui, const Palette& p, const Rect& board, int row, int col, float cell, float gap,
                   float radius, bool hover) {
        const auto& theme = ui.theme();
        const auto& model = game_.cell(row, col);
        const Rect box(board.x + col * cell + gap * 0.5f, board.y + row * cell + gap * 0.5f,
                       cell - gap, cell - gap);
        const bool lost = game_.status() == minesweeper::Status::Lost;
        const bool won = game_.status() == minesweeper::Status::Won;

        if (model.revealed && !model.mine) {
            ui.fill_rect(box, p.open_bg, radius * 0.8f);
            ui.stroke_rect(box, p.open_border, radius * 0.8f, 1.0f);
            ui.stroke_rect_top(box.inset(0.5f), p.open_highlight, radius * 0.8f, 1.0f, 1.0f);
            if (model.adjacent > 0) {
                const Color number = p.number[std::clamp(model.adjacent, 0, 8)];
                const float font = std::clamp(cell * 0.52f, 10.0f, 22.0f);
                ui.draw_text(std::to_string(model.adjacent), box, number,
                             Style().font(font).semi_bold().center().middle());
            }
        } else if (model.revealed && model.mine) {
            const Color red = theme.red;
            ui.fill_rect(box, red.with_alpha(220), radius);
            ui.stroke_rect(box, red.darken(0.2f), radius, 1.0f);
            draw_mine(ui, box.cx(), box.cy(), cell, Color::white(), true);
        } else {
            // 未翻开：柔和凸起。
            Color top = p.hidden_top;
            Color bottom = p.hidden_bottom;
            if (hover) {
                top = top.lighten(0.15f);
                bottom = bottom.lighten(0.10f);
            }
            ui.fill_rect_grad(box, top, bottom, radius);
            ui.stroke_rect(box, p.hidden_border, radius, 1.0f);
            ui.stroke_rect_top(box.inset(0.5f), p.hidden_highlight, radius, 1.0f, 1.0f);

            if (model.flagged) {
                draw_flag(ui, box.cx(), box.cy(), cell, p.flag, p.flag_dark);
                if (lost && !model.mine) {
                    const float d = cell * 0.22f;
                    ui.draw_line(box.cx() - d, box.cy() - d, box.cx() + d, box.cy() + d,
                                 theme.red, std::max(1.6f, cell * 0.055f));
                    ui.draw_line(box.cx() - d, box.cy() + d, box.cx() + d, box.cy() - d,
                                 theme.red, std::max(1.6f, cell * 0.055f));
                }
            } else if (lost && model.mine) {
                ui.fill_rect(box, theme.red.with_alpha(24), radius);
                draw_mine(ui, box.cx(), box.cy(), cell, p.mine.with_alpha(190), false);
            } else if (won && model.mine) {
                draw_flag(ui, box.cx(), box.cy(), cell, p.flag, p.flag_dark);
            }

            if (hover && game_.status() != minesweeper::Status::Lost &&
                game_.status() != minesweeper::Status::Won) {
                ui.stroke_rect(box.inset(0.75f), theme.tint.with_alpha(135), radius, 1.4f);
            }
        }

        // 已翻开数字：旗数匹配时提示可以快速翻开。
        if (model.revealed && model.adjacent > 0 && !lost && !won) {
            int flags = 0;
            int hidden = 0;
            for (int dr = -1; dr <= 1; ++dr) {
                for (int dc = -1; dc <= 1; ++dc) {
                    if (!dr && !dc)
                        continue;
                    const auto* neighbor = game_.cell_at(row + dr, col + dc);
                    if (!neighbor)
                        continue;
                    if (neighbor->flagged)
                        ++flags;
                    if (!neighbor->revealed && !neighbor->flagged)
                        ++hidden;
                }
            }
            if (flags == model.adjacent && hidden > 0)
                ui.stroke_rect(box.inset(1.0f), theme.green.with_alpha(110), radius, 1.3f);
        }
    }

    void draw_footer(Ui& ui, const Layout& layout, const Palette& p) {
        const auto& theme = ui.theme();
        (void)p;
        ui.draw_text("左键 翻开 / 快速翻开    右键 标记 / 取消标记    按住拖动连续操作", layout.footer,
                     theme.label2, Style().font(10.5f).left().middle());
        ui.draw_text("Ctrl + 滚轮 缩放    Ctrl + 左键 拖动地图", layout.footer, theme.label3,
                     Style().font(10.5f).right().middle());
    }

    void draw_result(Ui& ui, const Layout& layout, const Palette& p) {
        if (!game_.finished())
            return;
        const auto& theme = ui.theme();
        const bool won = game_.status() == minesweeper::Status::Won;
        const Rect card = Rect::centered(layout.viewport.cx(), layout.viewport.cy() + 8.0f, 326.0f,
                                         126.0f);
        ui.drop_shadow(card, 16.0f, 30.0f, p.shadow, 8.0f);
        ui.fill_rect(card, p.card, 16.0f);
        ui.stroke_rect(card, p.border, 16.0f, 1.0f);

        const Rect icon(card.x + 20, card.y + 22, 34, 34);
        ui.fill_circle(icon.cx(), icon.cy(), 17.0f, (won ? theme.green : theme.red).scaled_alpha(0.14f));
        ui.system_icon(won ? aino::SystemIcon::Check : aino::SystemIcon::Warning,
                       icon.inset(8.0f), won ? theme.green : theme.red);

        ui.draw_text(won ? "扫雷成功" : "踩到雷了", Rect(card.x + 66, card.y + 18, 190, 26),
                     theme.label, Style().font(19.0f).semi_bold().left().middle());
        std::string detail = won ? "用时 " + format_clock(game_.elapsed()) + " · 3BV " +
                                      std::to_string(game_.bbbv())
                                : "按 N 或点击按钮再来一局";
        ui.draw_text(detail, Rect(card.x + 66, card.y + 45, 230, 20), theme.label2,
                     Style().font(11.0f).left().middle());
        if (ui.button("再来一局", Rect(card.right() - 112, card.bottom() - 38, 92, 27),
                      Style().font(12.0f)))
            new_game();
    }

    std::array<minesweeper::Difficulty, 3> difficulties_{};
    int difficulty_ = 0;
    minesweeper::Game game_;
    std::uint32_t seed_ = 1;

    float zoom_ = 1.0f;
    Vec2 pan_{0, 0};
    bool fit_mode_ = true;
    bool panning_ = false;
    Vec2 pan_last_{0, 0};
    Vec2 last_mouse_{0, 0};
    Stroke left_stroke_;
    Stroke right_stroke_;
    int hover_row_ = -1;
    int hover_col_ = -1;

    bool dark_ = false;
    bool applied_dark_ = false;
};

} // namespace

int main() {
    WindowConfig cfg;
    cfg.width = 1180;
    cfg.height = 780;
    cfg.min_width = 1000;
    cfg.min_height = 720;
    cfg.title = "aino 扫雷";
    cfg.app_id = "aino-minesweeper";
    cfg.icon_path = aino::executable_directory() + "aino_minesweeper.ico";
    Window window(cfg);
    if (!window.ok())
        return 1;
    // 棋盘悬停与拖动是自绘的，指针在同一视口内移动也必须重绘。
    window.set_hover_skip(false);

    const char* dark_env = std::getenv("AINO_DARK");
    App app;
    if (dark_env && std::strcmp(dark_env, "1") == 0)
        app.set_dark(true);
    window.set_theme(app.dark() ? aino::Theme::dark() : aino::Theme::light());

    bool caption_dark = app.dark();
#ifdef _WIN32
    HWND native_window = find_app_window();
    if (!native_window)
        native_window = FindWindowA("AinoWindowClass", nullptr);
    apply_caption_theme(native_window, caption_dark);
#endif

    window.run([&](Ui& ui) {
        app.frame(ui, window);
#ifdef _WIN32
        if (app.dark() != caption_dark) {
            caption_dark = app.dark();
            apply_caption_theme(native_window, caption_dark);
        }
#endif
    });
    return 0;
}

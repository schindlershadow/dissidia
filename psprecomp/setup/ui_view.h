// The installer's pages: what a page holds (Page, Card), and the View that lays it out, animates it, and answers "what is under the pointer"
// and "where does the focus go". The wizard's flow (setup_main.cpp) only fills in Pages; how to add one: docs/installer.md "The wizard's look".
#pragma once
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "ui_gfx.h"

namespace ui {

enum class Style { Normal, Primary, Danger, Quiet, Info };   // Info: text to read, never focused
enum class Kind { Action, Toggle, Choice, Button };         // Button: an action without the chevron

struct Card {
    std::string title, summary, value;
    Icon icon = Icon::None;
    Style style = Style::Normal;
    Kind kind = Kind::Action;
    bool on = false;          // Toggle
    bool enabled = true;
    bool pulse = false;       // a breathing frame: the suggested next step
    bool pinned = false;      // stays under the list while it scrolls (the last cards of a page)
    float indent = 0;         // a sub-choice
    int cols = 1;             // this many neighbouring cards share a row
    std::string section;      // a small heading above the card
    std::string detail;       // the full text, shown on the left while the card is focused (Page::details)
    std::string note;         // a highlighted line under it
    std::function<void()> act;         // Enter / A / click
    std::function<void(int)> adjust;   // left / right (-1 / +1); without one a Toggle or Choice uses act
};

struct Hint {   // the key hints at the bottom; clicking one does the same
    std::string key;      // on the keyboard: "Enter"; "ud" / "lr" = arrows
    char pad = 0;         // on a controller: A B X Y, L R (shoulders), S (menu), V (view), d (d-pad); 0 = not shown
    std::string what;
    std::function<void()> act;
    int sym = 0;          // the SDL_Keycode that does it (0: handled elsewhere)
};

struct LogBuf {   // the build's output, the newest lines
    std::vector<std::string> lines;
    int gen = 0;   // changes when old lines were dropped
    void push(const std::string& l) {
        lines.push_back(l);
        if (lines.size() > 5000) { lines.erase(lines.begin(), lines.begin() + 1000); gen++; }
    }
    void clear() { lines.clear(); gen++; }
};

struct TextField {
    std::string text, label, placeholder;
    size_t caret = 0;         // byte position, always at the start of a character
    size_t max = 300;         // characters
    bool shift = false, symbols = false;
    int key = 14;             // the focused on-screen key
    void insert(const std::string& utf8);   // control characters are left out
    void backspace();
    void del();
    void left();
    void right();
};
enum { KEY_SHIFT = 40, KEY_SYMBOLS, KEY_SPACE, KEY_BACK, KEY_DONE, KEY_COUNT };   // 0-39: the character keys, 10 per row
std::string key_text(const TextField& f, int key);

enum class Mood { Crystal, Gold, Danger };
enum class Hero { None, Fill, Spin, Done, Failed };      // the crystal of the page
enum class Layout { Header, Side, Panel, Center, Text }; // cards right | cards bottom left, log or notes right | log over the page | all centred | text field

struct StepRow { std::string name, note; int state = 0; };   // 0 waiting, 1 running, 2 done, 3 failed

struct Page {
    std::string key;                       // which page this is: a new key gives the page change, animations are kept per key
    std::string eyebrow, title, body, footer;
    Layout layout = Layout::Header;
    Mood mood = Mood::Crystal;
    Hero hero = Hero::None;
    float level = 0;                       // Hero::Fill / Failed: how full (0..1)
    bool big_crystal = false;              // the wireframe crystal behind the text
    bool back = false;                     // the arrow at the top left
    bool compact = false;                  // one-line cards (long lists)
    bool details = false;                  // the focused card's detail panel on the left
    std::vector<Card> cards;
    std::vector<Hint> hints;
    std::string version;
    // build
    bool progress = false;
    std::vector<float> weights;
    int step = 0;
    float step_part = 0;
    std::string percent, step_text, eta, elapsed;
    std::vector<StepRow> steps;
    // panels
    const LogBuf* log = nullptr;
    std::string log_title;
    bool live = false;
    std::vector<std::string> tail;         // the last lines of a failed run (a small red box)
    std::string notes;                     // release notes: "# heading" and "• item" lines
    TextField* field = nullptr;
    // a dialog over another page
    std::shared_ptr<Page> under;
    Icon dialog_icon = Icon::None;
};

struct Hit {
    enum What { None, CardAt, Less, More, Back, HintAt, Live, KeyAt, Field, Scroll } what = None;
    int index = 0;
};

class View {
public:
    Gfx g;
    float dpi = 1;            // the display scaling (1 = 100 %)
    bool still = false;       // reduced motion, or no GPU: nothing moves by itself, changes are immediate
    bool animating = false;   // the last frame has something in motion (page change, focus, scrolling)
    bool pad = false;         // the last input came from a controller: its hints and the on-screen keyboard
    bool ps_pad = false;
    int pressed = -1;         // the card held down
    float mx = -1, my = -1;   // the pointer (pixels), for hover states; -1 = not in the window

    void render(const Page& p, int sel, double now_ms);
    void lost_textures() { still_key.clear(); }   // the renderer reset
    void renderer_gone();     // before the renderer is destroyed; g.init() starts again with another one
    bool mini = false;        // --screenshots: draw the first-start window instead of the page
    void settle();            // the next frame shows everything at rest
    Hit hit(float x, float y) const;   // pixels of the last frame
    // The card the focus goes to from `sel` (dx, dy: one of -1 / 0 / +1); `sel` when there is none in that direction.
    int move(const Page& p, int sel, int dx, int dy) const;
    static int first_focus(const Page& p);
    static bool can_focus(const Page& p, int i) { return i >= 0 && i < (int)p.cards.size() && p.cards[(size_t)i].style != Style::Info && p.cards[(size_t)i].enabled; }
    void reveal() { follow_focus = true; }   // the next frame scrolls to the focused card
    bool scroll(const Page& p, float units, bool panel = false);     // false: nothing to scroll
    void scroll_to(const Page& p, bool end);            // the log / notes panel: its start or end
    void drag_scroll(const Page& p, float y);           // the scroll bar was grabbed at pixel y
    bool has_panel(const Page& p) const { return p.log || !p.notes.empty(); }
    Rect card_rect(int i) const { return i >= 0 && i < (int)card_at.size() ? card_at[(size_t)i] : Rect{}; }
    Rect list_rect() const { return list_at; }
    bool pointer_over_panel(float x, float y) const { return panel_at.has(x, y); }
    void small_window(const std::string& title, const std::string& body, float part, double now_ms);   // the first-start unpacking window

private:
    struct Anim { float focus = 0, on = 0, press = 0, shine = 2; bool seen = false; };
    struct Box { Rect r; float label = 0; };   // units, from the top of the list; label: height of the section heading above
    struct Row { std::string text; Col color; int font; float indent; };
    std::map<std::string, Anim> anims;
    double last = 0;
    float t = 0, dt = 0;                       // seconds
    float cx = .235f, cy = .42f;               // where the light comes from (part of the window)
    Col mood = CRYSTAL;
    float energy = 0, crystal_a = 0, level = 0, step_part = 0;
    bool fresh = true, snap = false, follow_focus = true;
    std::string page_key;
    Page old_page;
    float change_t = 1, old_t = 1, done_t = 9;  // seconds since the page changed
    bool forward = true;
    std::vector<std::string> trail;             // pages on the way here: going back slides the other way
    float list_y = 0, list_goal = 0, list_max = 0, panel_y = 0, panel_max = 0, panel_goal = 0;
    bool stick = true;                          // the log follows its end
    std::vector<Row> rows;
    std::string rows_key;
    size_t rows_lines = 0;
    // what the last frame showed (pixels)
    std::vector<Rect> card_at, less_at, more_at, hint_at, key_at;
    Rect back_at, live_at, field_at, list_at, panel_at, bar_at;
    SDL_Texture* still_sky = nullptr;
    std::string still_key;

    float side = 64, left_w = 0, right_x = 0, right_w = 0, top = 64, bottom = 0, wu = 0, hu = 0;   // units
    float goal_x = .235f, goal_y = .42f;
    float U(float x) const { return x * g.u; }
    float toward(float& v, float goal, float seconds);
    void grid(const Page& p);
    float card_height(const Page& p, const Card& c, float w);
    std::vector<Box> place(const Page& p, float w, float* total, float* pinned);
    void light_at(float x, float y) { goal_x = x / wu; goal_y = y / hu; }   // units
    float text_width(const Card& c, float w, bool sm, float* value_w);
    void shine(const std::vector<P>& shape, Rect r, float at);
    void build_rows(const Page& p, float w);
    void key_cap(const Hint& h, float& x, float y, bool hover);
    float cap_width(const Hint& h);
    void sky();
    void backdrop(const Page& p);
    void wire_crystal(float x, float y, float size, float a);
    void ring(float x, float y, float rw, float rh, bool front, float speed);
    void emblem(float x, float y, float h, float fill, Hero mode);
    void rule(float x, float y, bool centred = false);
    void frame(Rect r, Col a, Col b, Col accent, float glow, float cut, float line, float base);
    void toggle(float x, float y, float on);
    void draw_card(const Page& p, int i, Rect r, bool focus, bool live_page);
    void draw_page(const Page& p, int sel, bool live_page);
    void draw_header(const Page& p, int sel, float x, float w, float y0, float y1);
    void draw_build(const Page& p);
    void draw_list(const Page& p, int sel, float x, float w, float y0, float y1, bool centred, bool live_page);
    void draw_panel(const Page& p, Rect units, bool live_page);
    void draw_tail(const std::vector<std::string>& l, float x, float y, float w);
    void draw_text_page(const Page& p, int sel, bool live_page);
    void draw_dialog(const Page& p, int sel, bool live_page);
    void draw_bars(const Page& p, bool live_page);
    void bar(Rect track, float part, float at);
    void track(const Page& p, float x, float y, float w);
};

}  // namespace ui

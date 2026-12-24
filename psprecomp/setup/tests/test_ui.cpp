// The installer's drawing layer and views, without a window (SDL's software renderer on a surface): text cutting, lost textures, focus, text entry.
#include <SDL.h>

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "../ui_view.h"

using namespace ui;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static void test_utf8() {
    CHECK(code_points("a\xC3\xA9") == (std::vector<int>{'a', 0xE9}));
    CHECK(code_points("\xE2\x82\xAC") == std::vector<int>{0x20AC});
    for (const char* s : {"\xFF", "\xC3", "\xE2\x82", "a\xC3z", "\xF0\x9F"}) for (int cp : code_points(s)) CHECK(cp == 'a' || cp == 'z' || cp == 0xFFFD);   // broken bytes: no crash, no runaway
    for (int cp : {0x41, 0xE9, 0x20AC, 0x1F600}) CHECK(code_points(utf8(cp)) == std::vector<int>{cp});
}

static void test_text(View& v) {
    Gfx& g = v.g;
    g.begin(1280, 720, 1);
    const std::string word(400, 'W');
    std::string joined;
    for (const std::string& l : g.wrap(BODY, 14, word, 200)) { CHECK(g.width(BODY, 14, l) <= 201); joined += l; }
    CHECK(joined == word);   // a word without spaces is broken, nothing is lost
    for (const std::string& l : g.wrap(BODY, 14, "Some words that need a few lines to fit in here", 120)) CHECK(g.width(BODY, 14, l) <= 121);
    const std::string path = "/home/someone/a/very/long/folder/name/that/does/not/fit/anywhere/Dissidia 012";
    const std::string e = g.elide(BODY, 13, path, 260);
    CHECK(g.width(BODY, 13, e) <= 261 && e.rfind("/home", 0) == 0 && e.size() > 8 && e.substr(e.size() - 4) == " 012");   // the middle goes, both ends stay
    CHECK(g.elide(BODY, 13, "short", 260) == "short");
    CHECK(g.width(BODY, 13, g.elide(BODY, 13, path, 3)) <= 40);   // no room at all: ends, no endless loop
}

static uint32_t sum(SDL_Surface* s) {
    uint32_t h = 2166136261u;
    for (int y = 0; y < s->h; y++) for (int x = 0; x < s->w * 4; x++) h = (h ^ ((uint8_t*)s->pixels)[y * s->pitch + x]) * 16777619u;
    return h;
}

static Page list_page(int n, bool compact) {
    Page p;
    p.key = "list";
    p.eyebrow = "TEST";
    p.title = "A list";
    p.compact = compact;
    for (int i = 0; i < n; i++) { Card c; c.title = "Card " + std::to_string(i); c.summary = "What it does."; if (i % 7 == 3) c.style = Style::Info; if (i % 7 == 5) c.enabled = false; p.cards.push_back(c); }
    Card go;
    go.title = "Go";
    go.pinned = true;
    p.cards.push_back(go);
    return p;
}

static void test_focus(View& v) {
    v.still = true;
    for (int n : {1, 3, 30}) {
        const Page p = list_page(n, true);
        int sel = View::first_focus(p);
        std::vector<bool> seen(p.cards.size());
        for (int k = 0; k <= n + 1; k++) {
            v.reveal();
            v.render(p, sel, 100 + k * 16);
            const Rect r = v.card_rect(sel);
            CHECK(r.w > 0 && r.h > 20 && r.y >= 0 && r.y + r.h <= (float)v.g.H);   // the focused card is on screen
            CHECK(v.hit(r.x + r.w / 2, r.y + r.h / 2).index == sel);
            seen[(size_t)sel] = true;
            const int next = v.move(p, sel, 0, 1);
            CHECK(View::can_focus(p, next));
            sel = next;
        }
        for (size_t i = 0; i < seen.size(); i++) CHECK(seen[i] == View::can_focus(p, (int)i));   // down reaches every card, and only those
    }
    Page q;   // a card, then two rows of two
    q.key = "grid";
    for (int i = 0; i < 5; i++) { Card c; c.title = std::to_string(i); c.cols = i ? 2 : 1; q.cards.push_back(c); }
    v.render(q, 0, 1000);
    CHECK(v.move(q, 0, 0, 1) == 1 && v.move(q, 1, 1, 0) == 2 && v.move(q, 2, 0, 1) == 4 && v.move(q, 4, -1, 0) == 3 && v.move(q, 3, 0, -1) == 1 && v.move(q, 2, 1, 0) == 2 && v.move(q, 0, 0, -1) >= 3);
    Page none;   // nothing to focus
    none.key = "none";
    v.render(none, 0, 1100);
    CHECK(v.move(none, 0, 0, 1) == -1 && v.hit(5, 300).what == Hit::None);
}

static void test_atlas(View& v, SDL_Surface* s) {
    const Page p = list_page(4, false);
    v.still = true;
    for (int i = 0; i < 3; i++) { v.settle(); v.render(p, 0, 2000); }
    const uint32_t before = sum(s);
    v.g.reset_atlas();
    v.settle();
    v.render(p, 0, 2000);
    CHECK(sum(s) == before);   // the same picture after the textures were lost
    v.g.begin(1280, 720, 1);
    for (int i = 0; i < 400; i++) v.g.text(TITLE, 60 + (float)i * .5f, 10, 300, "ABCDEFGHIJKLM", WHITE);   // far more glyphs than the atlas holds
    v.g.flush();
    v.settle();
    v.render(p, 0, 2000);
    CHECK(sum(s) == before);
}

static void test_field() {
    TextField f;
    f.max = 6;
    f.insert("a\xC3\xA9\n\x1B" "b");
    CHECK(f.text == "a\xC3\xA9" "b" && f.caret == 4);
    f.left(); f.left();
    CHECK(f.caret == 1);
    f.del();
    CHECK(f.text == "ab");
    f.insert("\xE2\x82\xAC");
    f.backspace(); f.backspace(); f.backspace();
    CHECK(f.text == "b" && f.caret == 0);
    f.insert("1234567890");
    CHECK(f.text == "12345b");   // the limit counts characters
    f.right(); f.right(); f.del();
    CHECK(f.text == "12345b" && f.caret == 6);
    for (int k = 0; k < KEY_SHIFT; k++) for (int m = 0; m < 4; m++) { f.shift = m & 1; f.symbols = m & 2; CHECK(key_text(f, k).size() == 1); }
}

int main(int, char**) {
    SDL_SetHint(SDL_HINT_VIDEODRIVER, "dummy");
    SDL_Init(SDL_INIT_VIDEO);
    SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, 1280, 720, 32, SDL_PIXELFORMAT_ARGB8888);
    SDL_Renderer* r = SDL_CreateSoftwareRenderer(s);
    {
        View v;
        std::string err;
        CHECK(v.g.init(r, &err));
        test_utf8();
        test_text(v);
        test_focus(v);
        test_atlas(v, s);
        test_field();
    }
    SDL_DestroyRenderer(r);
    SDL_FreeSurface(s);
    SDL_Quit();
    std::printf(failures ? "%d failures\n" : "ui: all passed\n", failures);
    return failures != 0;
}

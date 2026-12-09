#include "Keyboard.h"
#include "Ui.h"
#include "../input/Input.h"
#include "../core/SoundFX.h"
#include "../core/Lang.h"
#include "../core/Text.h"

#include <string.h>
#include <ogc/lwp_watchdog.h>

static const char* const LETTERS[4] = {
    "1234567890-",
    "qwertyuiop/",
    "asdfghjkl:@",
    "zxcvbnm,._'",
};
static const char* const SYMBOLS[4] = {
    "!?#$%&*()=+",
    "\"<>[]{}|\\;~",
    "^`_-/:@,.'*",
    "1234567890.",
};

/* Bottom row: wide keys, as (first column, span) */
static const struct { int col, span; int sp; } BOTTOM[5] = {
    { 0, 2, 1 /* K_SHIFT */ }, { 2, 2, 2 /* K_SYM */ }, { 4, 3, 3 /* K_SPACE */ },
    { 7, 2, 4 /* K_DEL */ },   { 9, 2, 5 /* K_ENTER */ },
};

static unsigned long long nowMs() { return ticks_to_millisecs(gettime()); }

void Keyboard::reset()
{
    page = 0; shift = 0;
    selRow = 1; selCol = 0;
    flashMs = 0;
    owner = nullptr;
    shown.valid = false;
}

void Keyboard::syncCaret(const std::string& text)
{
    if (&text != owner || text.size() != ownerSize || caret > text.size()) {
        owner = &text;
        caret = text.size();
        shown.view = 0;
    }
}

void Keyboard::erasePrev(std::string& text)
{
    size_t p = Text::prevChar(text.c_str(), caret);
    text.erase(p, caret - p);
    caret = p;
}

/* What a field shows of text (masked: a '*' a character) and where the
 * caret is in it */
static std::string shownText(const std::string& text, bool masked, size_t caret, size_t& at)
{
    if (!masked) { at = caret; return text; }
    std::string d;
    at = 0;
    for (size_t i = 0; i < text.size(); i = Text::nextChar(text.c_str(), text.size(), i)) {
        if (i < caret) ++at;
        d += '*';
    }
    return d;
}

static float widthOf(const std::string& s, size_t from, size_t to, int size)
{
    return to > from ? Ui::textWidth(s.substr(from, to - from).c_str(), size) : 0.0f;
}

bool Keyboard::caretFromPointer(const ir_t& ir, const std::string& text)
{
    if (!shown.valid || !ir.valid) return false;
    if (ir.x < shown.x - 12 || ir.x > shown.x + shown.w + 12 ||
        ir.y < shown.y - 8  || ir.y > shown.y + shown.size + 10) return false;
    size_t dc;
    std::string d = shownText(text, shown.masked, caret, dc);
    const size_t view = shown.view < d.size() ? shown.view : d.size();
    /* the gap between two characters nearest to the pointer */
    size_t best = view;
    float bestDist = 1e9f;
    for (size_t i = view;; i = Text::nextChar(d.c_str(), d.size(), i)) {
        float px = shown.x + widthOf(d, view, i, shown.size);
        float dist = px > ir.x ? px - ir.x : ir.x - px;
        if (dist < bestDist) { bestDist = dist; best = i; }
        if (i >= d.size() || px > shown.x + shown.w) break;
    }
    if (shown.masked) {   /* best counts characters: back to bytes */
        size_t b = 0;
        for (size_t n = 0; n < best && b < text.size(); ++n) b = Text::nextChar(text.c_str(), text.size(), b);
        best = b;
    }
    caret = best;
    caretMs = nowMs();
    return true;
}

Keyboard::Key Keyboard::keyAt(int row, int col) const
{
    Key k{ row, col, 1, 0, K_NONE };
    if (row < 4) {
        const char* r = (page == 0 ? LETTERS : SYMBOLS)[row];
        k.ch = r[col];
        return k;
    }
    for (const auto& b : BOTTOM)
        if (col >= b.col && col < b.col + b.span) {
            k.col = b.col; k.span = b.span; k.sp = (Special)b.sp;
            return k;
        }
    return k;
}

bool Keyboard::keyUnder(const ir_t& ir, int& row, int& col) const
{
    if (!ir.valid) return false;
    float fx = (ir.x - x0) / CELL_W, fy = (ir.y - y0) / CELL_H;
    if (fx < 0 || fy < 0 || fx >= COLS || fy >= ROWS) return false;
    row = (int)fy; col = (int)fx;
    /* the gaps between keys count as nothing */
    float cx = fx - col, cy = fy - row;
    if (row < 4 && (cx < 0.04f || cx > 0.96f)) return false;
    if (cy < 0.05f || cy > 0.95f) return false;
    return true;
}

Keyboard::Result Keyboard::press(const Key& k, std::string& text, size_t maxLen)
{
    flashRow = k.row; flashCol = k.col; flashMs = nowMs();
    switch (k.sp) {
    case K_SHIFT: {
        unsigned long long t = nowMs();
        if (shift == 1 && t - lastShiftMs < 450) shift = 2;   /* double press: lock */
        else shift = shift ? 0 : 1;
        lastShiftMs = t;
        SoundFX::play(SoundFX::FX::PressKey);
        return Result::None;
    }
    case K_SYM:
        page ^= 1;
        SoundFX::play(SoundFX::FX::PressKey);
        return Result::None;
    case K_SPACE:
        if (text.size() < maxLen) { text.insert(caret, 1, ' '); ++caret; }
        caretMs = nowMs();
        SoundFX::play(SoundFX::FX::PressKey);
        return Result::None;
    case K_DEL:
        erasePrev(text);
        caretMs = nowMs();
        SoundFX::play(SoundFX::FX::Backspace);
        return Result::None;
    case K_ENTER:
        return Result::Enter;
    default: break;
    }
    if (!k.ch || text.size() >= maxLen) return Result::None;
    char c = k.ch;
    if (shift && c >= 'a' && c <= 'z') c = (char)(c - 32);
    text.insert(caret, 1, c);
    ++caret;
    caretMs = nowMs();
    if (shift == 1 && page == 0 && k.ch >= 'a' && k.ch <= 'z') shift = 0;   /* one-shot */
    SoundFX::play(SoundFX::FX::PressKey);
    return Result::None;
}

Keyboard::Result Keyboard::update(const ir_t& ir, std::string& text, size_t maxLen)
{
    struct Done {   /* whatever returns: the text as the caret knows it */
        Keyboard& kb; const std::string& t;
        ~Done() { kb.ownerSize = t.size(); }
    } done{ *this, text };
    syncCaret(text);

    /* USB keyboard: typed straight in at the caret, Enter is the action key */
    const size_t before = text.size(), caretBefore = caret;
    if (Input::typeInto(text, maxLen, &caret) == Input::Typed::Enter) return Result::Enter;
    if (text.size() > before)      SoundFX::play(SoundFX::FX::PressKey);
    else if (text.size() < before) SoundFX::play(SoundFX::FX::Backspace);
    if (text.size() != before || caret != caretBefore) caretMs = nowMs();

    /* the caret: 1 / 2, or A with the pointer on the text */
    if (Input::is1Pressed() && caret > 0) {
        caret = Text::prevChar(text.c_str(), caret);
        caretMs = nowMs();
        SoundFX::play(SoundFX::FX::Select);
    }
    if (Input::is2Pressed() && caret < text.size()) {
        caret = Text::nextChar(text.c_str(), text.size(), caret);
        caretMs = nowMs();
        SoundFX::play(SoundFX::FX::Select);
    }
    if (Input::isAJustPressed() && caretFromPointer(ir, text)) {
        SoundFX::play(SoundFX::FX::Select);
        return Result::None;
    }

    /* Pointer: the highlight follows it */
    int pr, pc;
    bool overKey = keyUnder(ir, pr, pc);
    if (overKey) { Key k = keyAt(pr, pc); selRow = k.row; selCol = k.col; }

    /* D-pad */
    if (Input::isUpPressed())   selRow = (selRow + ROWS - 1) % ROWS;
    if (Input::isDownPressed()) selRow = (selRow + 1) % ROWS;
    if (Input::isLeftPressed()) {
        Key k = keyAt(selRow, selCol);
        selCol = (k.col + COLS - 1) % COLS;
    }
    if (Input::isRightPressed()) {
        Key k = keyAt(selRow, selCol);
        selCol = (k.col + k.span) % COLS;
    }

    if (Input::isAJustPressed()) {
        if (ir.valid) {
            /* with the pointer on screen, only the key under it counts */
            if (overKey) return press(keyAt(pr, pc), text, maxLen);
        } else {
            return press(keyAt(selRow, selCol), text, maxLen);
        }
    }
    if (Input::isLPressed()) press(Key{ 4, 0, 2, 0, K_SHIFT }, text, maxLen);   /* - */
    if (Input::isActionPressed()) return Result::Enter;                       /* + (GameCube Z) */
    if (Input::isBackPressed()) {
        if (text.empty()) return Result::Cancel;
        if (caret > 0) {
            erasePrev(text);
            caretMs = nowMs();
            SoundFX::play(SoundFX::FX::Backspace);
        }
    }
    return Result::None;
}

void Keyboard::renderText(float x, float y, float w, const std::string& text, int size, u32 color,
                          bool masked) const
{
    /* the caret update() knows, else (another text) its end */
    const size_t c = (&text == owner && caret <= text.size()) ? caret : text.size();
    size_t dc;
    const std::string d = shownText(text, masked, c, dc);
    const float room = w - 4;
    /* scrolled to keep the caret in sight, and as little as it can */
    size_t view = shown.valid ? (shown.view < dc ? shown.view : dc) : 0;
    while (view < dc && widthOf(d, view, dc, size) > room) view = Text::nextChar(d.c_str(), d.size(), view);
    while (view > 0) {   /* the end of the text in sight: no room left empty */
        size_t p = Text::prevChar(d.c_str(), view);
        if (widthOf(d, p, d.size(), size) > room) break;
        view = p;
    }
    size_t end = view;
    while (end < d.size()) {
        size_t n = Text::nextChar(d.c_str(), d.size(), end);
        if (widthOf(d, view, n, size) > room) break;
        end = n;
    }
    if (end > view) Ui::text(x, y, d.substr(view, end - view).c_str(), size, color);

    /* the caret: steady for a moment after it moves, then blinking */
    const unsigned long long t = nowMs() - caretMs;
    if (t < 500 || (t / 500) % 2 == 0)
        Ui::roundRect(x + widthOf(d, view, dc, size), y, 2, size + 2, 1, Ui::pal().accent);

    shown.x = x; shown.y = y; shown.w = w; shown.size = size;
    shown.view = view; shown.masked = masked; shown.valid = true;
}

const char* Keyboard::label(const Key& k, char* buf) const
{
    switch (k.sp) {
    /* TRANSLATORS: keys of the on-screen keyboard; keep the arrow in front */
    case K_SHIFT: return shift == 2 ? N_("\xe2\x87\xaa Caps") : N_("\xe2\x87\xa7 Shift");
    case K_SYM:   return page == 0 ? "#+=" : "ABC";
    case K_SPACE: return N_("Space");
    case K_DEL:   return N_("\xe2\x86\x90 Delete");
    case K_ENTER: return enterLabel;
    default: break;
    }
    buf[0] = (shift && k.ch >= 'a' && k.ch <= 'z') ? (char)(k.ch - 32) : k.ch;
    buf[1] = 0;
    return buf;
}

void Keyboard::render(const ir_t& ir) const
{
    const Ui::Palette& p = Ui::pal();
    int hr = -1, hc = -1;
    bool hover = keyUnder(ir, hr, hc);
    Key hk = hover ? keyAt(hr, hc) : Key{ -1, -1, 0, 0, K_NONE };
    Key sk = keyAt(selRow, selCol);
    unsigned long long t = nowMs();

    for (int row = 0; row < ROWS; ++row) {
        for (int col = 0; col < COLS; ) {
            Key k = keyAt(row, col);
            col = k.col + k.span;
            float x = x0 + k.col * CELL_W + 2, y = y0 + row * CELL_H + 2;
            float w = k.span * CELL_W - 4, h = CELL_H - 4;
            bool sel = (k.row == sk.row && k.col == sk.col);
            bool hov = hover && k.row == hk.row && k.col == hk.col;
            /* typed: the key dips for a moment */
            float flash = (k.row == flashRow && k.col == flashCol && t - flashMs < 140)
                        ? 1.0f - (t - flashMs) / 140.0f : 0.0f;
            if (flash > 0) { x += 1.5f * flash; y += 2.0f * flash; w -= 3 * flash; h -= 3 * flash; }

            char buf[4];
            const char* lab = label(k, buf);
            bool special = k.sp != K_NONE;
            if (k.sp == K_ENTER) {
                /* action key: always in the accent colour */
                if (sel) Ui::shadow(x - 2, y - 2, w + 4, h + 4, 9, 8.0f, p.glow);
                Ui::roundRect(x, y, w, h, 7, Ui::mix(p.accent, 0xFFFFFFFF, sel ? 0.35f : 0.15f), p.accentDark);
                if (sel) Ui::roundBorder(x, y, w, h, 7, 2.0f, 0xFFFFFFC0);
                Ui::textCentered(x + w * 0.5f, y + (h - 15) * 0.5f - 1, tr(lab), 15, p.textOnAccent);
                continue;
            }
            bool latched = (k.sp == K_SHIFT && shift) || (k.sp == K_SYM && page == 1);
            Ui::key(x, y, w, h, lab, sel, hov && !sel, special, latched);
        }
    }
}

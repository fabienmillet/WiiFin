/* LibraryView: Live TV's guide (2 on the channel list).  A row per channel,
 * the time across (two hours shown, half hours marked, a line at now), a
 * block per programme sized by its length; the card under it tells the one
 * selected.  A plays the channel of a programme on now, or shows the whole
 * text of another.  The programmes are fetched for the rows shown, about
 * eight hours at a time, as the guide scrolls. */
#include "LibraryView.h"
#include "LibraryDraw.h"
#include "Ui.h"
#include "../input/Input.h"
#include "../core/Lang.h"
#include <stdio.h>
#include <time.h>

using namespace LibDraw;

static const int       G_ROWS  = 6;
static const int       G_ROW_H = 34;
static const int       G_RY    = 72;                 /* the first row */
static const int       G_CH_X  = 20, G_CH_W = 128;   /* the channels' column */
static const int       G_GX    = G_CH_X + G_CH_W + 4, G_GW = 620 - G_GX;   /* the time */
static const long long G_SPAN  = 2 * 3600;           /* shown across */
static const long long G_FETCH = 6 * 3600;           /* asked for at once */
static const int       G_MAX_CHANNELS = 500;
static const int       G_CARD_Y = G_RY + G_ROWS * G_ROW_H + 6;

/* now, in UTC: the Wii's clock is the local time (see utcOffset) */
static long long nowUtc() { return (long long)time(nullptr) - JellyfinClient::utcOffset(); }
static long long halfHour(long long t) { return t - ((t % 1800) + 1800) % 1800; }

/* a time (UTC) on the Wii's clock: 21:30, or 9:30 PM */
static std::string clockAt(long long utc)
{
    time_t t = (time_t)(utc + JellyfinClient::utcOffset());
    struct tm g;
    gmtime_r(&t, &g);
    char b[24];
    if (Ui::clock12h())
        snprintf(b, sizeof(b), "%d:%02d %s", g.tm_hour % 12 ? g.tm_hour % 12 : 12, g.tm_min,
                 g.tm_hour < 12 ? tr("AM") : tr("PM"));
    else
        snprintf(b, sizeof(b), "%02d:%02d", g.tm_hour, g.tm_min);
    return b;
}

/* the day of a time (UTC): "Thu 27/11" (11/27 with the 12-hour clock) */
static std::string dayAt(long long utc)
{
    static const char* const days[7] = { N_("Sun"), N_("Mon"), N_("Tue"), N_("Wed"),
                                         N_("Thu"), N_("Fri"), N_("Sat") };
    time_t t = (time_t)(utc + JellyfinClient::utcOffset());
    struct tm g;
    gmtime_r(&t, &g);
    char b[32];
    if (Ui::clock12h()) snprintf(b, sizeof(b), "%s %02d/%02d", tr(days[g.tm_wday % 7]), g.tm_mon + 1, g.tm_mday);
    else                snprintf(b, sizeof(b), "%s %02d/%02d", tr(days[g.tm_wday % 7]), g.tm_mday, g.tm_mon + 1);
    return b;
}

static float xAt(long long t, long long start)
{
    return G_GX + (float)(t - start) * G_GW / (float)G_SPAN;
}

void LibraryView::freeGuide()
{
    guideChannels.clear();
    guideProgs.clear();
    guideFrom.clear();
    guideTo.clear();
    guideMore = false;
    guideSel  = -1;
}

void LibraryView::loadGuide()
{
    freeGuide();
    bool ok = false;
    std::string err;
    runWithLoading([&]() {
        char q[160];
        snprintf(q, sizeof(q), "/LiveTv/Channels?UserId=%s&EnableUserData=false&Limit=%d",
                 auth.userId.c_str(), G_MAX_CHANNELS);
        ok = client.getItemsByQuery(serverUrl, auth, q, guideChannels);
        if (!ok) err = client.lastError();
    });
    if (!ok) { errMsg = err; state = State::Error; return; }
    if (guideChannels.empty()) { state = State::ItemsReady; return; }
    const int n = (int)guideChannels.size();
    guideProgs.assign(n, std::vector<LiveProgram>());
    guideFrom.assign(n, 0);
    guideTo.assign(n, 0);
    /* the channel selected on the list, in the middle */
    guideRow = itemSel < n ? itemSel : n - 1;
    guideTop = guideRow - G_ROWS / 2;
    if (guideTop > n - G_ROWS) guideTop = n - G_ROWS;
    if (guideTop < 0) guideTop = 0;
    const long long now = nowUtc();
    guideStart = halfHour(now);
    guideFocus = now;
    guideFetch();
    guidePick(guideFocus);
    SYS_Report("[LiveTv] guide: %d channel(s), from %s\n", n, clockAt(guideStart).c_str());
    state = State::GuideReady;
}

/* the rows shown, over the time shown: their programmes when not there yet
 * (six hours from the left edge); rows far away let go of theirs */
bool LibraryView::guideFetch()
{
    const int n = (int)guideChannels.size();
    std::vector<std::string> ids;
    std::vector<int> rows;
    for (int r = guideTop; r < guideTop + G_ROWS && r < n; ++r)
        if (guideFrom[r] > guideStart || guideTo[r] < guideStart + G_SPAN) {
            ids.push_back(guideChannels[r].id);
            rows.push_back(r);
        }
    for (int r = 0; r < n; ++r)
        if ((r < guideTop - 3 * G_ROWS || r > guideTop + 4 * G_ROWS) && guideTo[r]) {
            std::vector<LiveProgram>().swap(guideProgs[r]);
            guideFrom[r] = guideTo[r] = 0;
        }
    if (ids.empty()) return true;
    /* two hours back too (Left goes from programme to programme), not
     * before the half hour of now */
    const long long nowHalf = halfHour(nowUtc());
    const long long from = guideStart - 2 * 3600 > nowHalf ? guideStart - 2 * 3600 : nowHalf;
    const long long to = guideStart + G_FETCH;
    std::vector<LiveProgram> got;
    bool ok = false;
    runWithLoading([&]() { ok = client.getLivePrograms(serverUrl, auth, ids, from, to, true, got); });
    if (!ok) return false;
    for (int r : rows) {
        guideProgs[r].clear();
        guideFrom[r] = from;
        guideTo[r]   = to;
    }
    for (LiveProgram& p : got)
        for (int r : rows)
            if (guideChannels[r].id == p.channelId) { guideProgs[r].push_back(std::move(p)); break; }
    return true;
}

/* the selection on the current row: the programme on at that time, else the
 * next one, else the last */
void LibraryView::guidePick(long long at)
{
    guideSel = -1;
    if (guideRow < 0 || guideRow >= (int)guideProgs.size()) return;
    const std::vector<LiveProgram>& ps = guideProgs[guideRow];
    for (int i = 0; i < (int)ps.size(); ++i) {
        if (ps[i].end <= at) continue;
        guideSel = i;
        return;
    }
    if (!ps.empty()) guideSel = (int)ps.size() - 1;
}

bool LibraryView::updateGuide(ir_t& ir, bool aPressed)
{
    const int n = (int)guideChannels.size();
    const long long now = nowUtc(), minStart = halfHour(now);
    if (guideMore) {   /* the whole text: A or B closes it */
        if (aPressed || Input::isBackPressed()) guideMore = false;
        return false;
    }
    if (Input::isBackPressed()) { freeGuide(); state = State::ItemsReady; return false; }

    auto toRow = [&](int r) {
        if (r < 0) r = 0;
        if (r > n - 1) r = n - 1;
        guideRow = r;
        if (guideRow < guideTop) guideTop = guideRow;
        if (guideRow >= guideTop + G_ROWS) guideTop = guideRow - G_ROWS + 1;
        guideFetch();
        guidePick(guideFocus);
    };
    /* the window moved: the rows' programmes for it, the same time kept */
    auto toStart = [&](long long s) {
        if (s < minStart) s = minStart;
        guideStart = s;
        guideFetch();
        guidePick(guideFocus);
    };
    const std::vector<LiveProgram>* row = guideRow < (int)guideProgs.size() ? &guideProgs[guideRow] : nullptr;

    if (Input::isUpPressed())   { irMode = false; toRow(guideRow - 1); }
    if (Input::isDownPressed()) { irMode = false; toRow(guideRow + 1); }
    if (Input::isLPressed())    { irMode = false; toRow(guideRow - G_ROWS); }
    if (Input::isRPressed())    { irMode = false; toRow(guideRow + G_ROWS); }
    row = guideRow < (int)guideProgs.size() ? &guideProgs[guideRow] : nullptr;
    if (Input::isLeftPressed()) {
        irMode = false;
        if (row && guideSel > 0 && (*row)[guideSel - 1].end > now) {   /* not one over */
            const LiveProgram& p = (*row)[guideSel - 1];
            guideFocus = p.start > minStart ? p.start : minStart;
            toStart(p.start < guideStart ? halfHour(p.start) : guideStart);
        } else if (guideStart > minStart) {
            guideFocus -= 1800;
            if (guideFocus < now) guideFocus = now;
            toStart(guideStart - 1800);
        }
    }
    if (Input::isRightPressed()) {
        irMode = false;
        if (row && guideSel >= 0 && guideSel + 1 < (int)row->size()) {
            const LiveProgram& p = (*row)[guideSel + 1];
            guideFocus = p.start;
            /* its start in sight, half an hour before it on the left */
            toStart(p.start >= guideStart + G_SPAN - 900 ? halfHour(p.start) - 1800 : guideStart);
        } else {
            guideFocus += 1800;
            toStart(guideStart + 1800);
        }
    }

    /* the pointer: the programme (or the channel) under it */
    int hoverRow = -1, hoverProg = -1;
    bool hoverChannel = false;
    if (ir.valid && ir.y >= G_RY && ir.y < G_RY + G_ROWS * G_ROW_H) {
        const int r = guideTop + (int)((ir.y - G_RY) / G_ROW_H);
        if (r < n) {
            hoverRow = r;
            if (ir.x >= G_CH_X && ir.x < G_CH_X + G_CH_W) hoverChannel = true;
            else if (ir.x >= G_GX && ir.x < G_GX + G_GW)
                for (int i = 0; i < (int)guideProgs[r].size(); ++i) {
                    const LiveProgram& p = guideProgs[r][i];
                    if (ir.x >= xAt(p.start, guideStart) && ir.x < xAt(p.end, guideStart)) { hoverProg = i; break; }
                }
        }
    }
    if (irMode && hoverRow >= 0 && (hoverProg >= 0 || hoverChannel)) {
        guideRow = hoverRow;
        if (hoverProg >= 0) {
            guideSel = hoverProg;
            const LiveProgram& p = guideProgs[guideRow][guideSel];
            guideFocus = p.start > guideStart ? p.start : guideStart;
        } else {
            guidePick(now);
        }
    }

    if (aPressed && guideRow < n && (!ir.valid || hoverRow >= 0)) {
        const LiveProgram* p = guideSel >= 0 && guideSel < (int)guideProgs[guideRow].size()
                             ? &guideProgs[guideRow][guideSel] : nullptr;
        if (hoverChannel || !p || (p->start <= now && now < p->end)) {
            SYS_Report("[LiveTv] guide: play %s\n", guideChannels[guideRow].name.c_str());
            return playChannel(guideChannels[guideRow]);
        }
        guideMore = true;   /* later (or over): its whole text */
    }
    return false;
}

void LibraryView::renderGuide(ir_t& ir)
{
    const Ui::Palette& p = Ui::pal();
    const int n = (int)guideChannels.size();
    const long long now = nowUtc();

    drawBreadcrumb(currentLibName + "  \xc2\xb7  " + tr("Guide"), 20, 420);
    Ui::textRight(620, 18, dayAt(guideStart).c_str(), 15, headerDim());
    headerLine(46);

    /* the half hours */
    for (long long t = guideStart; t < guideStart + G_SPAN; t += 1800) {
        const float x = xAt(t, guideStart);
        Ui::roundRect(x, 56, 1, 12, 0, Ui::alpha(p.textDim, 0.6f));
        Ui::text(x + 5, 53, clockAt(t).c_str(), 12, p.textDim);
    }

    for (int i = 0; i < G_ROWS; ++i) {
        const int r = guideTop + i;
        if (r >= n) break;
        const int y = G_RY + i * G_ROW_H;
        const bool rowSel = r == guideRow;
        /* the channel */
        const bool chHover = ir.valid && ir.y >= y && ir.y < y + G_ROW_H && ir.x >= G_CH_X && ir.x < G_CH_X + G_CH_W;
        drawRow(G_CH_X, y + 2, G_CH_W, G_ROW_H - 4, chHover ? 0.6f : rowSel ? 0.25f : 0.0f);
        Ui::text(G_CH_X + 8, y + 9, fitText(font, filterDejaVu(guideChannels[r].name, 60), 13, G_CH_W - 14).c_str(),
                 13, rowSel ? p.text : p.textDim);
        /* its programmes */
        const std::vector<LiveProgram>& ps = guideProgs[r];
        bool any = false;
        for (int k = 0; k < (int)ps.size(); ++k) {
            const LiveProgram& pr = ps[k];
            float x0 = xAt(pr.start, guideStart), x1 = xAt(pr.end, guideStart);
            if (x1 <= G_GX || x0 >= G_GX + G_GW) continue;
            any = true;
            if (x0 < G_GX) x0 = G_GX;
            if (x1 > G_GX + G_GW) x1 = G_GX + G_GW;
            const bool sel   = rowSel && k == guideSel;
            const bool hover = ir.valid && ir.y >= y && ir.y < y + G_ROW_H && ir.x >= x0 && ir.x < x1;
            const bool onNow = pr.start <= now && now < pr.end;
            const float f = focusOf(sel, hover);
            const int w = (int)(x1 - x0) - 2;
            if (w < 3) continue;
            drawRow((int)x0 + 1, y + 2, w, G_ROW_H - 4, f);
            if (onNow) {   /* how far it is: a thin bar along its bottom, up to now */
                const float bw = xAt(now, guideStart) - x0 - 6;
                if (bw > 0) Ui::roundRect(x0 + 4, y + G_ROW_H - 8, bw, 2, 1, p.accent);
            }
            if (w >= 22) {
                const u32 c = pr.end <= now ? Ui::alpha(p.textDim, 0.7f) : Ui::mix(p.text, p.accentDark, f);
                Ui::text(x0 + 7, y + 10, fitText(font, filterDejaVu(pr.name, 80), 13, w - 12).c_str(), 13, c);
            }
        }
        if (!any)
            Ui::text(G_GX + 8, y + 10, tr("No programme information"), 13, Ui::alpha(p.textDim, 0.7f));
    }
    /* now */
    if (now >= guideStart && now < guideStart + G_SPAN) {
        const float x = xAt(now, guideStart);
        Ui::triangle(x - 5, 62, x + 5, 62, x, 69, p.accent);
        Ui::roundRect(x - 1, 68, 2, G_ROWS * G_ROW_H + 4, 1, p.accent);
    }
    Ui::scrollbar(624, G_RY + 2, G_ROWS * G_ROW_H - 4, guideTop, G_ROWS, n);

    /* the programme selected */
    const LiveProgram* sel = guideRow < n && guideSel >= 0 && guideSel < (int)guideProgs[guideRow].size()
                           ? &guideProgs[guideRow][guideSel] : nullptr;
    const int CH = 418 - G_CARD_Y;
    Ui::card(20, G_CARD_Y, 600, CH, 12, 0.0f);
    bool onNow = false;
    if (sel) {
        onNow = sel->start <= now && now < sel->end;
        Ui::text(34, G_CARD_Y + 10, fitText(font, filterDejaVu(sel->name, 120), 17, 560).c_str(), 17, p.text);
        std::string when = clockAt(sel->start) + " \xe2\x80\x93 " + clockAt(sel->end);
        if (onNow) when += std::string("  \xc2\xb7  ") + tr("On now");
        if (!sel->episodeTitle.empty()) when = sel->episodeTitle + "  \xc2\xb7  " + when;
        Ui::text(34, G_CARD_Y + 34, fitText(font, filterDejaVu(when, 160), 13, 570).c_str(), 13, p.accentDark);
        const int lines = (CH - 62) / 17;
        std::vector<std::string> ov = wrapText(filterDejaVu(sel->overview, 2000), 13, 570, lines);
        for (size_t i = 0; i < ov.size(); ++i)
            Ui::text(34, G_CARD_Y + 56 + (int)i * 17, ov[i].c_str(), 13, p.textDim);
    } else if (guideRow < n) {
        Ui::text(34, G_CARD_Y + 10, fitText(font, filterDejaVu(guideChannels[guideRow].name, 80), 17, 560).c_str(),
                 17, p.text);
        Ui::text(34, G_CARD_Y + 34, tr("No programme information"), 13, p.textDim);
    }

    const Ui::Hint l[] = { { "A", (onNow || !sel) ? N_("Play") : N_("Details") }, { "B", N_("Back") } };
    const Ui::Hint r[] = { { "-/+", N_("Page") } };
    Ui::footer(l, 2, r, n > G_ROWS ? 1 : 0);

    /* the whole text of a later programme */
    if (guideMore && sel) {
        Ui::roundRect(Ui::screenLeft(), 0, Ui::screenWidth(), 480, 0, p.dim);
        std::vector<std::string> ov = wrapText(filterDejaVu(sel->overview, 4000), 14, 500, 12);
        const int H = 92 + (int)ov.size() * 19;
        const int Y = (480 - H) / 2;
        Ui::card(50, Y, 540, H, 16, 0.0f);
        Ui::text(70, Y + 16, fitText(font, filterDejaVu(sel->name, 120), 18, 500).c_str(), 18, p.text);
        std::string when = dayAt(sel->start) + "  " + clockAt(sel->start) + " \xe2\x80\x93 " + clockAt(sel->end);
        if (!sel->episodeTitle.empty()) when = sel->episodeTitle + "  \xc2\xb7  " + when;
        Ui::text(70, Y + 42, fitText(font, filterDejaVu(when, 160), 13, 500).c_str(), 13, p.accentDark);
        for (size_t i = 0; i < ov.size(); ++i)
            Ui::text(70, Y + 70 + (int)i * 19, ov[i].c_str(), 14, p.text);
    }
}

std::string LibraryView::liveClock(long long utc) { return clockAt(utc); }

/* the list's "Next:": the programme after the one on now, for the first
 * channels of the list (fetched with it, without their texts) */
void LibraryView::liveNextFetch()
{
    liveNext.clear();
    std::vector<std::string> ids;
    const int n = feed.total() < 30 ? feed.total() : 30;
    for (int i = 0; i < n; ++i) {
        JellyfinItem it;
        if (feed.get(i, it) && it.type == "TvChannel") ids.push_back(it.id);
    }
    if (ids.empty()) return;
    const long long now = nowUtc();
    std::vector<LiveProgram> got;
    if (!client.getLivePrograms(serverUrl, auth, ids, now, now + 4 * 3600, false, got)) return;
    for (const std::string& id : ids)
        for (const LiveProgram& p : got)
            if (p.channelId == id && p.start > now) { liveNext.push_back(p); break; }
}

#include "app.h"

#include <dlfcn.h>
#include <inkview.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <mutex>

#include "draw.h"
#include "fsutil.h"
#include "http.h"
#include "layout.h"
#include "when.h"

namespace pj {

namespace {

#ifndef PJ_STORAGE  // the simulator on a PC uses another folder
#define PJ_STORAGE "/mnt/ext1"
#endif
// The reader looks for books everywhere but in system/.
const std::string ROOT = PJ_STORAGE "/system/postoj";
const long MAX_LOG = 256 * 1024;
const int PAUSE_US = 300000;  // between the requests of a download
const int FULL_EVERY = 10;    // pages

Ui* ui = nullptr;
std::vector<std::function<void()>> laterFns;
std::mutex network;  // one request at a time, out of respect for the web

void laterTrampoline() {
    auto fns = std::move(laterFns);
    laterFns.clear();
    for (const auto& fn : fns) fn();
}
// Runs fn from the event loop a moment later, when the screen is drawn.
void later(std::function<void()> fn) {
    laterFns.push_back(std::move(fn));
    SetHardTimer("pj_later", laterTrampoline, 100);
}
void pollTrampoline() { ui->poll(); }

std::string explain(Outcome o) {
    switch (o) {
        case Outcome::Offline: return "Bez pripojenia. Ukazujem uložené články.";
        case Outcome::Refused: return "Postoj teraz neodpovedá. Skús to neskôr.";
        case Outcome::Changed: return "Postoj zmenil stránku, appku treba opraviť.";
        case Outcome::Full: return "Článok sa nedá uložiť. Je v čítačke miesto?";
        default: return "";
    }
}

#ifdef PJ_SIM  // pages from a folder, see tools/simulator/web.py
bool request(const std::atomic<bool>& cancel, const std::string& url, std::string& body, std::string& err) {
    std::string name;
    for (char c : url) name += (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ? c : '_';
    if (cancel) return err = "cancelled", false;
    static std::atomic<bool> down{false};  // "!down" in a page: Wi-Fi is lost there; "!curl 23": only this one fails
    const bool found = readFile(std::string(std::getenv("SIM_WEB")) + "/" + name, body);
    if (found && body == "!down") down = true;
    if (down) return err = "curl 6", false;
    if (found && body[0] == '!') return err = body.substr(1), false;
    if (found) return true;
    std::printf("404 %s\n", url.c_str());
    return err = "HTTP 404", false;
}
#else
bool request(const std::atomic<bool>& cancel, const std::string& url, std::string& body, std::string& err) {
    return Http(&cancel).get(url, body, err);
}
#endif

}  // namespace

void appLog(const char* fmt, ...) {
    static std::mutex mutex;
    static FILE* f = nullptr;
    std::lock_guard<std::mutex> lock(mutex);
    if (!f) {
        makeDirs(ROOT);
        const std::string path = ROOT + "/postoj.log";
        struct stat st;
        f = std::fopen(path.c_str(), stat(path.c_str(), &st) == 0 && st.st_size > MAX_LOG ? "w" : "a");
        if (!f) return;
    }
    const std::time_t t = std::time(nullptr);
    char stamp[32];
    std::strftime(stamp, sizeof stamp, "%Y-%m-%d %H:%M:%S", std::localtime(&t));
    std::fprintf(f, "[%s] ", stamp);
    va_list ap;
    va_start(ap, fmt);
    std::vfprintf(f, fmt, ap);
    va_end(ap);
    std::fputc('\n', f);
    std::fflush(f);
}

Ui::Ui() : store_(ROOT), reader_(store_), lists_(sections().size()) {
    ui = this;
    Http::globalInit();
}

int Ui::onEvent(int type, int par1, int par2) {
    switch (type) {
        case EVT_INIT:
            SetPanelType(PANEL_ENABLED);
            followDarkMode();
            appLog("start %s, %s, firmware %s", PJ_VERSION, GetDeviceModel(), GetSoftwareVersion());
            for (size_t i = 0; i < lists_.size(); ++i) {
                lists_[i].items = store_.list(static_cast<int>(i));
                lists_[i].more = sections()[i].pages && !lists_[i].items.empty();
            }
            later([this] { refresh(false); });
            break;
        case EVT_SHOW:
        case EVT_INVERTED:
            draw();
            break;
        case EVT_POINTERUP:
            tap(par1, par2);
            break;
        case EVT_KEYPRESS:
            key(par1);
            break;
        case EVT_HIDE:
            if (screen_ == Screen::Article) reader_.leave();
            break;
        case EVT_EXIT: {
            if (screen_ == Screen::Article) reader_.leave();
            for (auto& j : jobs_) j->cancel = true;
            for (auto& j : jobs_) j->thread.join();
            jobs_.clear();
            const int removed = store_.cleanUp(std::time(nullptr));  // now that nothing is being written
            appLog("exit, %d old articles removed", removed);
            break;
        }
        default:
            break;
    }
    return 0;
}

// --- jobs -----------------------------------------------------------------------------------

Ui::Job* Ui::running(Work kind) const {
    for (const auto& j : jobs_)
        if (j->kind == kind && !j->cancel) return j.get();
    return nullptr;
}

void Ui::stop(Work kind) {
    if (Job* j = running(kind)) j->cancel = true;  // poll() joins it, nobody waits here
}

void Ui::start(Work kind, std::function<void(Job&, const Get&)> work, std::function<void()> finish) {
    stop(kind);
    jobs_.emplace_back(new Job());
    Job* j = jobs_.back().get();
    j->kind = kind;
    j->finish = std::move(finish);
    j->thread = std::thread([j, work] {
        const Get get = [j](const std::string& url, std::string& body, std::string& err) {
            std::lock_guard<std::mutex> lock(network);
            const bool ok = request(j->cancel, url, body, err);
            if (!ok && err != "cancelled") appLog("%s: %s", url.c_str(), err.c_str());
            return ok;
        };
        work(*j, get);
        j->done = true;
    });
    SetHardTimer("pj_poll", pollTrampoline, 250);
}

void Ui::poll() {
    std::vector<std::unique_ptr<Job>> ended;
    for (size_t i = 0; i < jobs_.size();) {
        if (jobs_[i]->done) {
            jobs_[i]->thread.join();
            ended.push_back(std::move(jobs_[i]));
            jobs_.erase(jobs_.begin() + static_cast<long>(i));
        } else {
            ++i;
        }
    }
    for (const auto& j : ended)
        if (!j->cancel) j->finish();
    if (const Job* j = running(Work::Download)) {
        const std::string s = "Sťahujem " + std::to_string(j->status.done) + " / " + std::to_string(j->status.total) + ", ťuknutím sem zrušíš";
        if (s != message_ && j->status.total && !running(Work::View)) message(s);
    }
    if (!jobs_.empty()) SetHardTimer("pj_poll", pollTrampoline, 250);
}

bool Ui::online(bool ask) {
    if (QueryNetwork() & NET_CONNECTED) {
        wifiFailed_ = false;
        return true;
    }
    if (!ask && wifiFailed_) return false;
    message("Pripájam sa na Wi-Fi…");
    auto silent = reinterpret_cast<int (*)(const char*)>(dlsym(RTLD_DEFAULT, "NetConnectSilent"));
    const int rc = ask || !silent ? NetConnect(nullptr) : silent(nullptr);
    appLog("connect: %d", rc);
    wifiFailed_ = rc != NET_OK;
    message_.clear();
    return !wifiFailed_;
}

// --- drawing --------------------------------------------------------------------------------

void Ui::measure() {
    width_ = ScreenWidth();
    height_ = ScreenHeight() - PanelHeight();
    margin_ = width_ / 27;
    headerH_ = height_ / 12;
    tabH_ = height_ / 20;
    footerH_ = height_ / 14;
    perPage_ = 6;
    rowH_ = (height_ - headerH_ - 2 * tabH_ - footerH_) / perPage_;
    if (titleFont_) return;
    titleFont_ = OpenFont(DEFAULTFONTB, height_ / 27, 1);
    rowFont_ = OpenFont(DEFAULTFONTB, height_ / 41, 1);
    subFont_ = OpenFont(DEFAULTFONT, height_ / 50, 1);
}

void Ui::text(const void* font, int color, int x, int y, int w, int h, const std::string& s, int flags) {
    SetFont(static_cast<const ifont*>(font), color);
    DrawTextRect(x, y, w, h, s.c_str(), flags);
}

int Ui::listTop() const { return headerH_ + 2 * tabH_; }

std::vector<Item> Ui::shown() const { return screen_ == Screen::Saved ? saved_ : lists_[static_cast<size_t>(section_)].items; }

void Ui::draw(bool full) {
    measure();
    spots_.clear();
    ClearScreen();
    switch (screen_) {
        case Screen::List: {
            header("Postoj", false);
            button(0, Icon::More, [this] { go(Screen::Menu); });
            button(1, Icon::Star, [this] { go(Screen::Saved); });
            button(2, Icon::Download, [this] { download(); });
            std::vector<std::string> names;
            for (const Section& s : sections()) names.push_back(s.name);
            tabs(names, section_, headerH_, 4, [this](int i) { choose(i); });
            const List& l = lists_[static_cast<size_t>(section_)];
            rows(l.items, listTop(), l.more);
            break;
        }
        case Screen::Saved:
            header("V čítačke", true);
            tabs({"Všetky stiahnuté", "S hviezdičkou"}, starsOnly_, headerH_ + tabH_ / 2, 2, [this](int i) {
                starsOnly_ = i == 1;
                go(Screen::Saved);
            });
            rows(saved_, listTop(), false);
            break;
        case Screen::Menu: menu(); break;
        case Screen::Support: support(); break;
        case Screen::Article: articlePage(); break;
    }
    DrawPanel(nullptr, "", nullptr, -1);
    if (full) FullUpdate();
    else PartialUpdate(0, 0, width_, height_);
}

void Ui::header(const std::string& title, bool back) {
    int x = margin_;
    if (back) {
        const int s = headerH_ / 2;
        drawIcon(Icon::Back, margin_ / 2, (headerH_ - s) / 2, s);
        spots_.push_back({0, 0, headerH_ * 3 / 2, headerH_, [this] { this->back(); }});
        x += s;
    }
    text(titleFont_, BLACK, x, 0, width_ / 2, headerH_, title, ALIGN_LEFT | VALIGN_MIDDLE);
    FillArea(0, headerH_ - 3, width_, 3, BLACK);
}

void Ui::button(int place, Icon icon, std::function<void()> action) {  // 0: the last one on the right
    const int s = headerH_ / 2, w = headerH_ * 5 / 4, x = width_ - (place + 1) * w;
    drawIcon(icon, x + (w - s) / 2, (headerH_ - s) / 2, s);
    spots_.push_back({x, 0, w, headerH_, std::move(action)});
}

void Ui::tabs(const std::vector<std::string>& names, int chosen, int y, int columns, std::function<void(int)> action) {
    const int w = width_ / columns;
    for (int i = 0; i < static_cast<int>(names.size()); ++i) {
        const int x = i % columns * w, top = y + i / columns * tabH_;
        if (i == chosen) FillArea(x + 4, top + 4, w - 8, tabH_ - 8, BLACK);
        text(subFont_, i == chosen ? WHITE : BLACK, x, top, w, tabH_, names[static_cast<size_t>(i)], ALIGN_CENTER | VALIGN_MIDDLE);
        spots_.push_back({x, top, w, tabH_, [action, i] { action(i); }});
    }
    FillArea(0, listTop() - 2, width_, 2, BLACK);
}

void Ui::rows(const std::vector<Item>& items, int top, bool more) {
    const int count = static_cast<int>(items.size()) + more, pages = std::max(1, (count + perPage_ - 1) / perPage_);
    page_ = std::max(0, std::min(page_, pages - 1));
    for (int i = page_ * perPage_; i < std::min(count, (page_ + 1) * perPage_); ++i) {
        const int y = top + i % perPage_ * rowH_;
        if (i == static_cast<int>(items.size())) {
            text(rowFont_, BLACK, 0, y, width_, rowH_, "Ďalšie články", ALIGN_CENTER | VALIGN_MIDDLE);
            spots_.push_back({0, y, width_, rowH_, [this] { loadMore(); }});
            continue;
        }
        const Item item = items[static_cast<size_t>(i)];
        row(item, y);
        spots_.push_back({0, y, width_, rowH_, [this, item] { openItem(item); }});
    }
    if (!count) {
        const char* const none = screen_ == Screen::Saved ? (starsOnly_ ? "Zatiaľ nič nemá hviezdičku." : "Zatiaľ nie je nič stiahnuté.")
                                 : running(Work::View) || (!wifiFailed_ && message_.empty()) ? "Načítavam…"
                                                                       : "Tu ešte nie sú žiadne články.";
        text(rowFont_, MUTED, margin_, top, width_ - 2 * margin_, rowH_ * 2, none, ALIGN_CENTER | VALIGN_MIDDLE);
    }
    footer(page_, pages, false);
}

const Gray* Ui::thumb(const std::string& url) {
    if (url.empty() || noThumb_.count(url)) return nullptr;
    const auto known = thumbs_.find(url);
    if (known != thumbs_.end()) return &known->second;
    std::string data;
    if (!readFile(store_.imagePath(url), data)) return nullptr;
    Gray g;
    if (!decodeGray(data, (rowH_ - margin_) * 3 / 2, rowH_ - margin_, g)) {
        noThumb_.insert(url);
        return nullptr;
    }
    if (thumbs_.size() > 60) thumbs_.clear();
    return &(thumbs_[url] = g);
}

void Ui::row(const Item& item, int y) {
    const int h = rowH_ - margin_, w = h * 3 / 2, small = height_ / 42, line = height_ / 32;
    int x = margin_;
    if (!item.image.empty()) {
        if (const Gray* g = thumb(item.image)) drawGray(*g, x + (w - g->w) / 2, y + margin_ / 2 + (h - g->h) / 2);
        else DrawRect(x, y + margin_ / 2, w, h, FAINT);
        x += w + margin_ * 2 / 3;
    }
    const int room = width_ - x - margin_;
    const Measure measure = [this](const std::string& s, Face) { return textWidth(rowFont_, s); };
    const bool kicker = !item.kicker.empty();
    const auto title = wrap(item.title, room, kicker ? 2 : 3, Face::Regular, measure);
    int at = y + (rowH_ - (kicker + 1) * small - static_cast<int>(title.size()) * line) / 2;
    if (kicker) {
        text(subFont_, MUTED, x, at, room, small, item.kicker, ALIGN_LEFT | VALIGN_MIDDLE | DOTS);
        at += small;
    }
    for (const std::string& s : title) {
        text(rowFont_, BLACK, x, at, room + margin_, line, s, ALIGN_LEFT | VALIGN_MIDDLE);
        at += line;
    }
    std::time_t time = item.time;
    Article a;
    const bool here = store_.has(item.id);
    if (here && !time && store_.load(item.id, a)) time = a.item.time;
    const std::string day = dayText(time, std::time(nullptr));
    const int icons = small * 5 / 2;
    text(subFont_, MUTED, x, at, room - icons, small, item.author + (item.author.empty() || day.empty() ? "" : " · ") + day, ALIGN_LEFT | VALIGN_MIDDLE | DOTS);
    if (here) drawIcon(Icon::Check, width_ - margin_ - small, at, small);
    if (here && store_.kept(item.id)) drawIcon(Icon::Star, width_ - margin_ - 2 * small - small / 3, at, small);
    DrawLine(margin_, y + rowH_ - 1, width_ - margin_, y + rowH_ - 1, FAINT);
}

void Ui::footer(int page, int pages, bool update) {
    const int y = height_ - footerH_, s = footerH_ / 2, w = footerH_ * 2;
    FillArea(0, y, width_, footerH_, WHITE);
    FillArea(0, y, width_, 2, BLACK);
    if (page > 0) drawIcon(Icon::Back, margin_, y + (footerH_ - s) / 2, s);
    if (page + 1 < pages) drawIcon(Icon::Next, width_ - margin_ - s, y + (footerH_ - s) / 2, s);
    const std::string number = std::to_string(page + 1) + " / " + std::to_string(pages);
    const bool two = !message_.empty();
    text(subFont_, BLACK, w, y + 2, width_ - 2 * w, two ? footerH_ / 2 : footerH_, number, ALIGN_CENTER | VALIGN_MIDDLE);
    if (two) text(subFont_, BLACK, footerH_, y + footerH_ / 2, width_ - 2 * footerH_, footerH_ / 2 - 2, message_, ALIGN_CENTER | VALIGN_MIDDLE | DOTS);
    if (update) {
        PartialUpdate(0, y, width_, footerH_);
        return;
    }
    spots_.push_back({0, y, w, footerH_, [this] { turn(-1); }});
    spots_.push_back({width_ - w, y, w, footerH_, [this] { turn(1); }});
    spots_.push_back({w, y, width_ - 2 * w, footerH_, [this] {
        if (running(Work::Download)) download();  // stops it
    }});
}

void Ui::message(const std::string& s) {
    message_ = s;
    if (screen_ != Screen::List && screen_ != Screen::Saved) return;
    const int count = static_cast<int>(shown().size()) + (screen_ == Screen::List && lists_[static_cast<size_t>(section_)].more);
    footer(page_, std::max(1, (count + perPage_ - 1) / perPage_), true);
}

void Ui::menu() {
    header("Ponuka", true);
    const struct {
        std::string title, sub;
        std::function<void()> action;
    } all[] = {
        {"Obnoviť zoznam", sections()[static_cast<size_t>(section_)].name, [this] {
             go(Screen::List);
             later([this] { refresh(true); });
         }},
        {"Veľkosť písma v článkoch", std::to_string(store_.fontSize() + 1) + " z " + std::to_string(FONT_STEPS), [this] {
             store_.setFontSize((store_.fontSize() + 1) % FONT_STEPS);
             draw(false);
         }},
        {"Podporiť Postoj", "Články píšu ľudia, ktorí žijú z darov čitateľov", [this] { go(Screen::Support); }},
        {"Zavrieť", "", [] { CloseApp(); }},
    };
    int y = headerH_;
    const int h = height_ / 10;
    for (const auto& r : all) {
        const bool two = !r.sub.empty();
        text(rowFont_, BLACK, margin_, y + (two ? h / 8 : 0), width_ - 2 * margin_, two ? h / 2 : h, r.title, ALIGN_LEFT | VALIGN_MIDDLE);
        if (two) text(subFont_, MUTED, margin_, y + h / 2, width_ - 2 * margin_, h * 3 / 8, r.sub, ALIGN_LEFT | VALIGN_MIDDLE | DOTS);
        DrawLine(margin_, y + h - 1, width_ - margin_, y + h - 1, FAINT);
        spots_.push_back({0, y, width_, h, r.action});
        y += h;
    }
    text(subFont_, MUTED, margin_, height_ - footerH_ * 2, width_ - 2 * margin_, footerH_ * 2,
         std::string("Neoficiálna čítačka denníka Postoj, verzia ") + PJ_VERSION + ". Články bez hviezdičky sa zmažú po " + std::to_string(KEEP_DAYS) + " dňoch.",
         ALIGN_CENTER | VALIGN_MIDDLE);
}

void Ui::support() {
    header("Podporiť Postoj", true);
    text(rowFont_, BLACK, margin_, headerH_ + margin_, width_ - 2 * margin_, height_ / 8,
         "Ak ti články dávajú zmysel, podpor redakciu. Namier na kód fotoaparát mobilu.", ALIGN_LEFT);
    drawQr(SUPPORT_URL, margin_, headerH_ + height_ / 6, width_ - 2 * margin_, height_ / 2);
    text(subFont_, MUTED, margin_, headerH_ + height_ * 2 / 3 + margin_, width_ - 2 * margin_, footerH_, SUPPORT_URL, ALIGN_CENTER | VALIGN_MIDDLE);
}

void Ui::articlePage() {
    const Article& a = reader_.article();
    header("", true);
    const bool kept = store_.kept(a.item.id);
    if (a.locked) {
        const Measure measure = [this](const std::string& s, Face) { return textWidth(titleFont_, s); };
        int y = headerH_ + margin_;
        for (const std::string& s : wrap(a.item.title, width_ - 2 * margin_, 4, Face::Regular, measure)) {
            text(titleFont_, BLACK, margin_, y, width_ - margin_, height_ / 20, s, ALIGN_LEFT | VALIGN_MIDDLE);
            y += height_ / 20;
        }
        text(rowFont_, BLACK, margin_, y + margin_, width_ - 2 * margin_, height_ / 10,
             "Tento článok je dostupný len na webe Postoja. Otvoríš ho mobilom cez tento kód.", ALIGN_LEFT);
        const int top = y + margin_ + height_ / 10;
        drawQr("https://www.postoj.sk/" + std::to_string(a.item.id) + "/clanok", margin_, top, width_ - 2 * margin_, height_ - top - margin_);
        return;
    }
    button(0, kept ? Icon::Star : Icon::StarEmpty, [this] { star(); });
    const int w = headerH_ * 5 / 4;
    const struct {
        const char* name;
        int step;
    } sizes[] = {{"A+", 1}, {"A−", -1}};
    for (int i = 0; i < 2; ++i) {
        const int x = width_ - (i + 2) * w, step = sizes[i].step, next = store_.fontSize() + step;
        const bool can = next >= 0 && next < FONT_STEPS;
        text(titleFont_, can ? BLACK : FAINT, x, 0, w, headerH_ - 3, sizes[i].name, ALIGN_CENTER | VALIGN_MIDDLE);
        spots_.push_back({x, 0, w, headerH_, [this, can, step] {
            if (can) changeFont(step);
        }});
    }
    reader_.draw();
    const int foot = footerH_ / 2;
    text(subFont_, MUTED, 0, height_ - foot, width_, foot, std::to_string(reader_.page() + 1) + " / " + std::to_string(reader_.pages()) + (notice_.empty() ? "" : " · " + notice_), ALIGN_CENTER | VALIGN_MIDDLE);
    spots_.push_back({0, headerH_, width_ / 3, height_ - headerH_, [this] { turn(-1); }});
    spots_.push_back({width_ / 3, headerH_, width_ - width_ / 3, height_ - headerH_, [this] { turn(1); }});
}

// --- actions --------------------------------------------------------------------------------

void Ui::go(Screen s) {
    if (screen_ == Screen::List) listPage_ = page_;
    if (screen_ == s || s != Screen::List) page_ = 0;
    if (s == Screen::List) page_ = listPage_;
    if (s == Screen::Saved) saved_ = store_.all(starsOnly_);
    stop(Work::View);
    if (!running(Work::Download)) message_.clear();
    screen_ = s;
    showResult();
    draw();
    if (s == Screen::List && !lists_[static_cast<size_t>(section_)].fresh && (!wifiFailed_ || (QueryNetwork() & NET_CONNECTED))) later([this] { refresh(false); });
    else if (s == Screen::List || s == Screen::Saved) thumbs();
}

void Ui::back() {
    if (screen_ == Screen::List) return CloseApp();
    if (screen_ == Screen::Article) {
        reader_.leave();
        const int page = page_;
        const Screen to = from_;
        go(to);
        if (to == Screen::Saved && page != page_) {
            page_ = page;
            draw();
        }
        return;
    }
    go(screen_ == Screen::Support ? Screen::Menu : Screen::List);
}

void Ui::choose(int section) {
    section_ = section;
    listPage_ = page_ = 0;
    go(Screen::List);
}

void Ui::refresh(bool ask) {
    if (screen_ != Screen::List) return;
    if (!online(ask)) {
        message_ = explain(Outcome::Offline);
        return draw(false);
    }
    message("Obnovujem…");
    const int section = section_;
    auto items = std::make_shared<std::vector<Item>>();
    auto outcome = std::make_shared<Outcome>(Outcome::Ok);
    start(Work::View, [=](Job&, const Get& get) { *outcome = fetchSection(get, section, 1, *items); }, [=] {
        message_ = explain(*outcome);
        if (*outcome == Outcome::Ok) {
            List& l = lists_[static_cast<size_t>(section)];
            l.items = *items;
            l.pages = 1;
            l.fresh = true;
            l.more = sections()[static_cast<size_t>(section)].pages;
            if (!store_.saveList(section, *items)) appLog("list %d not written", section);
        }
        appLog("section %d: %d items, outcome %d", section, static_cast<int>(items->size()), static_cast<int>(*outcome));
        draw(false);
        thumbs();
    });
}

void Ui::loadMore() {
    message("Načítavam ďalšie…");
    later([this] {
        if (screen_ != Screen::List) return;
        if (!online(true)) return message(explain(Outcome::Offline));
        const int section = section_, page = lists_[static_cast<size_t>(section)].pages + 1;
        auto items = std::make_shared<std::vector<Item>>();
        auto outcome = std::make_shared<Outcome>(Outcome::Ok);
        start(Work::View, [=](Job&, const Get& get) { *outcome = fetchSection(get, section, page, *items); }, [=] {
            List& l = lists_[static_cast<size_t>(section)];
            message_ = explain(*outcome);
            if (*outcome == Outcome::Ok) {
                std::set<int> known;
                for (const Item& i : l.items) known.insert(i.id);
                const size_t before = l.items.size();
                for (const Item& i : *items)
                    if (known.insert(i.id).second) l.items.push_back(i);
                l.pages = page;
                l.more = l.items.size() > before;
                page_ = static_cast<int>(before) / perPage_;
            }
            draw();
            thumbs();
        });
    });
}

void Ui::thumbs() {
    std::vector<std::string> wanted;
    const std::vector<Item> items = shown();
    for (size_t i = static_cast<size_t>(page_ * perPage_); i < std::min(items.size(), static_cast<size_t>((page_ + 1) * perPage_)); ++i) {
        const std::string& url = items[i].image;
        if (!url.empty() && !noThumb_.count(url) && !fileExistsOnDisk(store_.imagePath(url))) wanted.push_back(url);
    }
    stop(Work::Thumbs);
    if (wanted.empty() || !(QueryNetwork() & NET_CONNECTED)) return;
    auto bad = std::make_shared<std::vector<std::string>>();
    start(Work::Thumbs, [=](Job& j, const Get& get) {
        for (const std::string& url : wanted) {
            std::string err;
            if (!fetchImage(get, store_, url, err) && err.compare(0, 4, "HTTP") == 0) bad->push_back(url);
            if (j.cancel) return;
        }
    }, [=] {
        noThumb_.insert(bad->begin(), bad->end());
        if (screen_ == Screen::List || screen_ == Screen::Saved) draw(false);
    });
}

void Ui::openItem(const Item& item) {
    Article a;
    if (store_.load(item.id, a)) return show(a);
    message("Otváram článok…");
    const Screen from = screen_;
    later([=] {
        if (screen_ != from) return;
        if (!online(true)) return message("Bez pripojenia sa tento článok nedá otvoriť.");
        auto article = std::make_shared<Article>();
        auto outcome = std::make_shared<Outcome>(Outcome::Ok);
        start(Work::View, [=](Job&, const Get& get) { *outcome = fetchArticle(get, store_, item, std::time(nullptr), *article); }, [=] {
            message_.clear();
            if (*outcome == Outcome::Ok || *outcome == Outcome::Partial || *outcome == Outcome::Full) return show(*article, *outcome);
            appLog("article %d: outcome %d", item.id, static_cast<int>(*outcome));
            message(*outcome == Outcome::Offline ? "Bez pripojenia sa tento článok nedá otvoriť." : explain(*outcome));
        });
    });
}

void Ui::openReader(const Article& a, Outcome o) {
    notice_ = o == Outcome::Partial ? "Wi-Fi vypadla, chýbajú obrázky" : o == Outcome::Full ? explain(o) : "";
    measure();
    const int top = headerH_ + margin_ / 2;
    reader_.open(a, margin_, top, width_ - 2 * margin_, height_ - top - footerH_ / 2);
}

// Only a whole stored article gets a star; one without some pictures is fetched again first.
void Ui::star() {
    const Item item = reader_.article().item;
    if (store_.has(item.id)) {
        if (!store_.keep(item.id, !store_.kept(item.id))) notice_ = "Hviezdička sa nedá uložiť";
        return draw(false);
    }
    notice_ = "Sťahujem celý článok…";
    draw(false);
    later([=] {
        const auto here = [=] { return screen_ == Screen::Article && reader_.article().item.id == item.id; };
        if (!here()) return;
        const std::string failed = "Bez obrázkov sa hviezdička nedá dať";
        if (!online(true)) {
            notice_ = failed;
            return draw(false);
        }
        auto article = std::make_shared<Article>();
        auto outcome = std::make_shared<Outcome>(Outcome::Ok);
        start(Work::View, [=](Job&, const Get& get) { *outcome = fetchArticle(get, store_, item, std::time(nullptr), *article); }, [=] {
            if (!here()) return;
            if (*outcome == Outcome::Ok) {
                store_.keep(item.id, true);
                reader_.leave();
                openReader(*article, Outcome::Ok);
            } else {
                notice_ = *outcome == Outcome::Full ? explain(Outcome::Full) : failed;
            }
            draw(false);
        });
    });
}

// The result of a download waits here when something else than a list is on the screen.
void Ui::showResult() {
    if (result_.empty() || (screen_ != Screen::List && screen_ != Screen::Saved)) return;
    message_ = result_;
    result_.clear();
}

void Ui::show(const Article& a, Outcome o) {
    stop(Work::View);
    stop(Work::Thumbs);
    from_ = screen_;
    if (screen_ == Screen::List) listPage_ = page_;
    screen_ = Screen::Article;
    turns_ = 0;
    openReader(a, o);
    draw();
}

void Ui::download() {
    if (running(Work::Download)) {
        stop(Work::Download);
        return message("Sťahovanie je zrušené.");
    }
    message("Pripravujem sťahovanie…");
    later([this] {
        if (screen_ != Screen::List || running(Work::Download)) return;
        if (!online(true)) return message(explain(Outcome::Offline));
        const std::vector<Item> items = shown();
        auto outcome = std::make_shared<Outcome>(Outcome::Ok);
        auto count = std::make_shared<int>(0);
        start(Work::Download, [=](Job& j, const Get& get) {
            *outcome = fetchMany(get, store_, items, std::time(nullptr), j.status, [&j] {
                if (!j.cancel) usleep(PAUSE_US);
            });
            *count = j.status.done;
        }, [=] {
            appLog("download: %d articles, outcome %d", *count, static_cast<int>(*outcome));
            const std::string number = std::to_string(*count);
            result_ = *outcome == Outcome::Ok ? (*count ? "Hotovo, nové články v čítačke: " + number : "Všetky tieto články už v čítačke sú.")
                       : *outcome == Outcome::Offline ? "Wi-Fi vypadla. Stiahnuté články: " + number
                                                      : "Niektoré články sa nepodarilo stiahnuť. Stiahnuté: " + number;
            message_.clear();
            showResult();
            if (screen_ == Screen::Saved) saved_ = store_.all(starsOnly_);
            if (screen_ == Screen::List || screen_ == Screen::Saved) draw(false);
        });
    });
}

void Ui::changeFont(int step) {
    reader_.setFont(store_.fontSize() + step);
    draw();
}

void Ui::turn(int step) {
    if (screen_ == Screen::Article) {
        if (reader_.article().locked || !reader_.turn(step)) return;
        return draw(++turns_ % FULL_EVERY == 0);
    }
    if (screen_ != Screen::List && screen_ != Screen::Saved) return;
    const int count = static_cast<int>(shown().size()) + (screen_ == Screen::List && lists_[static_cast<size_t>(section_)].more);
    if (page_ + step < 0 || (page_ + step) * perPage_ >= count) return;
    page_ += step;
    draw();
    thumbs();
}

void Ui::tap(int x, int y) {
    for (const Spot& s : spots_) {
        if (x < s.x || x >= s.x + s.w || y < s.y || y >= s.y + s.h) continue;
        const auto action = s.action;  // a copy: it may draw and so replace spots_
        return action();
    }
}

void Ui::key(int code) {
    switch (code) {
        case IV_KEY_BACK: return back();
        case IV_KEY_HOME: return CloseApp();
        case IV_KEY_MENU: return screen_ == Screen::List ? go(Screen::Menu) : back();
        case IV_KEY_PREV:
        case IV_KEY_PREV2:
        case IV_KEY_LEFT: return turn(-1);
        case IV_KEY_NEXT:
        case IV_KEY_NEXT2:
        case IV_KEY_RIGHT: return turn(1);
        default: return;
    }
}

}  // namespace pj

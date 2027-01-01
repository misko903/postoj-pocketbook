#include "store.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <set>

#include "fsutil.h"

namespace pj {

namespace {

const char* const KEPT = "/kept";
const char* const PLACES = "/places";
const std::string VERSION = "postoj1";

// Every value is written as its length, a colon and the bytes, so that it may contain anything.
struct Writer {
    std::string out;
    void text(const std::string& s) { out += std::to_string(s.size()) + ":" + s; }
    void number(long long n) { text(std::to_string(n)); }
    void item(const Item& i) {
        number(i.id);
        for (const std::string* s : {&i.url, &i.kicker, &i.title, &i.author, &i.image}) text(*s);
        number(i.time);
    }
};

struct Reader {
    const std::string& in;
    size_t pos = 0;
    bool ok = true;
    explicit Reader(const std::string& s) : in(s) {}
    std::string text() {
        size_t n = 0, i = pos;
        for (; i < in.size() && in[i] >= '0' && in[i] <= '9' && n < 100000000; ++i) n = n * 10 + static_cast<size_t>(in[i] - '0');
        ok = ok && i > pos && i < in.size() && in[i] == ':' && n <= in.size() - i - 1;
        if (!ok) return "";
        pos = i + 1 + n;
        return in.substr(i + 1, n);
    }
    long long number() { return std::atoll(text().c_str()); }
    Item item() {
        Item i;
        i.id = static_cast<int>(number());
        for (std::string* s : {&i.url, &i.kicker, &i.title, &i.author, &i.image}) *s = text();
        i.time = static_cast<std::time_t>(number());
        return i;
    }
};

using Lock = std::lock_guard<std::recursive_mutex>;

}  // namespace

Store::Store(std::string root) : root_(std::move(root)) {
    for (const char* dir : {"/articles", "/images", "/lists"}) makeDirs(root_ + dir);
}

bool Store::save(const Article& a, std::time_t now) {
    Writer w;
    w.text(VERSION);
    w.number(now);
    w.item(a.item);
    w.text(a.lead);
    w.number(a.locked);
    w.number(static_cast<long long>(a.blocks.size()));
    for (const Block& b : a.blocks) {
        w.number(static_cast<int>(b.kind));
        w.text(b.image);
        w.number(static_cast<long long>(b.runs.size()));
        for (const Run& r : b.runs) {
            w.number(r.bold + 2 * r.italic);
            w.text(r.text);
        }
    }
    w.text("end");
    Lock lock(mutex_);
    return writeFileAtomic(articlePath(a.item.id), w.out);
}

bool Store::read(int id, Article& out, std::time_t& saved) const {
    std::string data;
    {
        Lock lock(mutex_);
        if (!readFile(articlePath(id), data)) return false;
    }
    Reader r(data);
    if (r.text() != VERSION) return false;
    saved = static_cast<std::time_t>(r.number());
    Article a;
    a.item = r.item();
    a.lead = r.text();
    a.locked = r.number() != 0;
    for (long long n = r.number(); r.ok && n > 0; --n) {
        Block b;
        const long long kind = r.number();
        if (kind < 0 || kind > static_cast<int>(Kind::Note)) return false;
        b.kind = static_cast<Kind>(kind);
        b.image = r.text();
        for (long long k = r.number(); r.ok && k > 0; --k) {
            const long long style = r.number();
            b.runs.push_back({r.text(), (style & 1) != 0, (style & 2) != 0});
        }
        a.blocks.push_back(b);
    }
    if (r.text() != "end" || !r.ok || a.item.id != id) return false;
    out = a;
    return true;
}

bool Store::load(int id, Article& out) const {
    std::time_t saved;
    return read(id, out, saved);
}

bool Store::has(int id) const { return fileExistsOnDisk(articlePath(id)); }

std::string Store::imagePath(const std::string& url) const {
    unsigned long long h = 1469598103934665603ULL;  // FNV-1a
    for (const char c : url) h = (h ^ static_cast<unsigned char>(c)) * 1099511628211ULL;
    char name[20];
    std::snprintf(name, sizeof name, "%08lx%08lx", static_cast<unsigned long>(h >> 32), static_cast<unsigned long>(h & 0xffffffffu));
    return root_ + "/images/" + name;
}

std::vector<Store::Mark> Store::marks(const char* file, bool* whole) const {
    std::string data;
    std::vector<Mark> out;
    if (whole) *whole = true;
    if (!readFile(root_ + file, data)) {
        if (whole) *whole = !fileExistsOnDisk(root_ + file);
        return out;
    }
    Reader r(data);
    while (r.pos < data.size()) {
        Mark m;
        m.id = static_cast<int>(r.number());
        m.a = static_cast<int>(r.number());
        m.b = static_cast<int>(r.number());
        if (!r.ok) {
            if (whole) *whole = false;
            break;
        }
        out.push_back(m);
    }
    return out;
}

bool Store::mark(const char* file, int id, int a, int b, bool on) {
    Lock lock(mutex_);
    Writer w;
    for (const Mark& m : marks(file))
        if (m.id != id) w.number(m.id), w.number(m.a), w.number(m.b);
    if (on) w.number(id), w.number(a), w.number(b);
    return writeFileAtomic(root_ + file, w.out);
}

bool Store::keep(int id, bool on) { return mark(KEPT, id, 0, 0, on); }

bool Store::kept(int id) const {
    Lock lock(mutex_);
    for (const Mark& m : marks(KEPT))
        if (m.id == id) return true;
    return false;
}

void Store::setPlace(int id, int block, int offset) { mark(PLACES, id, block, offset, true); }

bool Store::place(int id, int& block, int& offset) const {
    Lock lock(mutex_);
    for (const Mark& m : marks(PLACES))
        if (m.id == id) {
            block = m.a;
            offset = m.b;
            return true;
        }
    return false;
}

std::vector<Item> Store::all(bool keptOnly) const {
    std::set<int> stars;
    {
        Lock lock(mutex_);
        for (const Mark& m : marks(KEPT)) stars.insert(m.id);
    }
    std::vector<Item> out;
    for (const std::string& name : listFiles(root_ + "/articles")) {
        const int id = std::atoi(name.c_str());
        Article a;
        if (std::to_string(id) == name && (!keptOnly || stars.count(id)) && load(id, a)) out.push_back(a.item);
    }
    return mergeNewest(out, {});
}

bool Store::saveList(int section, const std::vector<Item>& items) {
    if (items.empty()) return false;
    Writer w;
    for (const Item& i : items) w.item(i);
    Lock lock(mutex_);
    return writeFileAtomic(root_ + "/lists/" + std::to_string(section), w.out);
}

std::vector<Item> Store::list(int section) const {
    std::vector<Item> out;
    std::string data;
    {
        Lock lock(mutex_);
        if (!readFile(root_ + "/lists/" + std::to_string(section), data)) return out;
    }
    Reader r(data);
    while (r.pos < data.size()) {
        const Item i = r.item();
        if (!r.ok) break;
        out.push_back(i);
    }
    return out;
}

int Store::cleanUp(std::time_t now) {
    Lock lock(mutex_);
    std::set<int> stars;
    bool whole;
    for (const Mark& m : marks(KEPT, &whole)) stars.insert(m.id);
    if (!whole) return 0;  // nobody knows what has a star
    std::set<std::string> needed;
    int removed = 0;
    for (const std::string& name : listFiles(root_ + "/articles")) {
        const int id = std::atoi(name.c_str());
        Article a;
        std::time_t saved = 0;
        const bool good = std::to_string(id) == name && read(id, a, saved);
        if (!good && stars.count(id)) {
            whole = false;
            continue;
        }
        if (!good || (!stars.count(id) && now - saved > KEEP_DAYS * 86400)) {
            removeFile(root_ + "/articles/" + name);
            removed += good;
            mark(PLACES, id, 0, 0, false);
            continue;
        }
        needed.insert(imagePath(a.item.image));
        for (const Block& b : a.blocks)
            if (b.kind == Kind::Image) needed.insert(imagePath(b.image));
    }
    for (size_t s = 0; s < sections().size(); ++s)
        for (const Item& i : list(static_cast<int>(s))) needed.insert(imagePath(i.image));
    if (!whole) return removed;  // the pictures may belong to the damaged article
    for (const std::string& name : listFiles(root_ + "/images"))
        if (!needed.count(root_ + "/images/" + name)) removeFile(root_ + "/images/" + name);
    return removed;
}

int Store::fontSize() const {
    std::string s;
    return readFile(root_ + "/font", s) ? std::max(0, std::min(FONT_STEPS - 1, std::atoi(s.c_str()))) : FONT_STEPS / 2;
}

void Store::setFontSize(int step) { writeFileAtomic(root_ + "/font", std::to_string(std::max(0, std::min(FONT_STEPS - 1, step)))); }

}  // namespace pj

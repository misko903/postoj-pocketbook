#include "fetch.h"

#include "fsutil.h"
#include "image.h"

namespace pj {

namespace {
Outcome failure(const std::string& err) {
    return err == "cancelled" ? Outcome::Cancelled : err.compare(0, 4, "HTTP") == 0 ? Outcome::Refused : Outcome::Offline;
}
}  // namespace

Outcome fetchSection(const Get& get, int section, int page, std::vector<Item>& out) {
    const Section& s = sections()[static_cast<size_t>(section)];
    std::string body, err;
    out.clear();
    Outcome result = Outcome::Ok;
    if (!get(s.url + (page > 1 ? "?page=" + std::to_string(page) : ""), body, err)) result = failure(err);
    else out = s.type == Section::Rss ? parseRss(body) : s.type == Section::News ? parseNews(body) : parseSection(body);
    if (s.type == Section::Rss && result != Outcome::Cancelled) {
        std::string more;
        if (get(CHRISTIAN_RSS, more, err)) out = mergeNewest(out, parseRss(more));
        else if (err == "cancelled") return Outcome::Cancelled;
    }
    if (!out.empty()) return Outcome::Ok;
    return result == Outcome::Ok ? Outcome::Changed : result;
}

bool fetchImage(const Get& get, Store& store, const std::string& url, std::string& err) {
    const std::string path = store.imagePath(url);
    if (fileExistsOnDisk(path)) return true;
    std::string body;
    int w, h;
    if (!get(url, body, err)) return false;
    if (!imageSize(body, w, h)) {
        err = "HTTP: not a picture";
        return false;
    }
    if (writeFileAtomic(path, body)) return true;
    err = "HTTP: not written";
    return false;
}

Outcome fetchArticle(const Get& get, Store& store, const Item& item, std::time_t now, Article& out) {
    std::string body, err;
    if (!get(item.url, body, err)) return failure(err);
    Article a;
    a.item = item;
    if (!parseArticle(body, a)) return Outcome::Changed;
    std::vector<std::string> images;
    if (!a.item.image.empty()) images.push_back(a.item.image);
    for (const Block& b : a.blocks)
        if (b.kind == Kind::Image) images.push_back(b.image);
    bool whole = true;
    for (const std::string& url : images) {
        if (fetchImage(get, store, url, err)) continue;
        const Outcome o = failure(err);
        if (o == Outcome::Cancelled) return o;
        if (o == Outcome::Offline) {  // the others would not come either
            whole = false;
            break;
        }
    }
    out = a;
    if (!whole) return Outcome::Ok;
    return store.save(a, now) ? Outcome::Ok : Outcome::Full;
}

Outcome fetchMany(const Get& get, Store& store, std::vector<Item> items, std::time_t now, Status& status, const std::function<void()>& pause) {
    if (items.size() > MANY) items.resize(MANY);
    std::vector<Item> wanted;
    for (const Item& i : items)
        if (!store.has(i.id)) wanted.push_back(i);
    status.total = static_cast<int>(wanted.size());
    status.done = 0;
    bool first = true;
    const Get slow = [&](const std::string& url, std::string& body, std::string& err) {
        if (!first) pause();
        first = false;
        return get(url, body, err);
    };
    Outcome result = Outcome::Ok;
    for (const Item& i : wanted) {
        Article a;
        Outcome o = fetchArticle(slow, store, i, now, a);
        if (o == Outcome::Ok && !store.has(i.id)) o = Outcome::Offline;
        if (o == Outcome::Ok) ++status.done;
        else result = o;
        if (o == Outcome::Offline || o == Outcome::Cancelled || o == Outcome::Full) break;
    }
    return result;
}

}  // namespace pj

#include "postoj.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>

#include "html.h"

namespace pj {

namespace {

const size_t NONE = std::string::npos;

long long days(int y, int m, int d) {  // since 1970
    y -= m <= 2;
    const long long era = (y >= 0 ? y : y - 399) / 400;
    const int yoe = static_cast<int>(y - era * 400), doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}

std::time_t utc(int y, int m, int d, int h, int min, int s) {
    if (y < 1970 || y > 2100 || m < 1 || m > 12 || d < 1 || d > 31) return 0;
    return static_cast<std::time_t>(days(y, m, d) * 86400 + h * 3600 + min * 60 + s);
}

int zone(const char* s) {  // "+0100", "+01:00", "Z" to seconds
    int h = 0, m = 0;
    char sign = 0;
    if (std::sscanf(s, "%c%2d:%2d", &sign, &h, &m) != 3 && std::sscanf(s, "%c%2d%2d", &sign, &h, &m) != 3) return 0;
    return sign == '-' ? -(h * 3600 + m * 60) : sign == '+' ? h * 3600 + m * 60 : 0;
}

std::time_t rssTime(const std::string& s) {  // Fri, 01 Jan 2027 11:42:52 +0100
    int d, y, h, min, sec;
    char month[4] = "", off[8] = "";
    if (std::sscanf(s.c_str(), "%*[^,], %d %3s %d %d:%d:%d %7s", &d, month, &y, &h, &min, &sec, off) < 6) return 0;
    const char* const names = "JanFebMarAprMayJunJulAugSepOctNovDec";
    const char* at = std::strstr(names, month);
    return at && std::strlen(month) == 3 ? utc(y, static_cast<int>(at - names) / 3 + 1, d, h, min, sec) - zone(off) : 0;
}

std::time_t isoTime(const std::string& s) {  // 2026-12-28T15:36:53+01:00
    int y, m, d, h, min, sec, used = 0;
    if (std::sscanf(s.c_str(), "%d-%d-%dT%d:%d:%d%n", &y, &m, &d, &h, &min, &sec, &used) < 6) return 0;
    return utc(y, m, d, h, min, sec) - zone(s.c_str() + used);
}

std::time_t localTime(const std::string& s) {  // 2027-01-01 13:33:21 in Bratislava
    int y, m, d, h, min, sec;
    if (std::sscanf(s.c_str(), "%d-%d-%d %d:%d:%d", &y, &m, &d, &h, &min, &sec) < 6) return 0;
    const std::time_t t = utc(y, m, d, h, min, sec);
    if (!t) return 0;
    auto lastSunday = [y](int month) {  // 1:00 UTC of it
        const long long last = days(y, month, 31);
        return static_cast<std::time_t>((last - (last + 4) % 7) * 86400 + 3600);
    };
    const std::time_t winter = t - 3600;
    return winter >= lastSunday(3) && winter < lastSunday(10) ? t - 7200 : winter;
}

// The small version of a picture; the original may have megabytes.
std::string smallImage(const std::string& url) {
    const std::string cdn = "https://cdn.postoj.sk/";
    if (url.compare(0, cdn.size(), cdn) != 0) return "";
    const size_t end = url.find('/', cdn.size());
    if (end == NONE || end == cdn.size() || url.find("/conversions/") != NONE) return url;
    for (size_t i = cdn.size(); i < end; ++i)
        if (url[i] < '0' || url[i] > '9') return url;
    return url.substr(0, end) + "/conversions/list.webp";
}

std::string field(const std::string& xml, const std::string& name) {
    const size_t open = xml.find("<" + name + ">"), from = open + name.size() + 2;
    const size_t end = open == NONE ? NONE : xml.find("</" + name + ">", from);
    if (end == NONE) return "";
    std::string s = xml.substr(from, end - from);
    const size_t data = s.find("<![CDATA["), close = s.find("]]>");
    if (data != NONE && close != NONE && close > data) s = s.substr(data + 9, close - data - 9);
    return decodeText(s);
}

// "<span>Kicker</span> Title"
void headline(const std::string& html, Item& item) {
    size_t pos = 0;
    Tag t;
    while (nextTag(html, pos, t)) {
        if (t.close || t.name != "span") continue;
        const size_t end = elementEnd(html, t);
        if (end == NONE) break;
        item.kicker = decodeText(html.substr(t.end, end - t.end));
        item.title = decodeText(html.substr(0, t.begin) + " " + html.substr(end));
        if (item.title.empty()) std::swap(item.title, item.kicker);
        return;
    }
    item.kicker.clear();
    item.title = decodeText(html);
}

void splitTitle(const std::string& s, Item& item) {  // "Kicker / Title"
    const size_t at = s.find(" / ");
    item.kicker = at == NONE ? "" : s.substr(0, at);
    item.title = at == NONE ? s : s.substr(at + 3);
}

// The first link to an article, tag is its <a>.
bool findLink(const std::string& html, size_t pos, Tag& tag) {
    while (nextTag(html, pos, tag))
        if (!tag.close && tag.name == "a" && idOf(attribute(tag, "href"))) return true;
    return false;
}

std::string firstImage(const std::string& html) {
    size_t pos = 0;
    Tag t;
    while (nextTag(html, pos, t))
        if (t.name == "img") return smallImage(attribute(t, "src"));
    return "";
}

// Calls fn with the inside of every element with the class that is whole.
template <class F>
void each(const std::string& html, size_t pos, const char* name, const char* cls, F fn) {
    Tag t;
    while (findClass(html, pos, name, cls, t)) {
        const size_t end = elementEnd(html, t);
        if (end == NONE) return;
        fn(html.substr(t.end, end - t.end));
        pos = end;
    }
}

std::vector<Item> unique(std::vector<Item> items) {
    std::set<int> seen;
    items.erase(std::remove_if(items.begin(), items.end(), [&seen](const Item& i) { return !seen.insert(i.id).second; }), items.end());
    return items;
}

// A text value of the JSON in the page, behind from.
std::string jsonText(const std::string& s, const std::string& key, size_t from) {
    size_t i = s.find("\"" + key + "\"", from);
    if (i == NONE) return "";
    i = s.find_first_not_of(" \t\r\n:", i + key.size() + 2);
    if (i == NONE || s[i] != '"') return "";
    std::string out;
    unsigned high = 0;
    for (++i; i < s.size() && s[i] != '"'; ++i) {
        if (s[i] != '\\' || i + 1 >= s.size()) {
            out += s[i];
            continue;
        }
        const char c = s[++i];
        if (c == 'u' && i + 4 < s.size()) {
            const unsigned code = static_cast<unsigned>(std::strtoul(s.substr(i + 1, 4).c_str(), nullptr, 16));
            i += 4;
            if (code >= 0xd800 && code < 0xdc00) high = code;
            else if (high && code >= 0xdc00 && code < 0xe000) appendUtf8(out, 0x10000 + ((high - 0xd800) << 10) + (code - 0xdc00)), high = 0;
            else appendUtf8(out, code);
        } else {
            out += c == 'n' || c == 't' || c == 'r' ? ' ' : c;
        }
    }
    return i < s.size() ? out : "";
}

bool blank(const std::string& s) {  // also without unbreakable spaces
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == ' ') continue;
        if (s.compare(i, 2, "\u00a0") == 0) ++i;
        else return false;
    }
    return true;
}

// Turns the inside of the article into blocks.
class Body {
public:
    explicit Body(std::vector<Block>& out) : out_(out) {}

    void read(const std::string& html) {
        size_t from = 0, pos = 0;
        Tag t;
        while (true) {
            const bool more = nextTag(html, pos, t);
            const size_t to = more ? t.begin : html.size();
            if (to > from) text(html.substr(from, to - from));
            if (!more) break;
            from = t.end;
            if (!t.close && attribute(t, "id") == "cr0wdfundingToolbox-locked") {  // not a part of the article
                const size_t end = elementEnd(html, t);
                if (end == NONE) break;
                from = pos = end;
                continue;
            }
            tag(t);
        }
        flush();
    }

private:
    void tag(const Tag& t) {
        const std::string& n = t.name;
        const int step = t.close ? -1 : 1;
        if (n == "strong" || n == "b") {
            bold_ = std::max(0, bold_ + step);
        } else if (n == "i" || n == "em") {
            italic_ = std::max(0, italic_ + step);
        } else if (n == "img") {
            flush();
            Block b;
            b.kind = Kind::Image;
            b.image = attribute(t, "src");
            if (b.image.compare(0, 8, "https://") == 0) out_.push_back(b);
        } else if (n == "iframe" || n == "video") {
            flush();
            if (t.close || (!out_.empty() && out_.back().kind == Kind::Note)) return;
            Block b;
            b.kind = Kind::Note;
            b.runs.push_back({"Video je len na webe", false, false});
            out_.push_back(b);
        } else if (n == "td" || n == "th") {
            if (t.close) text(" \u00a0 ");
        } else if (n != "a" && n != "span" && n != "u" && n != "sup" && n != "sub" && n != "small" && n != "mark" && n != "wbr" &&
                   n != "font" && n != "s" && n != "cite" && n != "q" && n != "abbr" && n != "time" && n != "label") {
            flush();  // all the others begin or end a block
            if (n == "blockquote") quote_ = std::max(0, quote_ + step);
            const bool heading = n.size() == 2 && n[0] == 'h' && n[1] >= '1' && n[1] <= '6';
            if (heading) kind_ = t.close ? Kind::Para : Kind::Heading;
            else if (n == "li") kind_ = t.close ? Kind::Para : Kind::Bullet;
            else if (n == "figcaption" || (n == "p" && !t.close && hasClass(t, "image-description"))) kind_ = t.close ? Kind::Para : Kind::Caption;
            else if (n == "p" && t.close && kind_ == Kind::Caption) kind_ = Kind::Para;
        }
    }

    void text(const std::string& html) {
        const std::string raw = decodeEntities(withoutTags(html));
        std::string s;
        for (char c : raw) {
            const bool space = c == ' ' || c == '\n' || c == '\t' || c == '\r';
            if (space && (s.empty() ? ended_ : s.back() == ' ')) continue;
            s += space ? ' ' : c;
        }
        if (s.empty()) return;
        ended_ = s.back() == ' ';
        const bool bold = bold_ > 0, italic = italic_ > 0;
        if (!runs_.empty() && runs_.back().bold == bold && runs_.back().italic == italic) runs_.back().text += s;
        else runs_.push_back({s, bold, italic});
    }

    void flush() {
        while (!runs_.empty() && runs_.back().text.back() == ' ') {
            runs_.back().text.pop_back();
            if (runs_.back().text.empty()) runs_.pop_back();
            else break;
        }
        std::string all;
        for (const Run& r : runs_) all += r.text;
        if (!blank(all)) {
            Block b;
            b.kind = kind_ == Kind::Para && quote_ ? Kind::Quote : kind_;
            b.runs = runs_;
            out_.push_back(b);
        }
        runs_.clear();
        ended_ = true;
    }

    std::vector<Block>& out_;
    std::vector<Run> runs_;
    Kind kind_ = Kind::Para;
    int bold_ = 0, italic_ = 0, quote_ = 0;
    bool ended_ = true;  // with a space, or nothing is there yet
};

}  // namespace

const std::vector<Section>& sections() {
    static const std::vector<Section> all = {
        {"Najnovšie", "https://www.postoj.sk/rss", Section::Rss, false},
        {"Aktuálne", "https://www.postoj.sk/aktualne", Section::News, true},
        {"Politika", "https://www.postoj.sk/politika", Section::List, true},
        {"Komentáre", "https://www.postoj.sk/komentare-nazory", Section::List, true},
        {"Spoločnosť", "https://www.postoj.sk/spolocnost", Section::List, true},
        {"Rodina", "https://www.postoj.sk/rodina", Section::List, true},
        {"Kultúra", "https://www.postoj.sk/kultura", Section::List, true},
        {"Svet kresťanstva", "https://svetkrestanstva.postoj.sk/", Section::List, false},
    };
    return all;
}

int idOf(const std::string& url) {
    for (const char* host : {"https://www.postoj.sk/", "https://svetkrestanstva.postoj.sk/"}) {
        const size_t n = std::strlen(host);
        if (url.compare(0, n, host) != 0) continue;
        size_t i = n;
        int id = 0;
        for (; i < url.size() && i < n + 9 && url[i] >= '0' && url[i] <= '9'; ++i) id = id * 10 + (url[i] - '0');
        return i > n && i < url.size() && url[i] == '/' ? id : 0;
    }
    return 0;
}

std::vector<Item> parseRss(const std::string& xml) {
    std::vector<Item> out;
    for (size_t pos = 0; (pos = xml.find("<item>", pos)) != NONE;) {
        const size_t end = xml.find("</item>", pos);
        if (end == NONE) break;
        const std::string one = xml.substr(pos, end - pos);
        pos = end;
        Item item;
        item.url = field(one, "link");
        item.id = idOf(item.url);
        splitTitle(field(one, "title"), item);
        item.author = field(one, "dc:creator");
        item.time = rssTime(field(one, "pubDate"));
        size_t at = 0;
        Tag t;
        while (nextTag(one, at, t))
            if (t.name == "enclosure" && !t.close) item.image = smallImage(attribute(t, "url"));
        if (item.id && !item.title.empty()) out.push_back(item);
    }
    return unique(out);
}

std::vector<Item> parseSection(const std::string& html) {
    std::vector<Item> out;
    const size_t body = html.find("id=\"content-body\"");
    each(html, body == NONE ? 0 : html.rfind('<', body), "article", "listing-article", [&out](const std::string& one) {
        Item item;
        size_t pos = 0;
        Tag title, link, cover;
        if (!findClass(one, pos, "", "article-title", title) || !findLink(one, title.end, link)) return;
        const size_t end = elementEnd(one, link);
        if (end == NONE) return;
        item.url = attribute(link, "href");
        item.id = idOf(item.url);
        headline(one.substr(link.end, end - link.end), item);
        pos = 0;
        if (findClass(one, pos, "", "listing-article--cover", cover)) {
            const size_t coverEnd = elementEnd(one, cover);
            if (coverEnd != NONE) item.image = firstImage(one.substr(cover.end, coverEnd - cover.end));
        }
        pos = 0;
        Tag t;
        while (nextTag(one, pos, t)) {
            if (t.close || attribute(t, "itemprop") != "name") continue;
            const size_t nameEnd = elementEnd(one, t);
            if (nameEnd == NONE) break;
            item.author += (item.author.empty() ? "" : ", ") + decodeText(one.substr(t.end, nameEnd - t.end));
        }
        if (!item.title.empty()) out.push_back(item);
    });
    return unique(out);
}

std::vector<Item> parseNews(const std::string& html) {
    std::vector<Item> out;
    each(html, 0, "article", "newscast-article", [&out](const std::string& one) {
        Item item;
        size_t pos = 0;
        Tag t, link;
        if (findClass(one, pos, "", "time", t)) item.time = localTime(attribute(t, "data-created-at"));
        pos = 0;
        if (!findClass(one, pos, "", "newscast-article--body", t) || !findLink(one, t.end, link)) return;
        const size_t end = elementEnd(one, link);
        if (end == NONE) return;
        item.url = attribute(link, "href");
        item.id = idOf(item.url);
        item.title = decodeText(one.substr(link.end, end - link.end));
        pos = 0;
        if (findClass(one, pos, "", "newscast-article--cover", t)) item.image = firstImage(one.substr(t.end));
        if (!item.title.empty()) out.push_back(item);
    });
    return unique(out);
}

std::vector<Item> mergeNewest(std::vector<Item> a, const std::vector<Item>& b) {
    a.insert(a.end(), b.begin(), b.end());
    a = unique(a);
    std::stable_sort(a.begin(), a.end(), [](const Item& x, const Item& y) { return x.time > y.time; });
    return a;
}

bool parseArticle(const std::string& html, Article& out) {
    size_t pos = 0;
    Tag content, t;
    if (!findClass(html, pos, "div", "article-detail-content", content)) return false;
    const size_t end = elementEnd(html, content);
    if (end == NONE) return false;

    Item& item = out.item;
    const size_t data = html.find("\"headline\"");
    const std::string json = data == NONE ? "" : html.substr(data, html.find("</script>", data) - data);
    pos = 0;
    bool titled = false;
    while (!titled && nextTag(html, pos, t) && t.begin < content.begin) {
        if (t.close || t.name != "h1") continue;
        const size_t h = elementEnd(html, t);
        if (h == NONE) break;
        headline(html.substr(t.end, h - t.end), item);
        titled = !item.title.empty();
    }
    if (!titled && !json.empty()) splitTitle(decodeEntities(jsonText(json, "headline", 0)), item);
    if (item.title.empty()) return false;
    if (const std::time_t time = isoTime(jsonText(json, "datePublished", 0))) item.time = time;
    const size_t author = json.find("\"author\"");
    if (item.author.empty() && author != NONE) item.author = decodeEntities(jsonText(json, "name", author));
    pos = 0;
    out.lead.clear();
    if (findClass(html, pos, "", "article-detail--caption--perex", t)) {
        const size_t e = elementEnd(html, t);
        if (e != NONE) out.lead = decodeText(html.substr(t.end, e - t.end));
    }

    const std::string body = html.substr(content.end, end - content.end);
    out.blocks.clear();
    Body(out.blocks).read(body);
    out.locked = true;
    for (const Block& b : out.blocks)
        if (b.kind == Kind::Para || b.kind == Kind::Quote || b.kind == Kind::Bullet) out.locked = false;
    pos = 0;
    while (nextTag(body, pos, t)) {  // the web shows something in place of the rest of the article
        if (t.close || attribute(t, "id") != "cr0wdfundingToolbox-locked") continue;
        const size_t e = elementEnd(body, t);
        if (e != NONE && !decodeText(body.substr(t.end, e - t.end)).empty()) out.locked = true;
        break;
    }
    return true;
}

}  // namespace pj

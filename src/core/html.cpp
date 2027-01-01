#include "html.h"

#include <cstdlib>
#include <cstring>

namespace pj {

namespace {

bool isSpace(char c) { return c == ' ' || c == '\n' || c == '\t' || c == '\r' || c == '\f'; }
bool isLetter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
bool isDigit(char c) { return c >= '0' && c <= '9'; }
char lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; }

const struct {
    const char* name;
    unsigned code;
} ENTITIES[] = {
    {"amp", '&'}, {"lt", '<'}, {"gt", '>'}, {"quot", '"'}, {"apos", '\''}, {"nbsp", 0xa0}, {"shy", 0xad},
    {"aacute", 0xe1}, {"Aacute", 0xc1}, {"auml", 0xe4}, {"Auml", 0xc4}, {"eacute", 0xe9}, {"Eacute", 0xc9},
    {"iacute", 0xed}, {"Iacute", 0xcd}, {"oacute", 0xf3}, {"Oacute", 0xd3}, {"ocirc", 0xf4}, {"Ocirc", 0xd4},
    {"uacute", 0xfa}, {"Uacute", 0xda}, {"yacute", 0xfd}, {"Yacute", 0xdd}, {"scaron", 0x161}, {"Scaron", 0x160},
    {"ccaron", 0x10d}, {"Ccaron", 0x10c}, {"zcaron", 0x17e}, {"Zcaron", 0x17d}, {"dcaron", 0x10f}, {"Dcaron", 0x10e},
    {"tcaron", 0x165}, {"Tcaron", 0x164}, {"ncaron", 0x148}, {"Ncaron", 0x147}, {"lcaron", 0x13e}, {"Lcaron", 0x13d},
    {"ecaron", 0x11b}, {"rcaron", 0x159}, {"Rcaron", 0x158}, {"uring", 0x16f}, {"lacute", 0x13a}, {"racute", 0x155},
    {"ouml", 0xf6}, {"Ouml", 0xd6}, {"uuml", 0xfc}, {"Uuml", 0xdc}, {"euml", 0xeb}, {"szlig", 0xdf}, {"agrave", 0xe0},
    {"egrave", 0xe8}, {"Egrave", 0xc8}, {"ecirc", 0xea}, {"acirc", 0xe2}, {"icirc", 0xee}, {"ucirc", 0xfb}, {"ugrave", 0xf9},
    {"ograve", 0xf2}, {"igrave", 0xec}, {"iuml", 0xef}, {"ccedil", 0xe7}, {"Ccedil", 0xc7}, {"ntilde", 0xf1}, {"atilde", 0xe3},
    {"otilde", 0xf5}, {"aring", 0xe5}, {"Aring", 0xc5}, {"aelig", 0xe6}, {"oslash", 0xf8}, {"Oslash", 0xd8}, {"oelig", 0x153},
    {"lstrok", 0x142}, {"Lstrok", 0x141}, {"bdquo", 0x201e}, {"ldquo", 0x201c}, {"rdquo", 0x201d}, {"lsquo", 0x2018},
    {"rsquo", 0x2019}, {"sbquo", 0x201a}, {"laquo", 0xab}, {"raquo", 0xbb}, {"lsaquo", 0x2039}, {"rsaquo", 0x203a},
    {"ndash", 0x2013}, {"mdash", 0x2014}, {"hellip", 0x2026}, {"bull", 0x2022}, {"middot", 0xb7}, {"deg", 0xb0},
    {"euro", 0x20ac}, {"pound", 0xa3}, {"cent", 0xa2}, {"sect", 0xa7}, {"copy", 0xa9}, {"reg", 0xae}, {"trade", 0x2122},
    {"times", 0xd7}, {"divide", 0xf7}, {"plusmn", 0xb1}, {"minus", 0x2212}, {"frac12", 0xbd}, {"frac14", 0xbc},
    {"frac34", 0xbe}, {"sup2", 0xb2}, {"sup3", 0xb3}, {"permil", 0x2030}, {"acute", 0xb4}, {"dagger", 0x2020}, {"rarr", 0x2192},
    {"larr", 0x2190}, {"ensp", 0x20}, {"emsp", 0x20}, {"thinsp", 0xa0}, {"micro", 0xb5}, {"alpha", 0x3b1}, {"beta", 0x3b2},
    {"pi", 0x3c0}, {"omega", 0x3c9}, {"zwnj", 0x200c}, {"zwj", 0x200d},
};

bool single(const std::string& name) {
    for (const char* n : {"br", "img", "hr", "input", "meta", "link", "source", "wbr", "col", "area", "base", "embed", "track"})
        if (name == n) return true;
    return false;
}

// Where "</name" begins at pos or behind it, letters of any size.
size_t closing(const std::string& s, size_t pos, const std::string& name) {
    for (; (pos = s.find("</", pos)) != std::string::npos; pos += 2) {
        size_t i = 0;
        while (i < name.size() && pos + 2 + i < s.size() && lower(s[pos + 2 + i]) == name[i]) ++i;
        if (i == name.size()) return pos;
    }
    return std::string::npos;
}

}  // namespace

void appendUtf8(std::string& out, unsigned long c) {
    if (!c || c > 0x10ffff || (c >= 0xd800 && c < 0xe000)) c = 0xfffd;
    if (c < 0x80) {
        out += static_cast<char>(c);
    } else if (c < 0x800) {
        out += static_cast<char>(0xc0 | (c >> 6));
        out += static_cast<char>(0x80 | (c & 63));
    } else if (c < 0x10000) {
        out += static_cast<char>(0xe0 | (c >> 12));
        out += static_cast<char>(0x80 | ((c >> 6) & 63));
        out += static_cast<char>(0x80 | (c & 63));
    } else {
        out += static_cast<char>(0xf0 | (c >> 18));
        out += static_cast<char>(0x80 | ((c >> 12) & 63));
        out += static_cast<char>(0x80 | ((c >> 6) & 63));
        out += static_cast<char>(0x80 | (c & 63));
    }
}

namespace {

enum class Read { Ok, NotTag, Torn };

// The tag that begins right at pos.
Read readTag(const std::string& s, size_t pos, Tag& tag) {
    size_t i = pos + 1;
    const bool close = i < s.size() && s[i] == '/';
    if (close) ++i;
    if (i >= s.size() || !isLetter(s[i])) return Read::NotTag;
    std::string name;
    for (; i < s.size() && (isLetter(s[i]) || isDigit(s[i]) || s[i] == '-' || s[i] == ':'); ++i) name += lower(s[i]);
    const size_t from = i;
    for (char quote = 0; i < s.size() && (quote || s[i] != '>'); ++i) {
        if (quote) quote = s[i] == quote ? 0 : quote;
        else if ((s[i] == '"' || s[i] == '\'') && s[i - 1] == '=') quote = s[i];
    }
    if (i >= s.size()) return Read::Torn;
    tag.name = name;
    tag.close = close;
    tag.begin = pos;
    tag.end = i + 1;
    tag.attributes = s.substr(from, i - from);
    tag.single = single(name);
    return Read::Ok;
}

bool isRaw(const Tag& t) {
    return !t.close && (t.name == "script" || t.name == "style" || t.name == "svg" || t.name == "noscript");
}

// Behind the element with something else than text in it; npos when it does not end.
size_t behindRaw(const std::string& s, const Tag& t) {
    const size_t at = closing(s, t.end, t.name), end = at == std::string::npos ? at : s.find('>', at);
    return end == std::string::npos ? end : end + 1;
}

// Behind the comment or "<!DOCTYPE ...>" at pos, pos when there is none.
size_t behindComment(const std::string& s, size_t pos) {
    if (s.compare(pos, 2, "<!") != 0) return pos;
    const bool comment = s.compare(pos, 4, "<!--") == 0;
    const size_t end = s.find(comment ? "-->" : ">", pos + 2);
    return end == std::string::npos ? end : end + (comment ? 3 : 1);
}

}  // namespace

bool nextTag(const std::string& s, size_t& pos, Tag& tag) {
    while (pos < s.size() && (pos = s.find('<', pos)) != std::string::npos) {
        const size_t behind = behindComment(s, pos);
        if (behind != pos) {
            pos = behind;
            continue;
        }
        const Read r = readTag(s, pos, tag);
        if (r == Read::Torn) break;
        if (r == Read::NotTag) {
            ++pos;
            continue;
        }
        pos = isRaw(tag) ? behindRaw(s, tag) : tag.end;
        if (!isRaw(tag)) return true;
    }
    pos = s.size();
    return false;
}

std::string attribute(const Tag& tag, const std::string& name) {
    const std::string& a = tag.attributes;
    size_t i = 0;
    while (i < a.size()) {
        while (i < a.size() && (isSpace(a[i]) || a[i] == '/')) ++i;
        std::string key, value;
        while (i < a.size() && !isSpace(a[i]) && a[i] != '=') key += lower(a[i++]);
        while (i < a.size() && isSpace(a[i])) ++i;
        if (i < a.size() && a[i] == '=') {
            ++i;
            while (i < a.size() && isSpace(a[i])) ++i;
            if (i < a.size() && (a[i] == '"' || a[i] == '\'')) {
                const char quote = a[i++];
                while (i < a.size() && a[i] != quote) value += a[i++];
                ++i;
            } else {
                while (i < a.size() && !isSpace(a[i])) value += a[i++];
            }
        } else if (key.empty()) {
            ++i;
        }
        if (key == name) return decodeEntities(value);
    }
    return "";
}

bool hasClass(const Tag& tag, const std::string& name) {
    return (" " + attribute(tag, "class") + " ").find(" " + name + " ") != std::string::npos;
}

bool findClass(const std::string& html, size_t& pos, const std::string& name, const std::string& cls, Tag& tag) {
    while (nextTag(html, pos, tag))
        if (!tag.close && (name.empty() || tag.name == name) && hasClass(tag, cls)) return true;
    return false;
}

size_t elementEnd(const std::string& html, const Tag& tag) {
    size_t pos = tag.end;
    int depth = 1;
    Tag t;
    while (nextTag(html, pos, t)) {
        if (t.name != tag.name || t.single) continue;
        depth += t.close ? -1 : 1;
        if (!depth) return t.begin;
    }
    return std::string::npos;
}

std::string decodeEntities(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        const size_t end = s[i] == '&' ? s.find(';', i) : std::string::npos;
        if (end == std::string::npos || end - i > 10 || end == i + 1) {
            out += s[i];
            continue;
        }
        const std::string name = s.substr(i + 1, end - i - 1);
        bool known = false;
        if (name[0] == '#' && name.size() > 1) {
            const bool hex = name[1] == 'x' || name[1] == 'X';
            char* rest = nullptr;
            const unsigned long code = std::strtoul(name.c_str() + (hex ? 2 : 1), &rest, hex ? 16 : 10);
            known = rest && !*rest;
            if (known) appendUtf8(out, code);
        } else {
            for (const auto& e : ENTITIES)
                if (name == e.name) {
                    appendUtf8(out, e.code);
                    known = true;
                    break;
                }
        }
        if (known) i = end;
        else out += s[i];
    }
    return out;
}

std::string withoutTags(const std::string& html) {
    std::string raw;
    Tag t;
    for (size_t i = 0; i < html.size();) {  // npos ends it, too
        if (html[i] != '<') {
            raw += html[i++];
            continue;
        }
        const size_t behind = behindComment(html, i);
        if (behind != i) {
            i = behind;
            continue;
        }
        const Read r = readTag(html, i, t);
        if (r == Read::Torn) break;
        if (r == Read::NotTag) {
            raw += html[i++];
            continue;
        }
        if (t.name == "br" || t.name == "p") raw += ' ';
        i = isRaw(t) ? behindRaw(html, t) : t.end;
    }
    return raw;
}

std::string decodeText(const std::string& html) {
    const std::string raw = decodeEntities(withoutTags(html));
    std::string out;
    bool space = false;
    for (char c : raw) {
        if (isSpace(c)) {
            space = !out.empty();
            continue;
        }
        if (space) out += ' ';
        space = false;
        out += c;
    }
    return out;
}

}  // namespace pj

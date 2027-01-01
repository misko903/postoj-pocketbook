#include "layout.h"

#include <algorithm>

#include "image.h"

namespace pj {

namespace {

const std::string HARD_SPACE = "\u00a0";

using Word = std::vector<std::pair<std::string, Face>>;  // parts in different faces without a space between them
struct Line {
    std::vector<Piece> pieces;  // y is not set yet
    int word;                   // the first one in it
};

std::string softened(const std::string& s) {  // fonts may lack the hard space and the soft hyphen
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s.compare(i, 2, HARD_SPACE) == 0) out += ' ', ++i;
        else if (s.compare(i, 2, "\u00ad") == 0) ++i;
        else out += s[i];
    }
    return out;
}

size_t letterEnd(const std::string& s, size_t i) {
    for (++i; i < s.size() && (s[i] & 0xc0) == 0x80;) ++i;
    return i;
}

// "v", "s", "a"... belong to the next word.
bool sticks(const Word& w) {
    if (w.size() != 1 || w[0].first.size() != 1) return false;
    return std::string("vszkouaiVSZKOUAI").find(w[0].first[0]) != std::string::npos;
}

std::vector<Word> words(const std::vector<std::pair<std::string, Face>>& runs) {
    std::vector<Word> out;
    bool open = false;  // the last word may go on
    for (const auto& run : runs) {
        std::string part;
        auto end = [&] {
            if (part.empty()) return;
            if (!open) out.emplace_back();
            out.back().push_back({part, run.second});
            part.clear();
            open = true;
        };
        for (char c : run.first) {
            if (c == ' ' || c == '\n' || c == '\t') {
                end();
                open = false;
            } else {
                part += c;
            }
        }
        end();
    }
    return out;
}

class Breaker {
public:
    Breaker(int width, const Measure& measure) : width_(width), measure_(measure) {}

    std::vector<Line> lines(const std::vector<Word>& all) {
        for (size_t i = 0; i < all.size();) {
            size_t next = i + 1;
            while (next < all.size() && next - i < 4 && sticks(all[next - 1])) ++next;
            int w = 0;
            for (size_t k = i; k < next; ++k) w += wordWidth(all[k]) + (k > i ? space(all[k][0].second) : 0);
            const int before = line_.pieces.empty() ? 0 : space(all[i][0].second);
            if (!line_.pieces.empty() && x_ + before + w > width_) newLine();
            for (size_t k = i; k < next; ++k) {
                if (line_.pieces.empty()) line_.word = static_cast<int>(k);
                add(all[k]);
            }
            i = next;
        }
        newLine();
        return out_;
    }

private:
    int space(Face f) { return measure_("a a", f) - measure_("aa", f); }
    int wordWidth(const Word& w) {
        int sum = 0;
        for (const auto& part : w) sum += measure_(softened(part.first), part.second);
        return sum;
    }
    void newLine() {
        if (!line_.pieces.empty()) out_.push_back(line_);
        line_.pieces.clear();
        x_ = 0;
    }
    void add(const Word& w) {
        bool spaced = !line_.pieces.empty();
        if (spaced && x_ + space(w[0].second) + wordWidth(w) > width_) {  // words that stick together but are too long
            const int word = line_.word;
            newLine();
            line_.word = word;
            spaced = false;
        }
        for (const auto& part : w) {
            std::string rest = softened(part.first);
            while (!rest.empty()) {
                const int gap = spaced ? space(part.second) : 0;
                size_t fits = rest.size();
                if (x_ + gap + measure_(rest, part.second) > width_) {  // longer than the whole line
                    fits = 0;
                    for (size_t e = letterEnd(rest, 0); e <= rest.size() && x_ + gap + measure_(rest.substr(0, e), part.second) <= width_;
                         e = letterEnd(rest, e)) {
                        fits = e;
                        if (e == rest.size()) break;
                    }
                    if (!fits && x_ > 0) {
                        const int word = line_.word;
                        newLine();
                        line_.word = word;
                        spaced = false;
                        continue;
                    }
                    if (!fits) fits = letterEnd(rest, 0);
                }
                put(rest.substr(0, fits), part.second, spaced);
                spaced = false;
                rest.erase(0, fits);
            }
        }
    }
    void put(const std::string& text, Face face, bool spaced) {
        if (!line_.pieces.empty() && line_.pieces.back().face == face) {  // one text is drawn better than many
            Piece& p = line_.pieces.back();
            p.text += (spaced ? " " : "") + text;
            x_ += (spaced ? space(face) : 0) + measure_(text, face);  // the same words come often, measure may remember them
            p.w = x_ - p.x;
        } else {
            Piece p;
            p.x = x_ + (spaced ? space(face) : 0);
            p.face = face;
            p.text = text;
            p.w = measure_(text, face);
            x_ = p.x + p.w;
            line_.pieces.push_back(p);
        }
    }

    const int width_;
    const Measure& measure_;
    std::vector<Line> out_;
    Line line_{{}, 0};
    int x_ = 0;
};

class Pages {
public:
    Pages(const Metrics& m, const Measure& measure) : m_(m), measure_(measure) { pages_.emplace_back(); }

    // below: the room that must be left under the block on the same page
    void text(const std::vector<std::pair<std::string, Face>>& runs, int lineH, int gap, int indent, int block, int below, const std::string& sign = "") {
        const auto lines = Breaker(m_.width - indent, measure_).lines(words(runs));
        if (lines.empty()) return;
        space(gap);
        const int all = static_cast<int>(lines.size()) * lineH;
        if (below && y_ > 0 && y_ + all + below > m_.height) newPage(block, 0);
        for (size_t i = 0; i < lines.size(); ++i) {
            if (y_ > 0 && y_ + lineH > m_.height) newPage(block, lines[i].word);
            if (!i && !sign.empty()) {
                Piece p;
                p.y = y_, p.h = lineH, p.text = sign, p.w = measure_(sign, Face::Regular);
                pages_.back().pieces.push_back(p);
            }
            for (Piece p : lines[i].pieces) {
                p.x += indent, p.y = y_, p.h = lineH;
                pages_.back().pieces.push_back(p);
            }
            y_ += lineH;
        }
    }

    void image(const std::string& url, int w, int h, int block) {
        space(m_.gap);
        Piece p;
        fitSize(w, h, m_.width, m_.height * 7 / 10, p.w, p.h);  // leaves room for the caption
        if (y_ > 0 && y_ + p.h > m_.height) {
            const int room = m_.height - y_ - m_.gap / 4 - 2 * m_.smallLine;  // with a caption of two lines
            if (room >= m_.height * 2 / 5) fitSize(w, h, m_.width, room, p.w, p.h);  // rather smaller than an empty half of the page
            else newPage(block, 0);
        }
        p.x = (m_.width - p.w) / 2;
        p.y = y_;
        p.image = url;
        pages_.back().pieces.push_back(p);
        y_ += p.h;
    }

    std::vector<Page> take() {
        if (pages_.size() > 1 && pages_.back().pieces.empty()) pages_.pop_back();
        return std::move(pages_);
    }

private:
    void space(int gap) {
        if (y_ > 0) y_ += gap;
    }
    void newPage(int block, int offset) {
        pages_.emplace_back();
        pages_.back().block = block;
        pages_.back().offset = offset;
        y_ = 0;
    }
    const Metrics& m_;
    const Measure& measure_;
    std::vector<Page> pages_;
    int y_ = 0;
};

}  // namespace

std::vector<Page> paginate(const Article& a, const std::string& byline, const Metrics& m, const Measure& measure, const ImageSize& size) {
    Pages out(m, measure);
    out.text({{a.item.kicker, Face::Small}}, m.smallLine, 0, 0, -1, 0);
    out.text({{a.item.title, Face::Heading}}, m.headingLine, m.gap / 4, 0, -1, 0);
    out.text({{byline, Face::Small}}, m.smallLine, m.gap / 2, 0, -1, 0);
    out.text({{a.lead, Face::Bold}}, m.line, m.gap, 0, -1, 0);
    const int indent = m.width / 20;
    for (size_t i = 0; i < a.blocks.size(); ++i) {
        const Block& b = a.blocks[i];
        const int at = static_cast<int>(i);
        if (b.kind == Kind::Image) {
            int w = 0, h = 0;
            if (size(b.image, w, h) && w > 0 && h > 0) out.image(b.image, w, h, at);
            continue;
        }
        const bool small = b.kind == Kind::Caption || b.kind == Kind::Note;
        std::vector<std::pair<std::string, Face>> runs;
        for (const Run& r : b.runs) {
            const Face face = b.kind == Kind::Heading ? Face::Heading
                              : small                 ? Face::Small
                              : r.bold                ? Face::Bold
                              : r.italic || b.kind == Kind::Quote ? Face::Italic
                                                                  : Face::Regular;
            runs.push_back({r.text, face});
        }
        if (b.kind == Kind::Heading) out.text(runs, m.headingLine, m.gap * 3 / 2, 0, at, m.gap + m.line);
        else if (b.kind == Kind::Caption) out.text(runs, m.smallLine, m.gap / 4, 0, at, 0);
        else if (small) out.text(runs, m.smallLine, m.gap, 0, at, 0);
        else out.text(runs, m.line, b.kind == Kind::Bullet ? m.gap / 2 : m.gap, b.kind == Kind::Para ? 0 : indent, at, 0, b.kind == Kind::Bullet ? "•" : "");
    }
    return out.take();
}

int pageOf(const std::vector<Page>& pages, int block, int offset) {
    int at = 0;
    for (size_t i = 0; i < pages.size(); ++i)
        if (pages[i].block < block || (pages[i].block == block && pages[i].offset <= offset)) at = static_cast<int>(i);
    return at;
}

std::vector<std::string> wrap(const std::string& text, int width, int maxLines, Face face, const Measure& measure) {
    std::vector<std::string> out;
    const auto lines = Breaker(width, measure).lines(words({{text, face}}));
    for (const Line& l : lines) out.push_back(l.pieces[0].text);
    if (static_cast<int>(out.size()) <= maxLines) return out;
    out.resize(static_cast<size_t>(maxLines));
    std::string& last = out.back();
    while (!last.empty() && measure(last + "…", face) > width) {
        do last.pop_back();
        while (!last.empty() && (last.back() & 0xc0) == 0x80);
        if (!last.empty() && (last.back() & 0xc0) == 0xc0) last.pop_back();
    }
    while (!last.empty() && last.back() == ' ') last.pop_back();
    last += "…";
    return out;
}

}  // namespace pj

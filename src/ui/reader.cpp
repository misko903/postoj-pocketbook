#include "reader.h"

#include <inkview.h>

#include <ctime>
#include <unordered_map>

#include "draw.h"
#include "fsutil.h"
#include "when.h"

namespace pj {

Reader::~Reader() { closeFonts(); }

void Reader::closeFonts() {
    for (void*& f : fonts_) {
        if (f) CloseFont(static_cast<ifont*>(f));
        f = nullptr;
    }
}

void Reader::open(const Article& a, int x, int y, int w, int h) {
    article_ = a;
    x_ = x, y_ = y, w_ = w, h_ = h;
    pictures_.clear();
    int block = -1, offset = 0;
    store_.place(a.item.id, block, offset);
    build(block, offset);
}

void Reader::build(int block, int offset) {
    static const int SIZES[FONT_STEPS] = {44, 38, 34, 30, 26};  // parts of the height
    const int size = h_ / SIZES[store_.fontSize()];
    closeFonts();
    fonts_[0] = OpenFont(DEFAULTFONT, size, 1);
    fonts_[1] = OpenFont(DEFAULTFONTB, size, 1);
    fonts_[2] = OpenFont(DEFAULTFONTI, size, 1);
    fonts_[3] = OpenFont(DEFAULTFONTB, size * 5 / 4, 1);
    fonts_[4] = OpenFont(DEFAULTFONT, size * 4 / 5, 1);
    Metrics m;
    m.width = w_;
    m.height = h_;
    m.line = size * 7 / 5;
    m.headingLine = size * 8 / 5;
    m.smallLine = size * 6 / 5;
    m.gap = size * 2 / 3;
    std::unordered_map<std::string, int> known[5];
    const Measure measure = [&](const std::string& s, Face f) {
        int& w = known[static_cast<int>(f)].emplace(s, -1).first->second;
        if (w < 0) w = textWidth(font(f), s);
        return w;
    };
    const ImageSize imageSizeOf = [&](const std::string& url, int& w, int& h) {
        std::string data;
        return readFile(store_.imagePath(url), data) && imageSize(data, w, h);
    };
    const std::string day = dayText(article_.item.time, std::time(nullptr));
    const std::string& author = article_.item.author;
    pages_ = paginate(article_, author + (author.empty() || day.empty() ? "" : " · ") + day, m, measure, imageSizeOf);
    page_ = pageOf(pages_, block, offset);
}

void Reader::leave() {
    if (pages_.empty()) return;
    const Page& p = pages_[static_cast<size_t>(page_)];
    store_.setPlace(article_.item.id, p.block, p.offset);
}

bool Reader::turn(int step) {
    if (page_ + step < 0 || page_ + step >= pages()) return false;
    page_ += step;
    return true;
}

void Reader::setFont(int step) {
    const Page p = pages_[static_cast<size_t>(page_)];
    store_.setFontSize(step);
    pictures_.clear();
    build(p.block, p.offset);
}

void Reader::draw() {
    for (const Piece& p : pages_[static_cast<size_t>(page_)].pieces) {
        const int x = x_ + p.x, y = y_ + p.y;
        if (p.image.empty()) {
            SetFont(static_cast<const ifont*>(font(p.face)), p.face == Face::Small ? MUTED : BLACK);
            DrawTextRect(x, y, p.w + w_ / 10, p.h, p.text.c_str(), ALIGN_LEFT | VALIGN_MIDDLE);
            continue;
        }
        Gray& g = pictures_[{p.image, p.w}];
        std::string data;
        if (!g.w && (!readFile(store_.imagePath(p.image), data) || !decodeGray(data, p.w, p.h, g))) {
            DrawRect(x, y, p.w, p.h, FAINT);
            continue;
        }
        drawGray(g, x + (p.w - g.w) / 2, y);
        if (pictures_.size() > 6) pictures_.clear();  // each has up to a megabyte
    }
}

}  // namespace pj

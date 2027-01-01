// Breaks an article into pages.
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "postoj.h"

namespace pj {

enum class Face { Regular, Bold, Italic, Heading, Small };
using Measure = std::function<int(const std::string& text, Face face)>;
using ImageSize = std::function<bool(const std::string& url, int& w, int& h)>;  // false: there is no such picture

struct Metrics {
    int width, height;
    int line, headingLine, smallLine;  // heights
    int gap;                           // between paragraphs
};

struct Piece {  // a part of a line, or a picture
    int x = 0, y = 0;
    Face face = Face::Regular;
    std::string text, image;
    int w = 0, h = 0;  // h: of the line
};

struct Page {
    int block = -1, offset = 0;  // the place in the article where it begins: a block (-1: the heading) and a word in it
    std::vector<Piece> pieces;
};

std::vector<Page> paginate(const Article& a, const std::string& byline, const Metrics& m, const Measure& measure, const ImageSize& size);
int pageOf(const std::vector<Page>& pages, int block, int offset);

// At most maxLines lines, the last one with "…" when something is missing.
std::vector<std::string> wrap(const std::string& text, int width, int maxLines, Face face, const Measure& measure);

}  // namespace pj

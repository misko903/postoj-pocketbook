#include "layout.h"
#include "test.h"

using namespace pj;

namespace {

int chars(const std::string& s) {
    int n = 0;
    for (char c : s) n += (c & 0xc0) != 0x80;
    return n;
}
const Measure TEN = [](const std::string& s, Face) { return 10 * chars(s); };
const ImageSize NO_IMAGES = [](const std::string&, int&, int&) { return false; };
const Metrics M = {300, 200, 20, 30, 15, 10};

Block block(Kind kind, const std::string& text) {
    Block b;
    b.kind = kind;
    if (kind == Kind::Image) b.image = text;
    else b.runs.push_back({text, false, false});
    return b;
}
std::string noSpaces(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s.compare(i, 2, "\u00a0") == 0) ++i;
        else if (s[i] != ' ') out += s[i];
    }
    return out;
}
std::string textOf(const std::vector<Page>& pages) {
    std::string out;
    for (const Page& p : pages)
        for (const Piece& piece : p.pieces) out += piece.text;
    return noSpaces(out);
}
void checkInside(const std::vector<Page>& pages, const Metrics& m) {
    for (const Page& p : pages) {
        CHECK(!p.pieces.empty());
        for (const Piece& piece : p.pieces)
            CHECK(piece.x >= 0 && piece.y >= 0 && piece.x + piece.w <= m.width && piece.y + piece.h <= m.height);
    }
}
Article sample() {
    Article a;
    a.item.kicker = "Nadtitulok";
    a.item.title = "Titulok článku, ktorý je dlhší ako jeden riadok";
    a.lead = "Perex článku.";
    for (int i = 0; i < 12; ++i) {
        std::string text;
        for (int k = 0; k < 25; ++k) text += "slovo" + std::to_string(i * 100 + k) + (k < 24 ? " " : ".");
        a.blocks.push_back(block(i % 5 == 1 ? Kind::Quote : i % 5 == 2 ? Kind::Bullet : Kind::Para, text));
        if (i % 4 == 3) a.blocks.push_back(block(Kind::Heading, "Medzititulok"));
    }
    a.blocks.push_back(block(Kind::Para, "Koniec."));
    return a;
}

}  // namespace

TEST(nothing_is_lost_or_outside) {
    const Article a = sample();
    const auto pages = paginate(a, "Autor", M, TEN, NO_IMAGES);
    checkInside(pages, M);
    std::string want = a.item.kicker + a.item.title + "Autor" + a.lead;
    for (const Block& b : a.blocks) want += (b.kind == Kind::Bullet ? "•" : "") + b.runs[0].text;
    CHECK_EQ(textOf(pages), noSpaces(want));
    CHECK_EQ(pages[0].block, -1);
}

TEST(heading_is_never_the_last_on_a_page) {
    for (int height = 90; height < 300; height += 7) {
        Metrics m = M;
        m.height = height;
        const auto pages = paginate(sample(), "", m, TEN, NO_IMAGES);
        checkInside(pages, m);
        for (const Page& p : pages) CHECK(p.pieces.back().face != Face::Heading || &p == &pages[0]);
    }
}

TEST(long_word_is_divided_between_letters) {
    Article a;
    a.item.title = "T";
    std::string word;
    for (int i = 0; i < 100; ++i) word += "č";
    a.blocks.push_back(block(Kind::Para, word));
    const auto pages = paginate(a, "", M, TEN, NO_IMAGES);
    checkInside(pages, M);
    CHECK_EQ(textOf(pages), "T" + word);
    for (const Page& p : pages)
        for (const Piece& piece : p.pieces) CHECK(piece.text.size() % 2 == 0 || piece.text == "T");
}

TEST(short_prepositions_go_to_the_next_line) {
    Article a;
    a.item.title = "T";
    a.blocks.push_back(block(Kind::Para, "abcdefghijklmnopqrstuvwxyz v Bratislave a v Nitre"));
    const auto pages = paginate(a, "", M, TEN, NO_IMAGES);
    CHECK_EQ(pages[0].pieces[1].text, "abcdefghijklmnopqrstuvwxyz");
    CHECK_EQ(pages[0].pieces[2].text, "v Bratislave a v Nitre");
}

TEST(styles_meet_without_a_space) {
    Article a;
    a.item.title = "T";
    Block b;
    b.runs = {{"tučné", true, false}, {", potom", false, false}, {" šikmé", false, true}};
    a.blocks.push_back(b);
    const auto pages = paginate(a, "", M, TEN, NO_IMAGES);
    const auto& p = pages[0].pieces;
    CHECK_EQ(p.size(), 4u);
    CHECK(p[1].face == Face::Bold && p[2].face == Face::Regular && p[3].face == Face::Italic);
    CHECK_EQ(p[2].text, ", potom");
    CHECK_EQ(p[2].x, 50);
    CHECK_EQ(p[3].x, 130);
}

TEST(pictures_fit_and_unknown_are_left_out) {
    Article a;
    a.item.title = "T";
    a.blocks = {block(Kind::Para, "Text"), block(Kind::Image, "tall"), block(Kind::Image, "none"), block(Kind::Caption, "Popis")};
    const auto pages = paginate(a, "", M, TEN, [](const std::string& url, int& w, int& h) {
        w = 1000, h = 5000;
        return url == "tall";
    });
    checkInside(pages, M);
    int images = 0;
    for (const Page& p : pages)
        for (const Piece& piece : p.pieces) images += !piece.image.empty();
    CHECK_EQ(images, 1);
}

TEST(place_stays_when_the_letters_grow) {
    const Article a = sample();
    const auto small = paginate(a, "", M, TEN, NO_IMAGES);
    Metrics big = M;
    big.line = 33;
    const auto large = paginate(a, "", big, [](const std::string& s, Face) { return 16 * chars(s); }, NO_IMAGES);
    CHECK(large.size() > small.size());
    for (const Page& p : small) {
        const int at = pageOf(large, p.block, p.offset);
        const Page& q = large[static_cast<size_t>(at)];
        CHECK(q.block < p.block || (q.block == p.block && q.offset <= p.offset));
        if (at + 1 < static_cast<int>(large.size())) {
            const Page& next = large[static_cast<size_t>(at) + 1];
            CHECK(next.block > p.block || (next.block == p.block && next.offset > p.offset));
        }
    }
    CHECK_EQ(pageOf(small, -1, 0), 0);
    CHECK_EQ(pageOf(small, 9999, 0), static_cast<int>(small.size()) - 1);
}

TEST(title_is_cut_to_lines) {
    const auto two = wrap("jeden dva tri štyri päť šesť sedem", 100, 2, Face::Regular, TEN);
    CHECK_EQ(two.size(), 2u);
    CHECK_EQ(two[0], "jeden dva");
    CHECK_EQ(two[1], "tri štyri…");
    CHECK_EQ(wrap("krátky", 100, 2, Face::Regular, TEN).size(), 1u);
    CHECK(wrap("", 100, 2, Face::Regular, TEN).empty());
}

TEST(picture_is_made_smaller_rather_than_leaving_half_a_page_empty) {
    Article a;
    a.item.title = "T";  // 30 of 200
    a.blocks = {block(Kind::Para, "Text"), block(Kind::Image, "x"), block(Kind::Caption, "Popis")};
    const auto pages = paginate(a, "", M, TEN, [](const std::string&, int& w, int& h) { return w = 300, h = 140, true; });
    checkInside(pages, M);
    CHECK_EQ(pages.size(), 1u);
}

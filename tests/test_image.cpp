#include "fsutil.h"
#include "image.h"
#include "test.h"

using namespace pj;

TEST(progressive_picture_is_made_smaller) {
    std::string s;
    CHECK(readFile(std::string(TEST_DATA) + "/progressive.jpg", s));
    Gray g;
    CHECK(decodeGray(s, 150, 1000, g));
    CHECK_EQ(g.w, 150);
    CHECK_EQ(g.h, 100);
    CHECK(g.px[50 * 150 + 20] < 20 && g.px[50 * 150 + 130] > 235);
    CHECK(decodeGray(s, 1000, 1000, g));
    CHECK_EQ(g.w, 300);  // never larger
}

TEST(bad_pictures_are_refused) {
    std::string s, huge;
    Gray g;
    CHECK(readFile(std::string(TEST_DATA) + "/progressive.jpg", s) && readFile(std::string(TEST_DATA) + "/huge.jpg", huge));
    CHECK(!decodeGray(s.substr(0, s.size() / 2), 150, 150, g));
    CHECK(!decodeGray(huge, 150, 150, g));
    CHECK(!decodeGray("", 150, 150, g));
    CHECK(!decodeGray("<html>403</html>", 150, 150, g));
}

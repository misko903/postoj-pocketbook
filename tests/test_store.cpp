#include "fsutil.h"
#include "store.h"
#include "test.h"

using namespace pj;

namespace {
const std::time_t NOW = 1800000000, DAY = 86400;

std::string fresh(const std::string& name) {
    const std::string root = "build/t/" + name;
    for (const char* dir : {"", "/articles", "/images", "/lists"})
        for (const std::string& f : listFiles(root + dir)) removeFile(root + dir + "/" + f);
    return root;
}
Article article(int id, const std::string& image = "") {
    Article a;
    a.item.id = id;
    a.item.url = "https://www.postoj.sk/" + std::to_string(id) + "/x";
    a.item.title = "Titulok " + std::to_string(id);
    a.item.time = 1000 + id;
    Block p;
    p.runs.push_back({"text", false, false});
    a.blocks.push_back(p);
    if (!image.empty()) {
        Block b;
        b.kind = Kind::Image;
        b.image = image;
        a.blocks.push_back(b);
    }
    return a;
}
}  // namespace

TEST(article_comes_back_as_it_was) {
    Store s("build/t/back");
    Article a = article(7, "https://cdn.postoj.sk/a b.jpg");
    a.item.kicker = "Nad\ttitulok";
    a.item.author = "";
    a.lead = "Perex\ns riadkom 5:abc";
    a.locked = true;
    a.blocks[0].runs = {{"žltý\n", true, false}, {"", false, true}, {" kôň", true, true}};
    CHECK(s.save(a, NOW));
    Article b;
    CHECK(s.has(7) && !s.has(8) && s.load(7, b));
    CHECK_EQ(b.item.kicker, a.item.kicker);
    CHECK_EQ(b.item.url, a.item.url);
    CHECK_EQ(b.item.time, a.item.time);
    CHECK_EQ(b.lead, a.lead);
    CHECK(b.locked);
    CHECK_EQ(b.blocks.size(), 2u);
    CHECK_EQ(b.blocks[0].runs.size(), 3u);
    CHECK_EQ(b.blocks[0].runs[0].text, "žltý\n");
    CHECK(b.blocks[0].runs[2].bold && b.blocks[0].runs[2].italic && !b.blocks[0].runs[1].bold);
    CHECK(b.blocks[1].kind == Kind::Image);
    CHECK_EQ(b.blocks[1].image, a.blocks[1].image);
}

TEST(damaged_article_is_not_loaded) {
    Store s("build/t/damaged");
    CHECK(s.save(article(7), NOW));
    std::string whole;
    CHECK(readFile("build/t/damaged/articles/7", whole));
    Article b;
    for (size_t n = 0; n < whole.size(); ++n) {
        writeFileAtomic("build/t/damaged/articles/7", whole.substr(0, n));
        CHECK(!s.load(7, b));
    }
    writeFileAtomic("build/t/damaged/articles/7", "99999999999999999999:x");
    CHECK(!s.load(7, b));
    CHECK(s.all(false).empty());
}

TEST(old_articles_go_and_those_with_a_star_stay) {
    Store s(fresh("old"));
    const std::string shared = "https://cdn.postoj.sk/shared.jpg", lone = "https://cdn.postoj.sk/lone.jpg", thumb = "https://cdn.postoj.sk/1/conversions/list.webp";
    s.save(article(1, lone), NOW - 14 * DAY - 1);
    s.save(article(2, shared), NOW - 13 * DAY);
    s.save(article(3), NOW - 100 * DAY);
    s.save(article(4, shared), NOW - 20 * DAY);
    CHECK(s.keep(3, true));
    s.setPlace(1, 5, 6);
    Item listed;
    listed.id = 9, listed.title = "x", listed.image = thumb;
    CHECK(s.saveList(2, {listed}));
    for (const auto& url : {shared, lone, thumb}) writeFileAtomic(s.imagePath(url), "x");
    CHECK_EQ(s.cleanUp(NOW), 2);
    CHECK(!s.has(1) && s.has(2) && s.has(3) && !s.has(4));
    CHECK(fileExistsOnDisk(s.imagePath(shared)) && fileExistsOnDisk(s.imagePath(thumb)) && !fileExistsOnDisk(s.imagePath(lone)));
    int a, b;
    CHECK(!s.place(1, a, b));
}

TEST(clock_set_back_removes_nothing) {
    Store s(fresh("clock"));
    s.save(article(1), NOW);
    CHECK_EQ(s.cleanUp(0), 0);
    CHECK(s.has(1));
}

TEST(stars_and_places) {
    Store s(fresh("stars"));
    s.save(article(1), NOW), s.save(article(2), NOW);
    CHECK(s.keep(1, true) && s.kept(1) && !s.kept(2));
    CHECK_EQ(s.all(false).size(), 2u);
    CHECK_EQ(s.all(false)[0].id, 2);
    CHECK_EQ(s.all(true).size(), 1u);
    CHECK(s.keep(1, false) && !s.kept(1));
    int a = 0, b = 0;
    s.setPlace(2, -1, 3), s.setPlace(2, 4, 50);
    CHECK(s.place(2, a, b));
    CHECK_EQ(a * 100 + b, 450);
}

TEST(empty_list_does_not_replace_the_old_one) {
    Store s(fresh("lists"));
    Item i;
    i.id = 5, i.title = "Päť", i.author = "N. N.", i.time = 77;
    CHECK(s.saveList(3, {i}));
    CHECK(!s.saveList(3, {}));
    const auto l = s.list(3);
    CHECK_EQ(l.size(), 1u);
    CHECK(!l.empty() && l[0].title == "Päť" && l[0].time == 77);
    CHECK(s.list(4).empty());
}

TEST(font_size_is_kept_in_its_limits) {
    Store s(fresh("font"));
    CHECK_EQ(s.fontSize(), 2);
    s.setFontSize(9);
    CHECK_EQ(s.fontSize(), 4);
    s.setFontSize(-1);
    CHECK_EQ(s.fontSize(), 0);
}

TEST(damage_never_removes_what_has_a_star) {
    const std::string root = fresh("damage"), picture = "https://cdn.postoj.sk/p.jpg";
    Store s(root);
    s.save(article(1, picture), NOW - 30 * DAY);
    s.save(article(2), NOW - 30 * DAY);
    s.keep(1, true);
    writeFileAtomic(s.imagePath(picture), "x");
    std::string good;
    readFile(root + "/articles/1", good);
    writeFileAtomic(root + "/articles/1", "damaged");
    CHECK_EQ(s.cleanUp(NOW), 1);
    CHECK(s.has(1) && !s.has(2));
    CHECK(fileExistsOnDisk(s.imagePath(picture)));  // it may belong to the damaged one
    writeFileAtomic(root + "/articles/1", good);
    writeFileAtomic(root + "/kept", "damaged");  // nobody knows what has a star
    CHECK_EQ(s.cleanUp(NOW), 0);
    CHECK(s.has(1));
}

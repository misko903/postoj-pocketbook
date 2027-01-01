#include "fetch.h"
#include "fsutil.h"
#include "test.h"

#include <map>

using namespace pj;

namespace {

std::string data(const std::string& name) {
    std::string s;
    readFile(std::string(TEST_DATA) + "/" + name, s);
    return s;
}

struct Web {
    std::map<std::string, std::string> pages, errors;
    std::vector<std::string> asked;
    size_t breaksAfter = 9999;
    std::string err = "curl 6";
    Get get() {
        return [this](const std::string& url, std::string& body, std::string& e) {
            asked.push_back(url);
            if (asked.size() > breaksAfter) return e = err, false;
            if (errors.count(url)) return e = errors[url], false;
            if (!pages.count(url)) return e = "HTTP 404", false;
            body = pages[url];
            return true;
        };
    }
};

std::string fresh(const std::string& name) {
    const std::string root = "build/t/" + name;
    for (const char* dir : {"", "/articles", "/images", "/lists"})
        for (const std::string& f : listFiles(root + dir)) removeFile(root + dir + "/" + f);
    return root;
}

std::vector<Item> many(int n, Web& web) {
    std::vector<Item> out;
    for (int i = 1; i <= n; ++i) {
        Item item;
        item.id = i;
        item.url = "https://www.postoj.sk/" + std::to_string(i) + "/x";
        item.title = "x";
        web.pages[item.url] = data("short.html");
        out.push_back(item);
    }
    return out;
}

const std::string RSS = "https://www.postoj.sk/rss";

}  // namespace

TEST(newest_come_from_both_webs) {
    Web web;
    web.pages[RSS] = data("rss.xml");
    web.pages[CHRISTIAN_RSS] = "<item><title>Nový</title><link>https://svetkrestanstva.postoj.sk/9/x</link><pubDate>Fri, 01 Jan 2027 12:42:52 +0100</pubDate></item>";
    std::vector<Item> items;
    CHECK(fetchSection(web.get(), 0, 1, items) == Outcome::Ok);
    CHECK_EQ(items.size(), 3u);
    CHECK_EQ(items[0].id, 9);
    Web half = web;
    half.pages.erase(CHRISTIAN_RSS);
    CHECK(fetchSection(half.get(), 0, 1, items) == Outcome::Ok);
    CHECK_EQ(items.size(), 2u);
    half = web;
    half.pages.erase(RSS);  // the other web alone would replace the news
    CHECK(fetchSection(half.get(), 0, 1, items) == Outcome::Refused);
    CHECK(items.empty());
    half.pages[RSS] = "<html>other</html>";
    CHECK(fetchSection(half.get(), 0, 1, items) == Outcome::Changed);
    CHECK(items.empty());
}

TEST(section_says_what_is_wrong) {
    Web web;
    std::vector<Item> items;
    web.pages["https://www.postoj.sk/politika?page=2"] = data("section.html");
    web.pages["https://www.postoj.sk/politika"] = "<html>Nový vzhľad</html>";
    CHECK(fetchSection(web.get(), 2, 2, items) == Outcome::Ok);
    CHECK(fetchSection(web.get(), 2, 1, items) == Outcome::Changed);
    CHECK(fetchSection(web.get(), 3, 1, items) == Outcome::Refused);
    web.breaksAfter = 0;
    CHECK(fetchSection(web.get(), 2, 1, items) == Outcome::Offline);
    web.err = "cancelled";
    CHECK(fetchSection(web.get(), 2, 1, items) == Outcome::Cancelled);
}

TEST(article_comes_without_a_bad_picture) {
    Store store(fresh("fetch1"));
    Web web;
    Item item = many(1, web)[0];
    item.author = "Zo zoznamu";
    web.pages[item.url] = data("article.html");
    Article a;
    CHECK(fetchArticle(web.get(), store, item, 1800000000, a) == Outcome::Ok);
    CHECK(store.has(1));
    CHECK_EQ(a.item.id, 1);
    CHECK_EQ(a.item.author, "Zo zoznamu");
    web.pages["https://cdn.postoj.sk/ckfinder/files/Foto-7.jpg"] = data("progressive.jpg");
    CHECK(fetchArticle(web.get(), store, item, 1800000000, a) == Outcome::Ok);
    CHECK(fileExistsOnDisk(store.imagePath("https://cdn.postoj.sk/ckfinder/files/Foto-7.jpg")));
    web.pages[item.url] = "<html></html>";
    CHECK(fetchArticle(web.get(), store, item, 1800000000, a) == Outcome::Changed);
    CHECK(store.has(1));  // the good one stays
}

TEST(something_else_than_a_picture_is_not_kept) {
    Store store(fresh("fetch2"));
    Web web;
    web.pages["https://cdn.postoj.sk/1/x.jpg"] = "<html>403</html>";
    std::string err;
    CHECK(!fetchImage(web.get(), store, "https://cdn.postoj.sk/1/x.jpg", err));
    CHECK(!fileExistsOnDisk(store.imagePath("https://cdn.postoj.sk/1/x.jpg")));
}

TEST(download_takes_twenty_and_skips_what_is_here) {
    Store store(fresh("fetch3"));
    Web web;
    const auto items = many(25, web);
    Article a;
    fetchArticle(web.get(), store, items[0], 1800000000, a);
    web.asked.clear();
    Status status;
    int pauses = 0;
    CHECK(fetchMany(web.get(), store, items, 1800000000, status, [&] { ++pauses; }) == Outcome::Ok);
    CHECK_EQ(web.asked.size(), 19u);
    CHECK_EQ(pauses, 18);
    CHECK_EQ(status.total.load(), 19);
    CHECK_EQ(status.done.load(), 19);
    CHECK(store.has(20) && !store.has(21));
}

TEST(lost_wifi_leaves_whole_articles) {
    Store store(fresh("fetch4"));
    Web web;
    const auto items = many(5, web);
    web.breaksAfter = 2;
    Status status;
    CHECK(fetchMany(web.get(), store, items, 1800000000, status, [] {}) == Outcome::Offline);
    CHECK(store.has(1) && store.has(2) && !store.has(3));
    CHECK_EQ(web.asked.size(), 3u);  // it does not try the others
}

TEST(lost_wifi_in_pictures_does_not_keep_the_article) {
    Store store(fresh("fetch5"));
    Web web;
    const Item item = many(1, web)[0];
    web.pages[item.url] = data("article.html");
    web.breaksAfter = 1;
    Article a;
    CHECK(fetchArticle(web.get(), store, item, 1800000000, a) == Outcome::Partial);  // can be read now
    CHECK(!store.has(1));                                                       // but is not complete
    Status status;
    web.asked.clear();
    CHECK(fetchMany(web.get(), store, {item}, 1800000000, status, [] {}) == Outcome::Offline);
    CHECK_EQ(status.done.load(), 0);
}

TEST(one_bad_article_does_not_stop_the_others) {
    Store store(fresh("fetch6"));
    Web web;
    const auto items = many(3, web);
    web.pages.erase(items[1].url);
    Status status;
    CHECK(fetchMany(web.get(), store, items, 1800000000, status, [] {}) == Outcome::Refused);
    CHECK(store.has(1) && !store.has(2) && store.has(3));
    CHECK_EQ(status.done.load(), 2);
}

TEST(picture_that_never_comes_does_not_stop_the_download) {
    Store store(fresh("fetch7"));
    Web web;
    const auto items = many(3, web);
    web.pages[items[1].url] = data("article.html");
    web.errors["https://cdn.postoj.sk/ckfinder/files/Foto-7.jpg"] = "curl 23";  // too large, too slow, a dead server
    Status status;
    CHECK(fetchMany(web.get(), store, items, 1800000000, status, [] {}) == Outcome::Ok);
    CHECK(store.has(1) && store.has(2) && store.has(3));
    CHECK_EQ(status.done.load(), 3);
}

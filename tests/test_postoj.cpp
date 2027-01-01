#include "fsutil.h"
#include "html.h"
#include "postoj.h"
#include "test.h"

using namespace pj;

namespace {
std::string data(const char* name) {
    std::string s;
    CHECK(readFile(std::string(TEST_DATA) + "/" + name, s));
    return s;
}
std::string plain(const Block& b) {
    std::string s;
    for (const Run& r : b.runs) s += r.text;
    return s;
}
}  // namespace

TEST(text_is_decoded) {
    CHECK_EQ(decodeText("Kampa&#328; &bdquo;&aacute;&ldquo;&nbsp;x"), "Kampaň „á“\u00a0x");
    CHECK_EQ(decodeText(" a\n  <b>b</b><script>x</script> &#x10d; &lt;c&gt; &amp;amp; &nezname; & "), "a b č <c> &amp; &nezname; &");
    CHECK_EQ(decodeText("&#0;&#99999999;"), "\ufffd\ufffd");
}

TEST(rss_is_read) {
    const auto items = parseRss(data("rss.xml"));
    CHECK_EQ(items.size(), 2u);
    if (items.size() != 2) return;
    CHECK_EQ(items[0].id, 205417);
    CHECK_EQ(items[0].url, "https://www.postoj.sk/205417/vymysleny-titulok");
    CHECK_EQ(items[0].kicker, "Pohľad z Moskvy");
    CHECK_EQ(items[0].title, "Vymyslený titulok & spol.");
    CHECK_EQ(items[0].author, "Jiří Just");
    CHECK_EQ(items[0].time, 1798800172);
    CHECK_EQ(items[0].image, "https://cdn.postoj.sk/263715/conversions/list.webp");  // the small one
    CHECK_EQ(items[1].time, 1798800172);
    CHECK_EQ(items[1].kicker, "");
}

TEST(section_is_read) {
    const auto items = parseSection(data("section.html"));
    CHECK_EQ(items.size(), 2u);
    if (items.size() != 2) return;
    CHECK_EQ(items[0].id, 205417);
    CHECK_EQ(items[0].kicker, "Pohľad z Moskvy");
    CHECK_EQ(items[0].title, "Vymyslený titulok");
    CHECK_EQ(items[0].author, "Jiří Just, Eva Nová");
    CHECK_EQ(items[0].image, "https://cdn.postoj.sk/264219/conversions/list.webp");
    CHECK_EQ(items[1].title, "Druhý");
}

TEST(news_are_read_with_the_time_of_bratislava) {
    const auto items = parseNews(data("newscast.html"));
    CHECK_EQ(items.size(), 2u);
    if (items.size() != 2) return;
    CHECK_EQ(items[0].id, 205423);
    CHECK_EQ(items[0].title, "Vymyslená správa.");
    CHECK_EQ(items[0].time, 1798806801);  // winter, +1
    CHECK_EQ(items[0].image, "https://cdn.postoj.sk/264231/conversions/square.webp");
    CHECK_EQ(items[1].time, 1782905601);  // summer, +2
}

TEST(newest_first_without_pairs) {
    Item a, b, c;
    a.id = 1, a.time = 10, b.id = 2, b.time = 30, c.id = 1, c.time = 10;
    const auto all = mergeNewest({a}, {b, c});
    CHECK_EQ(all.size(), 2u);
    CHECK_EQ(all[0].id, 2);
}

TEST(article_is_read) {
    Article a;
    CHECK(parseArticle(data("article.html"), a));
    CHECK_EQ(a.item.kicker, "Pohľad z Moskvy");
    CHECK_EQ(a.item.title, "Vymyslený titulok");
    CHECK_EQ(a.item.author, "Jiří Just");
    CHECK_EQ(a.item.time, 1798468613);
    CHECK_EQ(a.lead, "Krátky perex.");
    CHECK(!a.locked);
    const std::vector<std::pair<Kind, std::string>> want = {
        {Kind::Para, "Tučný začiatok, potom kurzíva."}, {Kind::Heading, "Otázka?"}, {Kind::Image, ""},
        {Kind::Caption, "Popis. Foto: N. N."}, {Kind::Quote, "Citát."}, {Kind::Bullet, "Prvá"}, {Kind::Bullet, "Druhá"},
        {Kind::Note, "Video je len na webe"}, {Kind::Para, "Riadok"}, {Kind::Para, "druhý <b>"}};
    CHECK_EQ(a.blocks.size(), want.size());
    for (size_t i = 0; i < std::min(want.size(), a.blocks.size()); ++i) {
        CHECK(a.blocks[i].kind == want[i].first);
        CHECK_EQ(plain(a.blocks[i]), want[i].second);
    }
    CHECK_EQ(a.blocks[2].image, "https://cdn.postoj.sk/ckfinder/files/Foto-7.jpg");
    CHECK(a.blocks[0].runs[0].bold);
    CHECK_EQ(a.blocks[0].runs[0].text, "Tučný začiatok");
    CHECK(a.blocks[0].runs[2].italic && !a.blocks[0].runs[1].italic);
}

TEST(short_news_have_the_title_from_the_data) {
    Article a;
    CHECK(parseArticle(data("short.html"), a));
    CHECK_EQ(a.item.title, "Krátka správa");
    CHECK_EQ(a.item.author, "TASR");
    CHECK_EQ(a.blocks.size(), 1u);
}

TEST(locked_article_is_recognized) {
    Article a, b;
    CHECK(parseArticle(data("locked.html"), a));
    CHECK(a.locked);
    std::string s = data("short.html");
    s.replace(s.find("<p>Text spr"), std::string("<p>Text správy.</p>").size(), "");
    CHECK(parseArticle(s, b));
    CHECK(b.locked);
}

TEST(other_pages_and_torn_ones_are_refused) {
    Article a;
    CHECK(!parseArticle("<html></html>", a));
    CHECK(parseRss("<html></html>").empty() && parseSection("<html></html>").empty() && parseNews("").empty());
    const std::string whole = data("article.html"), list = data("section.html"), news = data("newscast.html"), rss = data("rss.xml");
    const size_t end = whole.find("article-detail-footer");
    for (size_t n = 0; n < whole.size(); ++n) {
        Article torn;
        const bool ok = parseArticle(whole.substr(0, n), torn);
        if (n < end - 20) CHECK(!ok);  // never a part as the whole
    }
    for (size_t n = 0; n < list.size(); ++n) parseSection(list.substr(0, n));
    for (size_t n = 0; n < news.size(); ++n) parseNews(news.substr(0, n));
    for (size_t n = 0; n < rss.size(); ++n) parseRss(rss.substr(0, n));
}

TEST(there_are_eight_sections) {
    CHECK_EQ(sections().size(), 8u);
    CHECK_EQ(std::string(sections()[0].name), "Najnovšie");
}

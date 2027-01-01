// What the web of Postoj says: lists of articles and the articles themselves.
#pragma once
#include <ctime>
#include <string>
#include <vector>

namespace pj {

struct Item {
    int id = 0;
    std::string url, kicker, title, author, image;
    std::time_t time = 0;  // 0: the list does not say
};

enum class Kind { Para, Heading, Quote, Bullet, Image, Caption, Note };  // stored by number

struct Run {
    std::string text;
    bool bold = false, italic = false;
};

struct Block {
    Kind kind = Kind::Para;
    std::vector<Run> runs;
    std::string image;  // address
};

struct Article {
    Item item;
    std::string lead;
    std::vector<Block> blocks;
    bool locked = false;  // the web gives only a part of it
};

struct Section {
    enum Type { Rss, List, News };
    const char *name, *url;
    Type type;
    bool pages;  // ?page=2 works
};
const std::vector<Section>& sections();

const char* const CHRISTIAN_RSS = "https://svetkrestanstva.postoj.sk/rss";  // comes into the first section
const char* const SUPPORT_URL = "https://podpora.postoj.sk";

int idOf(const std::string& url);  // 0: not an article of Postoj
std::vector<Item> parseRss(const std::string& xml);
std::vector<Item> parseSection(const std::string& html);
std::vector<Item> parseNews(const std::string& html);
std::vector<Item> mergeNewest(std::vector<Item> a, const std::vector<Item>& b);  // without pairs
// What is known of the item (from a list) stays when the page does not say it. false: not a whole article.
bool parseArticle(const std::string& html, Article& out);

}  // namespace pj

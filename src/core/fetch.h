// Downloads from the web of Postoj into the store.
#pragma once
#include <atomic>
#include <functional>
#include <string>
#include <vector>

#include "postoj.h"
#include "store.h"

namespace pj {

// err: "cancelled", "HTTP 404" or what is wrong with the connection
using Get = std::function<bool(const std::string& url, std::string& body, std::string& err)>;

enum class Outcome {
    Ok,
    Partial,  // the article can be read, but Wi-Fi was lost before all the pictures; it is not stored
    Offline,
    Refused,  // the web answers with an error
    Changed,  // the page does not look as it used to
    Full,     // the storage does not take it
    Cancelled
};

const size_t MANY = 20;  // articles of one download

struct Status {
    std::atomic<int> done{0}, total{0};
};

Outcome fetchSection(const Get& get, int section, int page, std::vector<Item>& out);
// The article with its pictures, a picture that does not come is left out.
Outcome fetchArticle(const Get& get, Store& store, const Item& item, std::time_t now, Article& out);
bool fetchImage(const Get& get, Store& store, const std::string& url, std::string& err);
// The first MANY items, without those in the store; pause is called between the requests.
Outcome fetchMany(const Get& get, Store& store, std::vector<Item> items, std::time_t now, Status& status, const std::function<void()>& pause);

}  // namespace pj

// The articles kept in the reader. All calls may come from any thread.
#pragma once
#include <mutex>
#include <string>
#include <vector>

#include "postoj.h"

namespace pj {

const int KEEP_DAYS = 14;  // articles without a star
const int FONT_STEPS = 5;

class Store {
public:
    explicit Store(std::string root);

    bool save(const Article& a, std::time_t now);
    bool load(int id, Article& out) const;
    bool has(int id) const;
    std::string imagePath(const std::string& url) const;  // where the picture is or would be

    bool keep(int id, bool on);
    bool kept(int id) const;
    std::vector<Item> all(bool keptOnly) const;  // the newest first

    void setPlace(int id, int block, int offset);  // where it was read, see Page in layout.h
    bool place(int id, int& block, int& offset) const;

    bool saveList(int section, const std::vector<Item>& items);  // an empty one is refused
    std::vector<Item> list(int section) const;

    int cleanUp(std::time_t now);  // removes old articles and pictures nobody needs; the number of articles

    int fontSize() const;
    void setFontSize(int step);  // 0 to FONT_STEPS - 1

private:
    struct Mark {
        int id, a, b;
    };
    bool read(int id, Article& out, std::time_t& saved) const;
    std::vector<Mark> marks(const char* file, bool* whole = nullptr) const;  // whole: false when a part cannot be read
    bool mark(const char* file, int id, int a, int b, bool on);
    std::string articlePath(int id) const { return root_ + "/articles/" + std::to_string(id); }

    const std::string root_;
    mutable std::recursive_mutex mutex_;
};

}  // namespace pj

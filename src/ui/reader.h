// The pages of an opened article.
#pragma once
#include <map>
#include <string>
#include <vector>

#include "image.h"
#include "layout.h"
#include "store.h"

namespace pj {

class Reader {
public:
    explicit Reader(Store& store) : store_(store) {}
    ~Reader();
    void open(const Article& a, int x, int y, int w, int h);  // where it was left, into the rectangle
    void leave();                                             // remembers the place
    bool turn(int step);                                      // false: there is no such page
    void setFont(int step);                                   // the same place in other letters
    void draw();                                              // without the update of the screen
    const Article& article() const { return article_; }
    int page() const { return page_; }
    int pages() const { return static_cast<int>(pages_.size()); }

private:
    void build();
    const void* font(Face f) const { return fonts_[static_cast<int>(f)]; }
    void closeFonts();

    Store& store_;
    Article article_;
    int x_ = 0, y_ = 0, w_ = 0, h_ = 0;
    std::vector<Page> pages_;
    int page_ = 0;
    int block_ = -1, offset_ = 0;  // where the last opening or turn came; changes of the letters do not move it
    void* fonts_[5] = {};
    std::map<std::pair<std::string, int>, Gray> pictures_;  // of this article, by the address and the width
};

}  // namespace pj

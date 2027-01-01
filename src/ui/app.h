// The screens. Everything that waits for the network runs in a job with its own thread; its end is handled by a timer.
#pragma once
#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "draw.h"
#include "fetch.h"
#include "image.h"
#include "reader.h"
#include "store.h"

namespace pj {

void appLog(const char* fmt, ...);

class Ui {
public:
    Ui();
    int onEvent(int type, int par1, int par2);
    void poll();  // timer

private:
    enum class Screen { List, Saved, Menu, Support, Article };
    enum class Work { View, Thumbs, Download };  // one of each at a time
    struct Job {
        Work kind = Work::View;
        std::atomic<bool> cancel{false}, done{false};
        std::thread thread;
        std::function<void()> finish;
        Status status;
    };
    struct Spot {
        int x, y, w, h;
        std::function<void()> action;
    };
    struct List {
        std::vector<Item> items;
        int pages = 1;  // of the web that are here
        bool fresh = false, more = false;
    };

    void start(Work kind, std::function<void(Job&, const Get&)> work, std::function<void()> finish);
    void stop(Work kind);
    Job* running(Work kind) const;
    bool online(bool ask);  // may show the window of the firmware, so never right in an event

    void measure();
    void draw(bool full = true);
    void header(const std::string& title, bool back);
    void button(int x, Icon icon, std::function<void()> action);
    void tabs(const std::vector<std::string>& names, int chosen, int y, int columns, std::function<void(int)> action);
    void rows(const std::vector<Item>& items, int top, bool more);
    void row(const Item& item, int y);
    void footer(int page, int pages, bool update);
    void menu();
    void support();
    void articlePage();
    void text(const void* font, int color, int x, int y, int w, int h, const std::string& s, int flags);
    void message(const std::string& s);  // in the foot
    const Gray* thumb(const std::string& url);

    void choose(int section);
    void refresh(bool ask);
    void loadMore();
    void thumbs();
    void openItem(const Item& item);
    void show(const Article& a, Outcome o = Outcome::Ok);
    void openReader(const Article& a, Outcome o);
    void star();
    void showResult();
    void download();
    void go(Screen s);
    void back();
    void turn(int step);
    void tap(int x, int y);
    void key(int code);
    void changeFont(int step);

    std::vector<Item> shown() const;  // the items of the list on the screen
    int listTop() const;

    Store store_;
    Reader reader_;
    Screen screen_ = Screen::List, from_ = Screen::List;
    std::vector<List> lists_;
    int section_ = 0, page_ = 0;  // of the list on the screen
    int listPage_ = 0;            // of the sections while another screen is shown
    std::vector<Item> saved_;
    bool starsOnly_ = false;
    std::string message_;
    std::string result_;  // of a download, until it is shown in a list
    std::string notice_;  // in the foot of the article
    bool wifiFailed_ = false;
    std::vector<Spot> spots_;
    std::vector<std::unique_ptr<Job>> jobs_;
    std::map<std::string, Gray> thumbs_;
    std::set<std::string> noThumb_;
    int width_ = 0, height_ = 0, margin_ = 0, headerH_ = 0, tabH_ = 0, footerH_ = 0, rowH_ = 0, perPage_ = 1;
    void *titleFont_ = nullptr, *rowFont_ = nullptr, *subFont_ = nullptr;
    int turns_ = 0;
};

}  // namespace pj

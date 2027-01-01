// HTTPS GET on top of libcurl.
#pragma once
#include <atomic>
#include <string>

namespace pj {

class Http {
public:
    static void globalInit();  // once from the main thread
    // While *cancel is true every transfer stops with err "cancelled".
    explicit Http(const std::atomic<bool>* cancel) : cancel_(cancel) {}
    // err: "cancelled", "HTTP 404" or the message of curl.
    bool get(const std::string& url, std::string& body, std::string& err);

private:
    const std::atomic<bool>* cancel_;
};

}  // namespace pj

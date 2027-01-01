#include "http.h"

#include <curl/curl.h>
#include <sys/stat.h>

namespace pj {

namespace {

const char* const USER_AGENT = "postoj-reader/" PJ_VERSION;
const long TIMEOUT_S = 20;
const size_t MAX_BODY = 12 * 1024 * 1024;

// Tried one after another when the certificates of the system do not know the server.
const char* const CA_FILES[] = {"/mnt/ext1/applications/postoj/cacert.pem", "/etc/ssl/certs/ca-certificates.crt", "/ebrmain/config/ssl/cacert.pem"};
std::atomic<const char*> caFile{nullptr};  // the one that worked

size_t write(char* data, size_t size, size_t n, void* user) {
    std::string* body = static_cast<std::string*>(user);
    if (body->size() + size * n > MAX_BODY) return 0;
    body->append(data, size * n);
    return size * n;
}

int progress(void* user, curl_off_t, curl_off_t, curl_off_t, curl_off_t) {
    return static_cast<const std::atomic<bool>*>(user)->load() ? 1 : 0;
}

bool caProblem(CURLcode rc) { return rc == CURLE_SSL_CACERT_BADFILE || static_cast<int>(rc) == 60 || rc == CURLE_SSL_CERTPROBLEM; }

}  // namespace

void Http::globalInit() { curl_global_init(CURL_GLOBAL_DEFAULT); }

bool Http::get(const std::string& url, std::string& body, std::string& err) {
    body.clear();
    if (cancel_->load()) {
        err = "cancelled";
        return false;
    }
    CURL* c = curl_easy_init();
    if (!c) {
        err = "curl";
        return false;
    }
    curl_easy_setopt(c, CURLOPT_URL, url.c_str());
    curl_easy_setopt(c, CURLOPT_USERAGENT, USER_AGENT);
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_MAXREDIRS, 5L);
    curl_easy_setopt(c, CURLOPT_PROTOCOLS, static_cast<long>(CURLPROTO_HTTPS));
    curl_easy_setopt(c, CURLOPT_REDIR_PROTOCOLS, static_cast<long>(CURLPROTO_HTTPS));
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, TIMEOUT_S);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, TIMEOUT_S);
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_ACCEPT_ENCODING, "");
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, write);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &body);
    curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, progress);
    curl_easy_setopt(c, CURLOPT_XFERINFODATA, const_cast<std::atomic<bool>*>(cancel_));
    if (caFile) curl_easy_setopt(c, CURLOPT_CAINFO, caFile.load());
    CURLcode rc = curl_easy_perform(c);
    for (const char* file : CA_FILES) {
        struct stat st;
        if (!caProblem(rc) || caFile || stat(file, &st) != 0) continue;
        curl_easy_setopt(c, CURLOPT_CAINFO, file);
        rc = curl_easy_perform(c);  // nothing was received before, the connection was refused
        if (!caProblem(rc)) {
            caFile = file;
            break;
        }
    }
    long code = 0;
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
    curl_easy_cleanup(c);
    if (rc == CURLE_ABORTED_BY_CALLBACK) err = "cancelled";
    else if (rc != CURLE_OK) err = "curl " + std::to_string(static_cast<int>(rc)) + ": " + curl_easy_strerror(rc);
    else if (code != 200) err = "HTTP " + std::to_string(code);
    else return true;
    return false;
}

}  // namespace pj

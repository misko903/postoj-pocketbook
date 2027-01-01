// The rest of InkView that the market needs and the stand-in does not have.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "inkview.h"

namespace {
const char* env(const char* name, const char* fallback) {
    const char* v = std::getenv(name);
    return v ? v : fallback;
}
}  // namespace

// Dark mode of the firmware since 6.8: SIM_DARK=1, or "dark" in the script switches it.
bool simInverted = false;
extern "C" void IvSetAppCapability(int) { simInverted = std::getenv("SIM_DARK") != nullptr; }
extern "C" bool IvGetScreenModeInversion() { return simInverted; }
extern "C" int simNegative(int change) { return simInverted ^= change != 0; }

extern "C" {
bookinfo* GetBookInfo(const char* path) {  // made up; no data for names that begin with "Kniha"
    static bookinfo b;
    static char name[256], author[] = "Lem, Stanis\u0142aw";
    const char* slash = std::strrchr(path, '/');
    std::snprintf(name, sizeof name, "%s", slash ? slash + 1 : path);
    if (char* dot = std::strrchr(name, '.')) *dot = 0;
    b.title = std::strncmp(name, "Kniha", 5) ? name : nullptr;
    b.author = author;
    return &b;
}
static ibitmap* madeUp(const char* path, int w, int h) {  // a gray picture with stripes, its shade comes from the name
    unsigned sum = 0;
    for (const char* c = path; *c; ++c) sum = sum * 31 + static_cast<unsigned char>(*c);
    w = std::min(w, h * 2 / 3);
    ibitmap* b = static_cast<ibitmap*>(std::malloc(sizeof(ibitmap) + static_cast<size_t>(w) * h));
    b->width = b->scanline = static_cast<unsigned short>(w);
    b->height = static_cast<unsigned short>(h);
    b->depth = 8;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            b->data[y * w + x] = static_cast<unsigned char>(y / 12 % 4 == 1 && y < h / 2 && x > w / 6 && x < w * 5 / 6 ? 250 : 90 + sum % 130);
    return b;
}
ibitmap* GetBookCover(const char* path, int w, int h) { return std::strstr(path, "Kniha ") ? nullptr : madeUp(path, w, h); }
ibitmap* LoadJPEG(const char* path, int w, int h, int, int, int) { return madeUp(path, w, h); }
ibitmap* LoadPNGStretch(const char* path, int w, int h, int, int) { return madeUp(path, w, h); }
char* GetDeviceModel() { return const_cast<char*>(env("SIM_MODEL", "PB634")); }
char* GetSoftwareVersion() { return const_cast<char*>(env("SIM_FIRMWARE", "U634.6.10.3425")); }
// SIM_OFFLINE: no Wi-Fi; SIM_LATER: the first connection fails, then the person turns Wi-Fi on in the panel
static bool later = false;
int NetConnect(const char*) {
    later = true;
    return std::getenv("SIM_OFFLINE") || std::getenv("SIM_LATER") ? NET_FAIL : NET_OK;
}
int NetConnectSilent(const char* name) { return NetConnect(name); }
int DrawPanel(const ibitmap*, const char*, const char*, int) { return 0; }
void OpenProgressbar(int, const char* title, const char* text, int, iv_dialoghandler) {
    std::printf("PROGRESS %s: %s\n", title, text);
}
int UpdateProgressbar(const char* text, int percent) {
    std::printf("  %3d %% %s\n", percent, text);
    return 0;
}
void StretchBitmap(int x, int y, int w, int h, const ibitmap* b, int) {
    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i) FillArea(x + i, y + j, 1, 1, b->data[j * b->height / h * b->scanline + i * b->width / w] * 0x010101);
}
void InvertAreaBW(int x, int y, int w, int h) { InvertArea(x, y, w, h); }
void Dialog3(int icon, const char* title, const char* text, const char* b1, const char* b2, const char* b3,
             iv_dialoghandler h) {
    std::printf("third button: %s\n", b3);
    Dialog(icon, title, text, b1, b2, h);
}
void CloseProgressbar() { std::printf("PROGRESS closed\n"); }
void DrawBitmap(int x, int y, const ibitmap* b) {
    for (int j = 0; j < b->height; j++)
        for (int i = 0; i < b->width; i++) {
            const int depth = b->depth & 0xff;
            const unsigned char* row = b->data + j * b->scanline;
            const int v = depth == 8 ? row[i] : depth == 4 ? ((row[i / 2] >> (i % 2 ? 0 : 4)) & 15) * 17 : 128;
            FillArea(x + i, y + j, 1, 1, v * 0x010101);
        }
}
}

extern "C" {
int QueryNetwork() { return std::getenv("SIM_OFFLINE") || (std::getenv("SIM_LATER") && !later) ? 0 : NET_CONNECTED; }
int NewTask(const char* path, const char* const*, const char*, const char*, const ibitmap*, unsigned int) {
    std::printf("LAUNCH %s\n", path);
    return 1;
}
}

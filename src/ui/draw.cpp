#include "draw.h"

#include <dlfcn.h>
#include <inkview.h>

#include <algorithm>
#include <cstdlib>
#include <map>
#include <tuple>

#include "qr.h"

namespace pj {

namespace {

const int SRC = 128;
const unsigned char DATA[][SRC * SRC] = {
#include "icon_data.inc"
};

ibitmap* bitmap(int w, int h) {
    auto* b = static_cast<ibitmap*>(std::malloc(sizeof(ibitmap) + static_cast<size_t>(w) * h));
    if (!b) return nullptr;
    b->width = b->scanline = static_cast<unsigned short>(w);
    b->height = static_cast<unsigned short>(h);
    b->depth = 8;
    return b;
}

}  // namespace

void drawIcon(Icon icon, int x, int y, int size, int background) {
    static std::map<std::tuple<int, int, int>, ibitmap*> cache;
    const int index = static_cast<int>(icon), light = background & 0xff;
    ibitmap*& b = cache[std::make_tuple(index, size, light)];
    if (!b && (b = bitmap(size, size))) {
        for (int j = 0; j < size; ++j)
            for (int i = 0; i < size; ++i) {
                const int y0 = j * SRC / size, y1 = std::max(y0 + 1, (j + 1) * SRC / size);
                const int x0 = i * SRC / size, x1 = std::max(x0 + 1, (i + 1) * SRC / size);
                int sum = 0;
                for (int sy = y0; sy < y1; ++sy)
                    for (int sx = x0; sx < x1; ++sx) sum += DATA[index][sy * SRC + sx];
                b->data[j * size + i] = static_cast<unsigned char>(sum / ((y1 - y0) * (x1 - x0)) * light / 255);
            }
    }
    if (b) DrawBitmap(x, y, b);
}

void drawGray(const Gray& g, int x, int y) {
    ibitmap* b = bitmap(g.w, g.h);
    if (!b) return;
    const bool negative = inverted();
    for (size_t i = 0; i < g.px.size(); ++i) b->data[i] = negative ? static_cast<unsigned char>(255 - g.px[i]) : g.px[i];
    DrawBitmap(x, y, b);
    std::free(b);
}

void drawQr(const std::string& url, int x, int y, int w, int h) {
    QrCode qr;
    if (!makeQr(url, qr)) return;
    const int cells = qr.size + 2 * QR_QUIET, cell = std::max(1, std::min(w, h) / cells), side = cell * cells;
    const int left = x + (w - side) / 2, top = y + (h - side) / 2;
    // always dark on light: many phones do not read an inverted code
    const int light = inverted() ? BLACK : WHITE, dark = inverted() ? WHITE : BLACK;
    FillArea(left, top, side, side, light);
    for (int j = 0; j < qr.size; ++j)
        for (int i = 0; i < qr.size; ++i)
            if (qr.at(i, j)) FillArea(left + (i + QR_QUIET) * cell, top + (j + QR_QUIET) * cell, cell, cell, dark);
}

int textWidth(const void* font, const std::string& text) {
    SetFont(static_cast<const ifont*>(font), BLACK);
    return StringWidth(text.c_str());
}

void followDarkMode() {
    auto allow = reinterpret_cast<void (*)(int)>(dlsym(RTLD_DEFAULT, "IvSetAppCapability"));
    if (allow && dlsym(RTLD_DEFAULT, "IvGetScreenModeInversion")) allow(1 << 0);  // APP_CAPABILITY_SUPPORT_SCREEN_INVERSION
}

bool inverted() {
    static const auto get = reinterpret_cast<bool (*)()>(dlsym(RTLD_DEFAULT, "IvGetScreenModeInversion"));
    return get && get();
}

}  // namespace pj

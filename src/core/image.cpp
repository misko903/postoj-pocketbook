#include "image.h"

#include <algorithm>

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_NO_STDIO
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "stb_image.h"

namespace pj {

namespace {
const stbi_uc* bytes(const std::string& s) { return reinterpret_cast<const stbi_uc*>(s.data()); }
}  // namespace

bool imageSize(const std::string& data, int& w, int& h) {
    int parts = 0;
    return stbi_info_from_memory(bytes(data), static_cast<int>(data.size()), &w, &h, &parts) && w > 0 && h > 0 &&
           static_cast<long long>(w) * h <= MAX_PIXELS;
}

void fitSize(int w, int h, int maxW, int maxH, int& outW, int& outH) {
    outW = w;
    outH = h;
    if (outW > maxW) {
        outH = static_cast<int>(static_cast<long long>(h) * maxW / w);
        outW = maxW;
    }
    if (outH > maxH) {
        outW = static_cast<int>(static_cast<long long>(w) * maxH / h);
        outH = maxH;
    }
    outW = std::max(1, outW);
    outH = std::max(1, outH);
}

bool decodeGray(const std::string& data, int maxW, int maxH, Gray& out) {
    int w, h, parts;
    if (!imageSize(data, w, h)) return false;
    // the end of a torn JPEG would be gray
    if (data.size() > 2 && static_cast<unsigned char>(data[0]) == 0xff && data.rfind("\xff\xd9") == std::string::npos) return false;
    stbi_uc* px = stbi_load_from_memory(bytes(data), static_cast<int>(data.size()), &w, &h, &parts, 1);
    if (!px) return false;
    fitSize(w, h, maxW, maxH, out.w, out.h);
    out.px.assign(static_cast<size_t>(out.w) * out.h, 0);
    // every pixel is the average of those it covers
    for (int y = 0; y < out.h; ++y) {
        const int y0 = static_cast<int>(static_cast<long long>(y) * h / out.h), y1 = std::max(y0 + 1, static_cast<int>((y + 1LL) * h / out.h));
        for (int x = 0; x < out.w; ++x) {
            const int x0 = static_cast<int>(static_cast<long long>(x) * w / out.w), x1 = std::max(x0 + 1, static_cast<int>((x + 1LL) * w / out.w));
            long long sum = 0;
            for (int sy = y0; sy < y1; ++sy)
                for (int sx = x0; sx < x1; ++sx) sum += px[static_cast<size_t>(sy) * w + sx];
            out.px[static_cast<size_t>(y) * out.w + x] = static_cast<unsigned char>(sum / ((y1 - y0) * (x1 - x0)));
        }
    }
    stbi_image_free(px);
    return true;
}

}  // namespace pj

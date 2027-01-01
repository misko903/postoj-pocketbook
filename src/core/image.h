// Pictures of the articles in shades of gray.
#pragma once
#include <string>
#include <vector>

namespace pj {

struct Gray {
    int w = 0, h = 0;
    std::vector<unsigned char> px;
};

const int MAX_PIXELS = 16000000;  // larger ones are left out, the reader has little memory

bool imageSize(const std::string& data, int& w, int& h);  // JPEG or PNG; false also for the too large ones
// The largest size with the same proportions within maxW x maxH, never larger than the picture itself.
void fitSize(int w, int h, int maxW, int maxH, int& outW, int& outH);
bool decodeGray(const std::string& data, int maxW, int maxH, Gray& out);

}  // namespace pj

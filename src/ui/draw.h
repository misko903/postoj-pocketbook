// What all the screens draw with.
#pragma once
#include <string>

#include "image.h"
#include "layout.h"

namespace pj {

enum class Icon { Download, Back, Next, More, Check, StarEmpty, Star, Update };  // as in icon_data.inc

void drawIcon(Icon icon, int x, int y, int size, int background = 0xffffff);
void drawGray(const Gray& g, int x, int y);  // seen as it is also in the dark mode
void drawQr(const std::string& url, int x, int y, int w, int h);  // in the middle
int textWidth(const void* font, const std::string& text);

// Since 6.8 the firmware itself inverts the whole screen in its dark mode, for the programs that allow it.
void followDarkMode();
bool inverted();
const int EVT_INVERTED = 268;  // EVT_SCREEN_INVERSION_MODE_CHANGED, not in the SDK used here

const int MUTED = 0x555555, FAINT = 0xaaaaaa;

}  // namespace pj

#include "when.h"

#include <cstdio>

namespace pj {

std::string dayText(std::time_t t, std::time_t now) {
    if (t <= 0) return "";
    const std::tm a = *std::localtime(&t);
    std::tm day = *std::localtime(&now);
    const bool today = a.tm_year == day.tm_year && a.tm_yday == day.tm_yday;
    day.tm_mday -= 1;
    day.tm_hour = 12;  // a day may have 23 hours
    day.tm_isdst = -1;
    std::mktime(&day);
    const bool yesterday = a.tm_year == day.tm_year && a.tm_yday == day.tm_yday;
    char out[40];
    if (today || yesterday) std::snprintf(out, sizeof out, "%s %d:%02d", today ? "dnes" : "včera", a.tm_hour, a.tm_min);
    else std::snprintf(out, sizeof out, "%d. %d. %d", a.tm_mday, a.tm_mon + 1, a.tm_year + 1900);
    return out;
}

}  // namespace pj

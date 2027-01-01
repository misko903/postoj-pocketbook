#pragma once
#include <ctime>
#include <string>

namespace pj {
// "dnes 10:15", "včera 18:02" or "28. 12. 2026" in the time of the reader; "" for 0.
std::string dayText(std::time_t t, std::time_t now);
}  // namespace pj

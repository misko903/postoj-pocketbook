#include "test.h"
#include "when.h"

using namespace pj;

TEST(days_have_names) {
    std::tm d = {};
    d.tm_year = 127, d.tm_mon = 0, d.tm_mday = 1, d.tm_hour = 10, d.tm_min = 5, d.tm_isdst = -1;
    const std::time_t t = std::mktime(&d);
    CHECK_EQ(dayText(t, t + 3600), "dnes 10:05");
    CHECK_EQ(dayText(t - 86400, t), "včera 10:05");  // over the new year
    CHECK_EQ(dayText(t - 2 * 86400, t), "30. 12. 2026");
    CHECK_EQ(dayText(0, t), "");
}

#include "fsutil.h"
#include "test.h"

using namespace pj;

TEST(atomic_write_replaces) {
    makeDirs("build/t/fs");
    const std::string p = "build/t/fs/file";
    CHECK(writeFileAtomic(p, "a"));
    CHECK(writeFileAtomic(p, "b"));
    std::string s;
    CHECK(readFile(p, s));
    CHECK_EQ(s, "b");
    CHECK(!fileExistsOnDisk(p + ".tmp"));
}

TEST(files_are_listed_without_folders) {
    makeDirs("build/t/list/sub");
    writeFileAtomic("build/t/list/1", "x");
    const auto names = listFiles("build/t/list");
    CHECK_EQ(names.size(), 1u);
    CHECK_EQ(names.empty() ? "" : names[0], "1");
}

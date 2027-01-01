// Only for tools/test.sh on Windows: the POSIX calls of src/core/fsutil.cpp.
#pragma once
#ifdef _WIN32
#include <direct.h>
#include <io.h>
#include <stdio.h>
#include <sys/stat.h>
#define mkdir(path, mode) _mkdir(path)
#define fsync(fd) _commit(fd)
inline int replaceFile(const char* from, const char* to) {
    ::remove(to);
    return ::rename(from, to);
}
namespace std { using ::replaceFile; }
#define rename replaceFile
#endif

// POSIX file helpers for the device.
#pragma once
#include <string>
#include <vector>

namespace pj {

bool readFile(const std::string& path, std::string& out);
// Writes path + ".tmp" and renames it over path.
bool writeFileAtomic(const std::string& path, const std::string& data);
bool fileExistsOnDisk(const std::string& path);
bool removeFile(const std::string& path);
// mkdir -p
bool makeDirs(const std::string& dir);
bool isDir(const std::string& path);
// Names of the files in dir (unsorted), without its folders.
std::vector<std::string> listFiles(const std::string& dir);

}  // namespace pj

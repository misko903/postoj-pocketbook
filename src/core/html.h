// Just enough of HTML to read the pages of Postoj in one pass; std::regex is slow on the reader.
#pragma once
#include <cstddef>
#include <string>

namespace pj {

struct Tag {
    std::string name;  // lower case
    bool close = false, single = false;  // </p>; <br>, <img>
    size_t begin = 0, end = 0;           // of the tag in the text, end is behind '>'
    std::string attributes;
};

// The next tag at pos or behind it, comments and the insides of script, style and svg are skipped. pos moves behind it.
bool nextTag(const std::string& html, size_t& pos, Tag& tag);
std::string attribute(const Tag& tag, const std::string& name);  // decoded
bool hasClass(const Tag& tag, const std::string& name);
// The next opening tag (any name when it is empty) with the class.
bool findClass(const std::string& html, size_t& pos, const std::string& name, const std::string& cls, Tag& tag);
// Where the closing tag of the element opened by tag begins; npos when it is missing.
size_t elementEnd(const std::string& html, const Tag& tag);

std::string decodeEntities(const std::string& s);
std::string withoutTags(const std::string& html);  // also without comments and scripts; not decoded
// Without tags, white space made one space and trimmed; the unbreakable space stays.
std::string decodeText(const std::string& html);
void appendUtf8(std::string& out, unsigned long code);

}  // namespace pj

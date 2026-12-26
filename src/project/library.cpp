#include "project/library.h"

#include <algorithm>

namespace fs = std::filesystem;

std::vector<SavedGroup> listGroups(const fs::path& folder)
{
    std::vector<SavedGroup> groups;
    std::error_code ec;
    for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code ignored;
        if (it->path().extension() == ".json" && it->is_regular_file(ignored))
            groups.push_back({it->path().stem().string(), it->path()});
    }
    std::sort(groups.begin(), groups.end(), [](const SavedGroup& a, const SavedGroup& b) { return a.name < b.name; });
    return groups;
}

fs::path groupFile(const fs::path& folder, const std::string& name)
{
    std::string file = name;
    for (char& c : file)
        if (c == '/' || c == '\\' || static_cast<unsigned char>(c) < 0x20)
            c = '-';
    if (file.starts_with('.'))
        file[0] = '-';  // file ẩn
    // Tên file tối đa 255 byte, chừa chỗ cho đuôi và file tạm; không cắt đôi một chữ UTF-8.
    std::size_t size = std::min<std::size_t>(file.size(), 200);
    while (size < file.size() && size > 0 && (static_cast<unsigned char>(file[size]) & 0xC0) == 0x80)
        --size;
    file.resize(size);
    return folder / (file + ".json");
}

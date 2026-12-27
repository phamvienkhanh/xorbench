#include "core/marks.h"

#include <algorithm>
#include <set>

int markAt(const std::vector<Mark>& marks, std::size_t byte)
{
    int found = -1;
    for (std::size_t i = 0; i < marks.size(); ++i)
        if (byte >= marks[i].begin && byte - marks[i].begin < marks[i].size
            && (found < 0 || marks[i].size < marks[static_cast<std::size_t>(found)].size))
            found = static_cast<int>(i);
    return found;
}

MarkLayout layoutOf(std::vector<Mark> marks, std::size_t total)
{
    if (marks.empty())
        return {"", "Mark some bytes first"};
    std::sort(marks.begin(), marks.end(), [](const Mark& a, const Mark& b) { return a.begin < b.begin; });

    MarkLayout layout;
    std::set<std::string> used;
    int fields = 0;
    const auto add = [&](const std::string& name, const std::string& size) {
        // Trong layout tên không được trùng, và khoảng trắng hai đầu bị bỏ.
        const auto first = name.find_first_not_of(" \t");
        const std::string base = first == std::string::npos ? "mark" : name.substr(first, name.find_last_not_of(" \t") - first + 1);
        std::string unique = base;
        for (int i = 2; !used.insert(unique).second; ++i)
            unique = base + " " + std::to_string(i);
        layout.text += unique + ": " + size + "\n";
        ++fields;
    };
    std::size_t at = 0;
    for (const Mark& mark : marks) {
        if (mark.begin < at)
            return {"", "Two marks overlap"};
        if (mark.begin > total || mark.size > total - mark.begin)
            return {"", "\"" + mark.name + "\" is outside the data"};
        if (mark.begin > at)
            add("gap", std::to_string(mark.begin - at));
        at = mark.begin + mark.size;
        add(mark.name, std::to_string(mark.size));
    }
    if (at < total)
        add("rest", "*");
    if (fields > 16)
        return {"", "Unpack has at most 16 fields, this needs " + std::to_string(fields)};
    return layout;
}

#include "core/node_search.h"

#include <algorithm>
#include <cctype>
#include <sstream>

namespace {

std::string plain(const std::string& text)
{
    std::string out;
    for (const char c : text)
        if (c != '-' && c != '_')
            out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

bool has(const std::string& text, const std::string& word)
{
    return text.find(word) != std::string::npos;
}

}  // namespace

NodeSearch::NodeSearch(const std::vector<NodeType>& types)
{
    for (const NodeType& type : types) {
        Entry entry{type.make(), plain(type.name), plain(type.description + " " + type.group), {}};
        const auto& choices = entry.node->choices();
        for (int i = 0; i < static_cast<int>(choices.size()); ++i)
            for (int k = 0; k < static_cast<int>(choices[static_cast<std::size_t>(i)].options.size()); ++k)
                entry.options.push_back({i, k, choices[static_cast<std::size_t>(i)].options[static_cast<std::size_t>(k)]});
        types_.push_back(std::move(entry));
    }
}

std::string NodeSearch::Hit::optionText() const
{
    std::string text;
    for (const Option& option : options)
        text += (text.empty() ? "" : ", ") + option.name;
    return text;
}

std::optional<NodeSearch::Hit> NodeSearch::find(int type, const std::string& query) const
{
    const Entry& entry = types_[static_cast<std::size_t>(type)];
    Hit hit;
    std::istringstream words(plain(query));
    for (std::string word; words >> word;) {
        if (has(entry.name, word))
            continue;
        hit.byName = false;
        if (word.size() < 2)  // một chữ cái thì gần như lựa chọn nào cũng có
            return std::nullopt;
        // Đúng nguyên tên trước, rồi tới tên bắt đầu bằng từ đó, rồi tới tên có chứa nó.
        const Option* best = nullptr;
        for (const auto rank : {+[](const std::string& name, const std::string& w) { return name == w; },
                                +[](const std::string& name, const std::string& w) { return name.starts_with(w); }, &has})
            for (const Option& option : entry.options)
                if (best == nullptr && rank(plain(option.name), word))
                    best = &option;
        if (best != nullptr)
            hit.options.push_back(*best);
        else if (!has(entry.about, word))
            return std::nullopt;
    }
    return hit;
}

std::vector<int> NodeSearch::matches(const std::string& query) const
{
    std::vector<int> named;
    std::vector<int> others;
    for (int i = 0; i < static_cast<int>(types_.size()); ++i)
        if (const std::optional<Hit> hit = find(i, query))
            (hit->byName ? named : others).push_back(i);
    named.insert(named.end(), others.begin(), others.end());
    return named;
}

void applyOptions(Node& node, const std::vector<NodeSearch::Option>& options)
{
    for (const NodeSearch::Option& option : options)
        node.setChoice(option.choice, option.option);
}

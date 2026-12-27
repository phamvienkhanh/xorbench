#include "core/code_trust.h"

#include <fstream>
#include <mutex>
#include <set>

namespace {

std::mutex mutex;
std::set<std::string> known;
std::filesystem::path savedTo;

}  // namespace

void trustCode(const std::string& key)
{
    const std::scoped_lock lock(mutex);
    if (!known.insert(key).second || savedTo.empty())
        return;
    std::error_code ec;
    std::filesystem::create_directories(savedTo.parent_path(), ec);
    std::ofstream(savedTo, std::ios::app) << key << '\n';  // không ghi được thì lần sau hỏi lại
}

bool codeTrusted(const std::string& key)
{
    const std::scoped_lock lock(mutex);
    return known.contains(key);
}

void keepTrusted(const std::filesystem::path& file)
{
    const std::scoped_lock lock(mutex);
    savedTo = file;
    std::ifstream in(file);
    for (std::string key; std::getline(in, key);)
        known.insert(key);
}

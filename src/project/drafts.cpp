#include "project/drafts.h"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <fstream>
#include <iterator>
#include <utility>

#include <unistd.h>

#include "project/project.h"

namespace fs = std::filesystem;

namespace {

constexpr const char* prefix = "draft-";

// Tên chương trình của một tiến trình, rỗng nếu tiến trình không tồn tại.
std::string programName(const std::string& pid)
{
    std::error_code ec;
    std::string name = fs::read_symlink("/proc/" + pid + "/exe", ec).filename().string();
    const std::string deleted = " (deleted)";  // app được build lại trong lúc đang chạy
    if (name.ends_with(deleted))
        name.resize(name.size() - deleted.size());
    return ec ? "" : name;
}

}  // namespace

fs::path newDraftFile(const fs::path& folder)
{
    const std::string base = prefix + std::to_string(getpid());
    fs::path file = folder / (base + ".json");
    std::error_code ec;
    for (int i = 1; fs::exists(file, ec); ++i)
        file = folder / (base + "-" + std::to_string(i) + ".json");
    return file;
}

// Dòng đầu là đường dẫn, phần còn lại là project.
bool writeDraft(const fs::path& file, const Draft& draft)
{
    std::error_code ec;
    fs::create_directories(file.parent_path(), ec);
    const std::string original = draft.original.string();
    return replaceFile(file, (original.find('\n') == std::string::npos ? original : "") + "\n" + draft.project);
}

std::optional<Draft> readDraft(const fs::path& file)
{
    std::ifstream in(file, std::ios::binary);
    std::string original;
    if (!std::getline(in, original))
        return std::nullopt;
    std::string project{std::istreambuf_iterator<char>(in), {}};
    return Draft{original, std::move(project)};
}

std::vector<LeftDraft> leftDrafts(const fs::path& folder)
{
    const std::string self = std::to_string(getpid());
    const std::string program = programName(self);
    std::vector<std::pair<fs::file_time_type, fs::path>> found;
    std::error_code ec;
    for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string name = it->path().filename().string();
        if (!name.starts_with(prefix) || it->path().extension() != ".json")
            continue;
        const std::string rest = name.substr(std::string(prefix).size());
        const std::string pid = rest.substr(0, rest.find_first_not_of("0123456789"));
        // File mang pid của chính app này là do một app cũ có cùng pid để lại.
        if (!pid.empty() && (pid == self || programName(pid) != program || program.empty())) {
            std::error_code ignored;
            found.emplace_back(it->last_write_time(ignored), it->path());
        }
    }
    std::sort(found.rbegin(), found.rend());
    std::vector<LeftDraft> drafts;
    for (const auto& [modified, file] : found) {
        std::string original;
        std::ifstream in(file, std::ios::binary);
        std::getline(in, original);
        const auto system = std::chrono::clock_cast<std::chrono::system_clock>(modified);
        const std::time_t time =
            std::chrono::system_clock::to_time_t(std::chrono::time_point_cast<std::chrono::system_clock::duration>(system));
        char text[32] = "";
        if (const std::tm* local = std::localtime(&time))
            std::strftime(text, sizeof text, "%H:%M, %d/%m/%Y", local);
        drafts.push_back({file, fs::path(original).stem().string(), text});
    }
    return drafts;
}

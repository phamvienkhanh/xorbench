#include "nodes/nodes.h"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>

namespace {

struct CloseFile {
    void operator()(std::FILE* file) const { std::fclose(file); }
};
using File = std::unique_ptr<std::FILE, CloseFile>;

std::string fileError(const std::string& what, const std::string& path)
{
    return what + " " + path + ": " + std::strerror(errno);
}

// Đường dẫn có thể đến từ dữ liệu bất kỳ: byte 0 sẽ làm fopen mở nhầm file có tên bị cắt.
bool validPath(const std::string& path)
{
    return path.size() < 4096 && path.find('\0') == std::string::npos;
}

}  // namespace

ReadFileNode::ReadFileNode()
    : Node("Read File", BodyKind::Path, {{"path", ValueType::Text, InputKind::OpenPath}}, {{"data", ValueType::Bytes}},
           {{"Reload when the file changes"}})
{
}

ReadFileNode::Stamp ReadFileNode::stampOf(const std::string& path) const
{
    if (path.empty() || !validPath(path))
        return {};
    std::error_code ec;
    const std::filesystem::file_status status = std::filesystem::status(path, ec);
    Stamp stamp{status.type(), status.permissions()};
    if (status.type() == std::filesystem::file_type::regular) {
        stamp.changed = std::filesystem::last_write_time(path, ec);
        stamp.size = std::filesystem::file_size(path, ec);
    }
    return stamp;
}

void ReadFileNode::checkOutside()
{
    if (busy() || waiting() || inactive())
        return;
    stale_ = stampOf(toString(inputValue(0))) != stamp_;
    if (stale_ && toggles()[0].on)
        recompute();
    else if (stale_)
        setStatus("The file has changed");
}

std::string ReadFileNode::act()
{
    recompute();
    return {};
}

bool ReadFileNode::longInput() const
{
    const std::string path = toString(inputValue(0));
    std::error_code ec;
    const auto size = validPath(path) ? std::filesystem::file_size(path, ec) : 0;
    return !ec && size >= std::size_t{1} << 20;
}

std::string ReadFileNode::compute(const std::vector<bool>&, std::vector<Bytes>& out)
{
    const std::string path = toString(inputValue(0));
    stale_ = false;
    stamp_ = stampOf(path);  // trước khi đọc, để không bỏ sót thay đổi trong lúc đọc
    if (path.empty())
        return {};
    if (!validPath(path))
        return "Not a valid path";

    std::error_code ec;
    const auto kind = std::filesystem::status(path, ec).type();
    if (kind == std::filesystem::file_type::not_found)
        return "File not found: " + path;
    if (kind != std::filesystem::file_type::regular)
        return "Not a readable file: " + path;

    const File file(std::fopen(path.c_str(), "rb"));
    if (!file)
        return fileError("Cannot open", path);

    std::uint8_t buffer[65536];
    std::size_t count = 0;
    while ((count = std::fread(buffer, 1, sizeof buffer, file.get())) > 0)
        out[0].insert(out[0].end(), buffer, buffer + count);
    if (std::ferror(file.get()))
        return fileError("Cannot read", path);

    setStatus("Read " + std::to_string(out[0].size()) + " bytes");
    // Đọc lại mà nội dung vẫn vậy. Lần trước lỗi hoặc đang chờ thì output đã rỗng, nên không nhầm được.
    if (!out[0].empty() && out[0] == outputValue(0))
        keepDependents();
    return {};
}

WriteFileNode::WriteFileNode()
    : Node("Write File", BodyKind::Path,
           {{"data", ValueType::Bytes, InputKind::Data}, {"path", ValueType::Text, InputKind::SavePath}}, {},
           {{"Auto write", false, true}})
{
}

std::string WriteFileNode::compute(const std::vector<bool>& connected, std::vector<Bytes>&)
{
    // Chỉ tự ghi khi dữ liệu từ dây thực sự đổi, để đổi đường dẫn hay bật công tắc không ghi đè file.
    hasData_ = connected[0];
    SharedBytes data = hasData_ ? sharedInput(0) : nullptr;
    const bool changed = data && data != lastData_ && (!lastData_ || *data != *lastData_);
    lastData_ = std::move(data);

    if (std::exchange(skipNext_, false)) {
        if (toggles()[0].on && changed)
            setStatus("Not written after undo: press Write");
        return {};
    }
    if (toggles()[0].on && changed)
        return write();
    return {};
}

std::string WriteFileNode::act()
{
    if (!hasData_)
        return "Nothing to write: connect the data port";
    return write();
}

std::string WriteFileNode::write()
{
    const std::string path = toString(inputValue(1));
    if (path.empty())
        return "No file selected";
    if (!validPath(path))
        return "Not a valid path";

    File file(std::fopen(path.c_str(), "wb"));
    if (!file)
        return fileError("Cannot open", path);

    const Bytes& data = inputValue(0);
    const bool written = data.empty() || std::fwrite(data.data(), 1, data.size(), file.get()) == data.size();
    // fclose mới đẩy hết dữ liệu xuống đĩa, nên phải kiểm tra cả nó.
    const bool closed = std::fclose(file.release()) == 0;
    if (!written || !closed)
        return fileError("Cannot write", path);

    setStatus("Written " + std::to_string(data.size()) + " bytes");
    return {};
}

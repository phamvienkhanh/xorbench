#pragma once

#include <filesystem>
#include <string>
#include <vector>

// Các nhóm đã lưu để dùng lại, mỗi nhóm là một file project trong một thư mục. Tên file là tên nhóm.

struct SavedGroup {
    std::string name;
    std::filesystem::path file;
};

// Xếp theo tên. Thư mục chưa có thì trả về rỗng.
std::vector<SavedGroup> listGroups(const std::filesystem::path& folder);

// File cho nhóm có tên này; ký tự không dùng được trong tên file bị thay bằng "-".
std::filesystem::path groupFile(const std::filesystem::path& folder, const std::string& name);

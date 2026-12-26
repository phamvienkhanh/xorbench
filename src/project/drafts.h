#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

// Bản nháp tự lưu, để app tắt đột ngột không mất việc. Mỗi app đang chạy giữ một file riêng và xóa nó khi đóng đàng hoàng,
// nên file còn lại của một app không còn chạy là việc chưa kịp lưu.

struct Draft {
    std::filesystem::path original;  // file project mà bản nháp là của nó; rỗng = chưa lưu lần nào
    std::string project;             // nội dung như file project
};

// Tên file chưa dùng cho app này.
std::filesystem::path newDraftFile(const std::filesystem::path& folder);

bool writeDraft(const std::filesystem::path& file, const Draft& draft);
std::optional<Draft> readDraft(const std::filesystem::path& file);

struct LeftDraft {
    std::filesystem::path file;
    std::string name;  // tên project, rỗng = chưa lưu lần nào
    std::string time;  // lúc ghi, ví dụ "14:05, 26/12/2026"
};

// Bản nháp của những app không còn chạy, mới nhất trước.
std::vector<LeftDraft> leftDrafts(const std::filesystem::path& folder);

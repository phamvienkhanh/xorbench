#pragma once

#include <filesystem>

// Khi nào hiện hiệu ứng dữ liệu chạy trên dây.
enum class FlowMode {
    Off,
    OnChange,
    Always,
};

// Lựa chọn của người dùng, lưu riêng với file project.
struct Settings {
    FlowMode flow = FlowMode::OnChange;
    bool showFps = true;
};

// $XDG_CONFIG_HOME/xorbench/settings.json hoặc ~/.config/...; rỗng nếu không xác định được.
std::filesystem::path settingsPath();

// File thiếu hoặc hỏng thì dùng mặc định.
Settings loadSettings(const std::filesystem::path& path);
bool saveSettings(const std::filesystem::path& path, const Settings& settings);

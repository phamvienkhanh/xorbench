#pragma once

#include <filesystem>
#include <string>
#include <vector>

// Khi nào hiện hiệu ứng dữ liệu chạy trên dây.
enum class FlowMode {
    Off,
    OnChange,
    Always,
};

// Hình dạng của dây nối.
enum class WireStyle {
    Curved,
    Straight,
    Angled,   // hai đầu ngang, ở giữa chéo
    Stepped,  // chỉ có đoạn ngang và dọc
};

// Bảng màu của giao diện; màu của từng theme nằm trong editor/theme.h.
enum class ThemeId {
    Dark,
    Midnight,
    Nord,
    Dracula,
    Gruvbox,
    Light,
};

// Lựa chọn của người dùng, lưu riêng với file project.
struct Settings {
    FlowMode flow = FlowMode::OnChange;
    bool showFps = true;
    WireStyle wire = WireStyle::Curved;
    ThemeId theme = ThemeId::Dark;
    std::vector<std::string> recent{};  // project mở gần đây, mới nhất trước
    bool insertOnWire = true;  // thả node lên dây thì chèn nó vào giữa
    bool snapNodes = true;     // kéo node thì tự hút cho thẳng với node khác
    bool showMinimap = true;
    bool wireValues = false;   // ghi vài byte đầu của dữ liệu ngay trên dây
    int libraryWidth = 230;     // bề rộng hai panel, pixel ở cỡ 100%
    int propertiesWidth = 330;
    int size = 100;            // cỡ giao diện, phần trăm so với cỡ của màn hình
    bool libraryCollapsed = false;
    bool settingsOpen = true;  // các phần của panel thuộc tính đang mở
    bool inputsOpen = true;
    bool outputsOpen = true;
    int windowWidth = 1280;    // cửa sổ khi không phóng to, pixel ở cỡ 100%
    int windowHeight = 800;
    bool maximized = false;
    std::string pythonPath{};     // rỗng = python3
    std::string editorCommand{};  // mở code của node Function; rỗng = app mặc định của máy
};

// Bề rộng nhỏ nhất và lớn nhất của hai panel.
inline constexpr int minLibraryWidth = 180;
inline constexpr int maxLibraryWidth = 500;
inline constexpr int minPropertiesWidth = 280;
inline constexpr int maxPropertiesWidth = 1200;

inline constexpr int interfaceSizes[] = {75, 90, 100, 110, 125, 150, 175, 200};

// Đưa path lên đầu danh sách gần đây.
void addRecent(Settings& settings, const std::filesystem::path& path);

// $XDG_CONFIG_HOME/xorbench/settings.json hoặc ~/.config/...; rỗng nếu không xác định được.
std::filesystem::path settingsPath();

// File thiếu hoặc hỏng thì dùng mặc định.
Settings loadSettings(const std::filesystem::path& path);
bool saveSettings(const std::filesystem::path& path, const Settings& settings);

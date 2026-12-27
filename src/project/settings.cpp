#include "project/settings.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>

#include "core/value.h"
#include "nlohmann/json.hpp"
#include "project/project.h"

using nlohmann::json;

std::filesystem::path settingsPath()
{
    const char* config = std::getenv("XDG_CONFIG_HOME");
    if (config != nullptr && config[0] == '/')
        return std::filesystem::path(config) / "xorbench/settings.json";
    const char* home = std::getenv("HOME");
    if (home != nullptr && home[0] == '/')
        return std::filesystem::path(home) / ".config/xorbench/settings.json";
    return {};
}

Settings loadSettings(const std::filesystem::path& path)
{
    try {
        std::ifstream in(path);
        const json root = json::parse(in);
        Settings settings;
        const int flow = root.at("flow").get<int>();
        if (flow >= 0 && flow <= static_cast<int>(FlowMode::Always))
            settings.flow = static_cast<FlowMode>(flow);
        settings.showFps = root.at("showFps").get<bool>();
        const int wire = root.value("wire", 0);  // file lưu bởi bản cũ không có trường này
        if (wire >= 0 && wire <= static_cast<int>(WireStyle::Stepped))
            settings.wire = static_cast<WireStyle>(wire);
        const int theme = root.value("theme", 0);
        if (theme >= 0 && theme <= static_cast<int>(ThemeId::Light))
            settings.theme = static_cast<ThemeId>(theme);
        settings.recent = root.value("recent", std::vector<std::string>{});
        settings.insertOnWire = root.value("insertOnWire", true);
        settings.snapNodes = root.value("snapNodes", true);
        settings.showMinimap = root.value("showMinimap", true);
        settings.wireValues = root.value("wireValues", false);
        settings.libraryWidth = std::clamp(root.value("libraryWidth", settings.libraryWidth), minLibraryWidth, maxLibraryWidth);
        settings.propertiesWidth = std::clamp(root.value("propertiesWidth", settings.propertiesWidth), minPropertiesWidth, maxPropertiesWidth);
        settings.size = std::clamp(root.value("size", 100), std::begin(interfaceSizes)[0], std::end(interfaceSizes)[-1]);
        settings.libraryCollapsed = root.value("libraryCollapsed", false);
        settings.settingsOpen = root.value("settingsOpen", true);
        settings.inputsOpen = root.value("inputsOpen", true);
        settings.outputsOpen = root.value("outputsOpen", true);
        settings.windowWidth = std::clamp(root.value("windowWidth", settings.windowWidth), 400, 10'000);
        settings.windowHeight = std::clamp(root.value("windowHeight", settings.windowHeight), 300, 10'000);
        settings.maximized = root.value("maximized", false);
        settings.pythonPath = root.value("pythonPath", "");
        settings.editorCommand = root.value("editorCommand", "");
        return settings;
    } catch (const json::exception&) {
        return {};
    }
}

bool saveSettings(const std::filesystem::path& path, const Settings& settings)
{
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    const json root{{"flow", static_cast<int>(settings.flow)},
                    {"showFps", settings.showFps},
                    {"wire", static_cast<int>(settings.wire)},
                    {"theme", static_cast<int>(settings.theme)},
                    {"recent", settings.recent},
                    {"insertOnWire", settings.insertOnWire},
                    {"snapNodes", settings.snapNodes},
                    {"showMinimap", settings.showMinimap},
                    {"wireValues", settings.wireValues},
                    {"libraryWidth", settings.libraryWidth},
                    {"propertiesWidth", settings.propertiesWidth},
                    {"size", settings.size},
                    {"libraryCollapsed", settings.libraryCollapsed},
                    {"settingsOpen", settings.settingsOpen},
                    {"inputsOpen", settings.inputsOpen},
                    {"outputsOpen", settings.outputsOpen},
                    {"windowWidth", settings.windowWidth},
                    {"windowHeight", settings.windowHeight},
                    {"maximized", settings.maximized},
                    {"pythonPath", settings.pythonPath},
                    {"editorCommand", settings.editorCommand}};
    // Đường dẫn có thể không phải UTF-8.
    return replaceFile(path, root.dump(2, ' ', false, json::error_handler_t::replace) + '\n');
}

void addRecent(Settings& settings, const std::filesystem::path& path)
{
    constexpr std::size_t maxRecent = 8;
    std::error_code ec;
    const std::string text = std::filesystem::absolute(path, ec).string();
    if (ec || toUtf8(toBytes(text)) != text)  // JSON chỉ chứa được UTF-8
        return;
    std::erase(settings.recent, text);
    settings.recent.insert(settings.recent.begin(), text);
    if (settings.recent.size() > maxRecent)
        settings.recent.resize(maxRecent);
}

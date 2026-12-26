#include "project/settings.h"

#include <cstdlib>
#include <fstream>

#include "nlohmann/json.hpp"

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
        return settings;
    } catch (const json::exception&) {
        return {};
    }
}

bool saveSettings(const std::filesystem::path& path, const Settings& settings)
{
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    std::ofstream out(path);
    out << json{{"flow", static_cast<int>(settings.flow)},
                {"showFps", settings.showFps},
                {"wire", static_cast<int>(settings.wire)},
                {"theme", static_cast<int>(settings.theme)}}
               .dump(2)
        << '\n';
    out.close();
    return !out.fail();
}

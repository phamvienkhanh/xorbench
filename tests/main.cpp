#include "common.h"

#include <utility>
#include <vector>

// Không có tham số thì chạy mọi nhóm; `xorbench_tests core crypto` chỉ chạy hai nhóm đó.
int main(int argc, char** argv)
{
    const std::vector<std::string> wanted(argv + 1, argv + argc);
    const std::pair<const char*, void (*)()> groups[] = {
        {"core", coreTests},       {"crypto", cryptoTests}, {"bytes", bytesTests},     {"logic", logicTests},
        {"analysis", analysisTests}, {"group", groupTests},   {"repeat", repeatTests},   {"project", projectTests},
        {"history", historyTests}, {"canvas", canvasTests},      {"function", functionTests},
        {"design", designTests},   {"protocol", protocolTests},
    };
    std::size_t ran = 0;
    for (const auto& [name, run] : groups) {
        if (!wanted.empty() && std::find(wanted.begin(), wanted.end(), name) == wanted.end())
            continue;
        run();
        ++ran;
    }
    fs::remove_all(tempDir());
    if (!wanted.empty() && ran != wanted.size()) {
        std::puts("unknown test group");
        return 1;
    }
    if (failures == 0)
        std::puts("all tests passed");
    return failures == 0 ? 0 : 1;
}

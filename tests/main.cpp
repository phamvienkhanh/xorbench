#include "common.h"

int main()
{
    coreTests();
    cryptoTests();
    bytesTests();
    logicTests();
    analysisTests();
    groupTests();
    repeatTests();
    projectTests();
    historyTests();
    canvasTests();
    stateTests();
    functionTests();
    fs::remove_all(tempDir());
    if (failures == 0)
        std::puts("all tests passed");
    return failures == 0 ? 0 : 1;
}

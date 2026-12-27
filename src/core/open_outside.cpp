#include "core/open_outside.h"

#include <cstring>

#include <spawn.h>
#include <sys/wait.h>

extern char** environ;

std::string openOutside(const std::string& command, const std::filesystem::path& file)
{
    std::string shell = "sh";
    std::string option = "-c";
    const std::string used = command.empty() ? "xdg-open" : command;
    const std::string program = used.substr(0, used.find(' '));
    // Shell thoát ngay, chương trình chạy tiếp riêng nên không phải chờ hay dọn nó. File là $1 nên tên file lạ cũng an toàn.
    std::string script = "command -v " + program + " >/dev/null 2>&1 || exit 127\n(" + used + " \"$1\" </dev/null >/dev/null 2>&1 &)";
    std::string path = file.string();
    char* arguments[] = {shell.data(), option.data(), script.data(), shell.data(), path.data(), nullptr};
    pid_t process = 0;
    if (const int failed = posix_spawnp(&process, "sh", nullptr, nullptr, arguments, environ); failed != 0)
        return std::string("Cannot start a shell: ") + std::strerror(failed);
    int status = 0;
    waitpid(process, &status, 0);
    return WIFEXITED(status) && WEXITSTATUS(status) == 0 ? "" : "Cannot run \"" + used + "\"";
}

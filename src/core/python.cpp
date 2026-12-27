#include "core/python.h"

#include <algorithm>
#include <cerrno>
#include <condition_variable>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <memory>
#include <mutex>
#include <optional>
#include <utility>

#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include "core/python_worker.h"
#include "core/state.h"

extern char** environ;

namespace {

using Clock = std::chrono::steady_clock;
constexpr int maxWorkers = 16;

// Vì sao một lần gửi hay nhận không xong.
enum class Cut { None, Closed, Late, Stopped };

struct Wait {
    Clock::time_point until;
    const std::function<bool()>& stop;

    Cut cut() const { return stop() ? Cut::Stopped : Clock::now() >= until ? Cut::Late : Cut::None; }
};

// Một message là số trường, rồi mỗi trường gồm độ dài và nội dung. Mọi số là 8 byte little endian.
class Worker {
public:
    // error khác rỗng thì không dùng được.
    Worker(const std::string& path, std::string& error) : path_(path)
    {
        int talk[2], life[2];
        if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, talk) != 0) {
            error = std::string("Cannot talk to Python: ") + std::strerror(errno);
            return;
        }
        socket_ = talk[0];
        if (pipe2(life, O_CLOEXEC) != 0) {
            error = std::string("Cannot talk to Python: ") + std::strerror(errno);
            close(talk[1]);
            return;
        }
        life_ = life[1];
        fcntl(socket_, F_SETFL, O_NONBLOCK);
        // Đưa lên số cao trước, để dup2 vào 3 và 4 không đè lên nhau.
        const int childSocket = fcntl(talk[1], F_DUPFD_CLOEXEC, 10);
        const int childLife = fcntl(life[0], F_DUPFD_CLOEXEC, 10);
        close(talk[1]);
        close(life[0]);

        posix_spawn_file_actions_t files;
        posix_spawn_file_actions_init(&files);
        posix_spawn_file_actions_addopen(&files, 0, "/dev/null", O_RDONLY, 0);
        posix_spawn_file_actions_addopen(&files, 1, "/dev/null", O_WRONLY, 0);
        posix_spawn_file_actions_addopen(&files, 2, "/dev/null", O_WRONLY, 0);
        posix_spawn_file_actions_adddup2(&files, childSocket, 3);
        posix_spawn_file_actions_adddup2(&files, childLife, 4);
        // Nhóm tiến trình riêng, để tắt được cả những chương trình mà code đã mở.
        posix_spawnattr_t attributes;
        posix_spawnattr_init(&attributes);
        posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETPGROUP);
        posix_spawnattr_setpgroup(&attributes, 0);
        std::string program = path.empty() ? "python3" : path;
        std::string option = "-c";
        std::string code = pythonWorker;
        char* arguments[] = {program.data(), option.data(), code.data(), nullptr};
        const int failed = childSocket < 0 || childLife < 0
                               ? EMFILE
                               : posix_spawnp(&process_, program.c_str(), &files, &attributes, arguments, environ);
        posix_spawnattr_destroy(&attributes);
        posix_spawn_file_actions_destroy(&files);
        close(childSocket);
        close(childLife);
        if (failed != 0) {
            process_ = 0;
            error = "Cannot start " + program + ": " + std::strerror(failed) + ". Choose Python in Settings";
        }
    }

    ~Worker()
    {
        if (process_ > 0 && !ended_) {
            kill(-process_, SIGKILL);
            waitpid(process_, nullptr, 0);
        }
        close(socket_);
        close(life_);
    }
    Worker(const Worker&) = delete;
    Worker& operator=(const Worker&) = delete;

    const std::string& path() const { return path_; }
    const std::string& version() const { return version_; }

    // Chờ Python mở xong. Trả về lỗi.
    std::string greet(const Wait& wait, Cut& cut)
    {
        std::vector<Bytes> hello;
        cut = receive(hello, wait);
        if (cut == Cut::Closed || (cut == Cut::None && hello.size() != 1))
            return (path_.empty() ? "python3" : path_) + " did not start: is it Python 3.9 or newer?";
        if (cut != Cut::None)
            return {};
        version_ = toString(hello[0]);
        const int major = std::atoi(version_.c_str());
        const int minor = std::atoi(version_.substr(version_.find('.') + 1).c_str());
        return major > 3 || (major == 3 && minor >= 9) ? "" : "Python 3.9 or newer is needed, this is " + version_;
    }

    Cut send(const std::vector<const Bytes*>& fields, const Wait& wait)
    {
        Bytes start = size(fields.size());
        for (const Bytes* field : fields) {
            const Bytes length = size(field->size());
            start.insert(start.end(), length.begin(), length.end());
            // Trường ngắn thì gom lại để gửi một lần.
            if (field->size() < 65536) {
                start.insert(start.end(), field->begin(), field->end());
                continue;
            }
            for (const Bytes* part : std::initializer_list<const Bytes*>{&start, field})
                if (const Cut cut = sendAll(*part, wait); cut != Cut::None)
                    return cut;
            start.clear();
        }
        return sendAll(start, wait);
    }

    Cut receive(std::vector<Bytes>& fields, const Wait& wait)
    {
        std::uint64_t count = 0;
        if (const Cut cut = receiveSize(count, wait); cut != Cut::None)
            return cut;
        if (count > 64)
            return Cut::Closed;
        for (; count > 0; --count) {
            std::uint64_t length = 0;
            if (const Cut cut = receiveSize(length, wait); cut != Cut::None)
                return cut;
            // Lớn dần theo dữ liệu nhận được, nên độ dài sai không làm hết bộ nhớ.
            Bytes& field = fields.emplace_back();
            while (field.size() < length) {
                const std::size_t had = field.size();
                field.resize(had + static_cast<std::size_t>(std::min<std::uint64_t>(length - had, std::uint64_t{1} << 20)));
                if (const Cut cut = receiveAll(field.data() + had, field.size() - had, wait); cut != Cut::None)
                    return cut;
            }
        }
        return Cut::None;
    }

    // Python tự tắt giữa chừng: vì sao.
    std::string whyEnded()
    {
        kill(-process_, SIGKILL);  // không ảnh hưởng tới trạng thái của tiến trình đã kết thúc
        int status = 0;
        waitpid(process_, &status, 0);
        ended_ = true;
        if (WIFSIGNALED(status) && WTERMSIG(status) != SIGKILL)
            return std::string("Python stopped unexpectedly: ") + strsignal(WTERMSIG(status));
        return "Python stopped unexpectedly" + (WIFEXITED(status) ? ", exit code " + std::to_string(WEXITSTATUS(status)) : "");
    }

private:
    static Bytes size(std::uint64_t value)
    {
        Bytes bytes(8);
        for (std::uint8_t& byte : bytes) {
            byte = static_cast<std::uint8_t>(value);
            value >>= 8;
        }
        return bytes;
    }

    // Chờ tới khi đọc hoặc ghi được. Cứ 20 ms hỏi lại xem có phải dừng không.
    Cut ready(short event, const Wait& wait) const
    {
        for (;;) {
            pollfd p{socket_, event, 0};
            if (poll(&p, 1, 20) > 0)
                return Cut::None;
            if (const Cut cut = wait.cut(); cut != Cut::None)
                return cut;
        }
    }

    Cut sendAll(const Bytes& data, const Wait& wait) const
    {
        for (std::size_t sent = 0; sent < data.size();) {
            // MSG_NOSIGNAL: Python đã tắt thì báo lỗi, không gửi SIGPIPE tới app.
            const ssize_t n = ::send(socket_, data.data() + sent, data.size() - sent, MSG_NOSIGNAL);
            if (n > 0)
                sent += static_cast<std::size_t>(n);
            else if (n < 0 && errno != EAGAIN && errno != EINTR)
                return Cut::Closed;
            else if (const Cut cut = ready(POLLOUT, wait); cut != Cut::None)
                return cut;
        }
        return Cut::None;
    }

    Cut receiveAll(std::uint8_t* data, std::size_t length, const Wait& wait) const
    {
        while (length > 0) {
            const ssize_t n = recv(socket_, data, length, 0);
            if (n == 0 || (n < 0 && errno != EAGAIN && errno != EINTR))
                return Cut::Closed;
            if (n > 0) {
                data += n;
                length -= static_cast<std::size_t>(n);
            } else if (const Cut cut = ready(POLLIN, wait); cut != Cut::None) {
                return cut;
            }
        }
        return Cut::None;
    }

    Cut receiveSize(std::uint64_t& value, const Wait& wait) const
    {
        std::uint8_t bytes[8];
        const Cut cut = receiveAll(bytes, sizeof bytes, wait);
        value = 0;
        for (int i = 7; cut == Cut::None && i >= 0; --i)
            value = value << 8 | bytes[i];
        return cut;
    }

    std::string path_;
    std::string version_;
    int socket_ = -1;
    int life_ = -1;  // app tắt thì đầu này đóng và Python tự thoát
    pid_t process_ = 0;
    bool ended_ = false;
};

struct Pool {
    std::mutex mutex;
    std::condition_variable freed;
    std::vector<std::unique_ptr<Worker>> idle;
    std::string path;
    int working = 0;
};

// Không bao giờ bị hủy: lúc thoát app có thể còn việc đang chạy dở. Các tiến trình Python tự thoát theo app.
Pool& pool()
{
    static Pool* const all = new Pool;
    return *all;
}

// Chỗ của một lần gọi trong số maxWorkers.
class Seat {
public:
    explicit Seat(const std::function<bool()>& stop)
    {
        Pool& all = pool();
        std::unique_lock lock(all.mutex);
        while (all.working >= maxWorkers) {
            if (stop())
                return;
            all.freed.wait_for(lock, std::chrono::milliseconds(20));
        }
        taken_ = true;
        ++all.working;
        path_ = all.path;
        std::erase_if(all.idle, [&](const auto& w) { return w->path() != all.path; });
        if (!all.idle.empty()) {
            worker = std::move(all.idle.back());
            all.idle.pop_back();
        }
    }
    ~Seat()
    {
        if (!taken_)
            return;
        Pool& all = pool();
        const std::scoped_lock lock(all.mutex);
        --all.working;
        if (worker != nullptr)
            all.idle.push_back(std::move(worker));
        all.freed.notify_one();
    }
    Seat(const Seat&) = delete;
    Seat& operator=(const Seat&) = delete;

    explicit operator bool() const { return taken_; }
    const std::string& path() const { return path_; }

    std::unique_ptr<Worker> worker;  // còn dùng tiếp được thì trả lại

private:
    bool taken_ = false;
    std::string path_;
};

char letterOf(ValueType type)
{
    switch (type) {
    case ValueType::Text: return 't';
    case ValueType::Number: return 'n';
    case ValueType::Bool: return 'o';
    case ValueType::State: return 's';
    default: return 'b';
    }
}

}  // namespace

CodeResult runCode(const std::string& code, const std::vector<CodePort>& inputs, const std::vector<SharedBytes>& values,
                   const std::vector<CodePort>& outputs, std::chrono::milliseconds limit, const std::function<bool()>& stop)
{
    CodeResult result;
    const auto fail = [&](Cut cut, Worker* worker) {
        if (cut == Cut::Stopped) {
            result.error = "Stopped";
            result.stopped = true;
        } else if (cut == Cut::Late) {
            const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(limit).count();
            result.error = "Stopped after " + std::to_string(seconds) + (seconds == 1 ? " second" : " seconds");
        } else {
            result.error = worker->whyEnded();
        }
        return result;
    };

    Seat seat(stop);
    if (!seat)
        return fail(Cut::Stopped, nullptr);
    const Wait wait{Clock::now() + limit, stop};
    std::unique_ptr<Worker> worker = std::move(seat.worker);
    if (worker == nullptr) {
        worker = std::make_unique<Worker>(seat.path(), result.error);
        Cut cut = Cut::None;
        if (result.error.empty())
            result.error = worker->greet(wait, cut);
        if (cut == Cut::Late || cut == Cut::Stopped)
            return fail(cut, worker.get());
        if (!result.error.empty())
            return result;
    }

    std::vector<Bytes> names = {toBytes(code)};
    for (const CodePort& port : inputs)
        names.push_back(toBytes(std::string("i") + letterOf(port.type) + port.name));
    for (const CodePort& port : outputs)
        names.push_back(toBytes(std::string("o") + letterOf(port.type) + port.name));
    const Bytes none;
    std::vector<const Bytes*> fields = {&names[0]};
    for (std::size_t i = 1; i < names.size(); ++i) {
        fields.push_back(&names[i]);
        fields.push_back(i <= inputs.size() ? values[i - 1].get() : &none);
    }
    std::vector<Bytes> answer;
    Cut cut = worker->send(fields, wait);
    if (cut == Cut::None)
        cut = worker->receive(answer, wait);
    if (cut != Cut::None)
        return fail(cut, worker.get());
    if (answer.size() < 3 || (answer[0].empty() && answer.size() != 3 + outputs.size())) {
        result.error = "Python sent an answer that cannot be read";
        return result;
    }
    result.error = toString(answer[0]);
    result.line = std::atoi(toString(answer[1]).c_str());
    result.printed = toString(answer[2]);
    result.values.assign(std::make_move_iterator(answer.begin() + 3), std::make_move_iterator(answer.end()));
    seat.worker = std::move(worker);
    return result;
}

void setPythonPath(const std::string& path)
{
    const std::scoped_lock lock(pool().mutex);
    pool().path = path;
}

std::string pythonVersion(const std::string& path, std::string& error)
{
    const std::function<bool()> never = [] { return false; };
    Worker worker(path, error);
    if (!error.empty())
        return {};
    Cut cut = Cut::None;
    error = worker.greet({Clock::now() + std::chrono::seconds(10), never}, cut);
    if (cut == Cut::Late)
        error = "Python did not answer";
    return error.empty() ? worker.version() : "";
}

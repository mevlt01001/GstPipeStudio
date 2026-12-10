// worker.cpp – see worker.h.
#include "engine/supervisor/worker.h"

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstring>
#include <thread>

extern char** environ;

namespace gps::engine::supervised {
namespace {

using Clock = std::chrono::steady_clock;

long msSince(Clock::time_point t) { return static_cast<long>(std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - t).count()); }

std::vector<std::string> environment(const Env& set) {
    std::vector<std::string> out;
    for (char** e = environ; e && *e; ++e) {
        const std::string entry = *e;
        const std::string key = entry.substr(0, entry.find('='));
        bool replaced = false;
        for (const auto& [k, v] : set) replaced = replaced || k == key;
        if (!replaced) out.push_back(entry);
    }
    for (const auto& [k, v] : set) out.push_back(k + "=" + v);
    return out;
}

// Whole lines out of buffer; what is left stays for the next read.
template <class Each> void lines(std::string& buffer, Each each) {
    for (size_t nl; (nl = buffer.find('\n')) != std::string::npos;) {
        std::string line = buffer.substr(0, nl);
        buffer.erase(0, nl + 1);
        if (!each(line)) return;
    }
}

// Appends what fd has now; false at its end.
bool readSome(int fd, std::string& into) {
    char chunk[65536];
    for (;;) {
        const ssize_t n = read(fd, chunk, sizeof chunk);
        if (n > 0) {
            into.append(chunk, static_cast<size_t>(n));
            continue;
        }
        if (n == 0) return false;
        return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
    }
}

const char* const kHung = "the engine worker stopped answering and was ended";

}  // namespace

std::variant<std::unique_ptr<Worker>, std::string> Worker::start(const std::string& path, const Env& env) {
    std::vector<std::string> entries = environment(env);
    std::vector<char*> envp;
    for (std::string& e : entries) envp.push_back(e.data());
    envp.push_back(nullptr);
    std::string program = path;
    char* argv[] = {program.data(), nullptr};

    int io[2], err[2], exec[2];
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, io) != 0) return std::string("the engine worker could not start: ") + std::strerror(errno);
    if (pipe2(err, O_CLOEXEC) != 0 || pipe2(exec, O_CLOEXEC) != 0) {
        close(io[0]), close(io[1]);
        return std::string("the engine worker could not start: ") + std::strerror(errno);
    }
    const pid_t pid = fork();
    if (pid == 0) {  // the child: only async-signal-safe calls until execve
        dup2(io[1], 0);
        dup2(io[1], 1);
        dup2(err[1], 2);
        execve(argv[0], argv, envp.data());
        const int e = errno;
        (void)!write(exec[1], &e, sizeof e);
        _exit(127);
    }
    close(io[1]), close(err[1]), close(exec[1]);
    if (pid < 0) {
        close(io[0]), close(err[0]), close(exec[0]);
        return std::string("the engine worker could not start: ") + std::strerror(errno);
    }
    int e = 0;
    ssize_t n;
    while ((n = read(exec[0], &e, sizeof e)) < 0 && errno == EINTR) {}
    close(exec[0]);
    if (n == static_cast<ssize_t>(sizeof e)) {  // execve failed; a successful one closed the pipe
        waitpid(pid, nullptr, 0);
        close(io[0]), close(err[0]);
        return "the engine worker " + path + " could not start: " + std::strerror(e);
    }
    fcntl(io[0], F_SETFL, O_NONBLOCK);
    fcntl(err[0], F_SETFL, O_NONBLOCK);
    return std::unique_ptr<Worker>(new Worker(pid, io[0], err[0]));
}

Worker::~Worker() {
    close(io_);  // an idle worker ends at the end of its input
    if (!waitExit(200)) {
        kill(pid_, SIGTERM);
        if (!waitExit(kKillAfterTermMs)) {
            kill(pid_, SIGKILL);
            waitExit(-1);
        }
    }
    close(err_);
}

bool Worker::waitExit(long ms) {
    const Clock::time_point begin = Clock::now();
    while (!reaped_) {
        const pid_t r = waitpid(pid_, &status_, ms < 0 ? 0 : WNOHANG);
        if (r == pid_ || (r < 0 && errno != EINTR)) reaped_ = true;
        else if (ms >= 0 && msSince(begin) >= ms) return false;
        else if (r == 0) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return true;
}

bool Worker::alive() { return !waitExit(0); }

std::string Worker::deathText() {
    if (WIFSIGNALED(status_)) return "the engine worker crashed (signal " + std::to_string(WTERMSIG(status_)) + ")";
    return "the engine worker exited unexpectedly (code " + std::to_string(WEXITSTATUS(status_)) + ")";
}

bool Worker::send(const std::string& text) {
    for (size_t done = 0; done < text.size();) {
        const ssize_t n = ::send(io_, text.data() + done, text.size() - done, MSG_NOSIGNAL);
        if (n > 0) {
            done += static_cast<size_t>(n);
        } else if (n < 0 && (errno == EAGAIN || errno == EINTR)) {
            pollfd out{io_, POLLOUT, 0};
            poll(&out, 1, static_cast<int>(kPollSliceMs));
        } else {
            return false;
        }
    }
    return true;
}

Answer Worker::ask(const wire::Request& request, const std::function<void(const std::string&)>& log,
                   const std::function<bool()>& stop, long watchdogMs, const std::function<void(const MetricsSample&)>& sample) {
    auto say = [&](const std::string& line) {
        if (log) log(line);
    };
    Answer a;
    const Clock::time_point begin = Clock::now();
    Clock::time_point termAt{};
    bool open = send(wire::toJson(request) + "\n");
    while (open) {
        if (!a.stopped && ((stop && stop()) || (watchdogMs > 0 && msSince(begin) >= watchdogMs))) {
            kill(pid_, SIGTERM);
            a.stopped = true;
            termAt = Clock::now();
        }
        if (a.stopped && msSince(termAt) >= kKillAfterTermMs) {
            kill(pid_, SIGKILL);
            waitExit(-1);
            a.failure = kHung;
            return a;
        }
        pollfd fds[2] = {{io_, POLLIN, 0}, {err_, POLLIN, 0}};
        poll(fds, 2, static_cast<int>(kPollSliceMs));
        readSome(err_, errText_);
        lines(errText_, [&](const std::string& l) { return say(l), true; });
        open = readSome(io_, out_);
        lines(out_, [&](const std::string& l) {
            auto frame = wire::Frame::of(l);
            if (frame && frame->kind() == wire::Frame::Kind::Log) {
                say(frame->text());
            } else if (frame && frame->kind() == wire::Frame::Kind::Sample) {
                MetricsSample s;
                if (sample && frame->read(s)) sample(s);
            }
            else if (frame) a.frame = std::move(frame);
            else say(l);
            return !a.frame;
        });
        if (a.frame) return a;
    }
    // Its output ended without an answer: it is gone or going. What it said last is in its stderr.
    if (!waitExit(kKillAfterTermMs)) {
        kill(pid_, SIGKILL);
        waitExit(-1);
    }
    readSome(err_, errText_);
    lines(errText_, [&](const std::string& l) { return say(l), true; });
    if (!errText_.empty()) say(errText_), errText_.clear();  // a last line without its newline
    a.failure = a.stopped ? kHung : deathText();
    return a;
}

}  // namespace gps::engine::supervised

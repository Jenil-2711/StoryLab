#include "engine/process.h"

#include <cerrno>
#include <csignal>
#include <cstring>

#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;

namespace storylab {

Stream::Stream(const std::vector<std::string>& command, Direction direction) {
    std::vector<char*> argv;
    for (const std::string& part : command) argv.push_back(const_cast<char*>(part.c_str()));
    argv.push_back(nullptr);

    int fds[2];
    if (pipe(fds) != 0) throw Error(std::string("Could not start a program: ") + std::strerror(errno));
    // Other programs we start must not hold on to this pipe, or it never ends.
    fcntl(fds[0], F_SETFD, FD_CLOEXEC);
    fcntl(fds[1], F_SETFD, FD_CLOEXEC);

    const bool reading = direction == Direction::FromProgram;
    const int ours = reading ? fds[0] : fds[1];
    const int theirs = reading ? fds[1] : fds[0];

    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    if (reading) {
        posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
        posix_spawn_file_actions_adddup2(&actions, theirs, STDOUT_FILENO);
    } else {
        posix_spawn_file_actions_adddup2(&actions, theirs, STDIN_FILENO);
        posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
        // If the program stops early, write() should report it, not end StoryLab.
        std::signal(SIGPIPE, SIG_IGN);
    }
    posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, "/dev/null", O_WRONLY, 0);

    const int failure = posix_spawnp(&pid_, argv[0], &actions, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&actions);
    close(theirs);

    if (failure != 0) {
        close(ours);
        pid_ = 0;
        if (failure == ENOENT) {
            throw Error(command[0] + " is not installed. On a Mac, install it with: brew install ffmpeg");
        }
        throw Error("Could not start " + command[0] + ": " + std::strerror(failure));
    }
    pipe_ = ours;
}

Stream::~Stream() { finish(); }

size_t Stream::read(void* buffer, size_t size) {
    size_t total = 0;
    while (total < size) {
        const ssize_t got = ::read(pipe_, static_cast<char*>(buffer) + total, size - total);
        if (got > 0) {
            total += static_cast<size_t>(got);
        } else if (got == 0 || errno != EINTR) {
            break;
        }
    }
    return total;
}

bool Stream::write(const void* buffer, size_t size) {
    size_t total = 0;
    while (total < size) {
        const ssize_t sent = ::write(pipe_, static_cast<const char*>(buffer) + total, size - total);
        if (sent > 0) {
            total += static_cast<size_t>(sent);
        } else if (errno != EINTR) {
            return false;
        }
    }
    return true;
}

void Stream::stop() {
    if (pid_ != 0) kill(pid_, SIGTERM);
}

int Stream::finish() {
    if (pipe_ >= 0) close(pipe_);
    pipe_ = -1;
    if (pid_ == 0) return -1;
    int status = 0;
    while (waitpid(pid_, &status, 0) < 0 && errno == EINTR) {}
    pid_ = 0;
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

ProcessResult run(const std::vector<std::string>& command) {
    Stream program(command, Stream::Direction::FromProgram);
    ProcessResult result;
    std::vector<char> buffer(1 << 16);
    while (const size_t got = program.read(buffer.data(), buffer.size())) result.output.append(buffer.data(), got);
    result.exitCode = program.finish();
    return result;
}

}  // namespace storylab

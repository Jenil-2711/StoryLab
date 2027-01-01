#pragma once

#include <cstddef>
#include <functional>
#include <stdexcept>
#include <string>
#include <vector>

#include <sys/types.h>

namespace storylab {

// A problem we can explain to the person using StoryLab.
class Error : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

// Thrown when the person stopped the work. It is not a problem to report.
class Cancelled : public Error {
public:
    Cancelled() : Error("Stopped") {}
};

// Told how much of the work is done, from 0 to 1. Returning false stops it.
using Progress = std::function<bool(double)>;

// Reports progress if someone is listening, and stops if they ask for it.
inline void report(const Progress& progress, double done) {
    if (progress && !progress(done)) throw Cancelled();
}

struct ProcessResult {
    int exitCode = 0;
    std::string output;  // what the program printed (may be raw video data)
};

// Runs a program and waits for it. The arguments go straight to the program,
// not through a shell, so spaces and quotes in file names are safe.
// Throws Error if the program is not installed.
ProcessResult run(const std::vector<std::string>& command);

// A running program that we read from or write to bit by bit, for videos that
// are too big to hold in memory all at once.
class Stream {
public:
    enum class Direction { FromProgram, ToProgram };

    Stream(const std::vector<std::string>& command, Direction direction);
    ~Stream();
    Stream(const Stream&) = delete;
    Stream& operator=(const Stream&) = delete;

    // Reads until the buffer is full or the program has no more. Returns how
    // many bytes arrived.
    size_t read(void* buffer, size_t size);

    // Returns false if the program stopped listening.
    bool write(const void* buffer, size_t size);

    // Asks the program to stop at once. Call finish() afterwards.
    void stop();

    // Closes our end, waits for the program and returns its exit code.
    int finish();

private:
    int pipe_ = -1;
    pid_t pid_ = 0;
};

}  // namespace storylab

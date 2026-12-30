#pragma once

#include <stdexcept>
#include <string>
#include <vector>

namespace storylab {

// A problem we can explain to the person using StoryLab.
class Error : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

struct ProcessResult {
    int exitCode = 0;
    std::string output;  // what the program printed (may be raw video data)
};

// Runs a program and waits for it. The arguments go straight to the program,
// not through a shell, so spaces and quotes in file names are safe.
// Throws Error if the program is not installed.
ProcessResult run(const std::vector<std::string>& command);

}  // namespace storylab

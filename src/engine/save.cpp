#include "engine/save.h"

#include <string>
#include <system_error>

#include "engine/process.h"

namespace storylab {

namespace fs = std::filesystem;

void saveSafely(const fs::path& output, const std::function<bool(const fs::path&)>& save) {
    fs::path unfinished = output;
    unfinished.replace_filename("." + output.stem().string() + ".unfinished" + output.extension().string());

    std::error_code ignored;
    try {
        if (!save(unfinished)) throw Error("Could not save the new video: " + output.string());
    } catch (...) {
        fs::remove(unfinished, ignored);
        throw;
    }

    // A hard link fails if the name was taken meanwhile, where a rename would
    // replace that file. Some drives have no hard links, so check and rename there.
    std::error_code failed;
    fs::create_hard_link(unfinished, output, failed);
    if (failed && !fs::exists(output, ignored)) {
        fs::rename(unfinished, output, failed);
    }
    fs::remove(unfinished, ignored);
    if (failed) throw Error("Could not save the new video: " + output.string());
}

}  // namespace storylab

#include "app/sounds.h"

#include <QFileInfo>
#include <QStringList>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

#include "engine/process.h"
#include "engine/video_info.h"

namespace sounds {

Sound read(const QString& file) {
    constexpr int kRate = 8000, kStep = kRate / Sound::kPerSecond;
    std::string data;
    try {
        data = storylab::run({"ffmpeg", "-v", "error", "-i", storylab::ffmpegPath(file.toStdString()), "-map", "0:a:0", "-ac", "1", "-ar",
                              std::to_string(kRate), "-f", "s16le", "-"}).output;
    } catch (const storylab::Error&) {
        return {};
    }
    Sound sound;
    const size_t count = data.size() / 2;
    sound.length = double(count) / kRate;
    QVector<float> energy;
    double low = 0;  // only deep sounds are left in here, such as drums and bass
    for (size_t start = 0; start + kStep <= count; start += kStep) {
        float highest = 0;
        double strong = 0;
        for (size_t i = start; i < start + kStep; ++i) {
            int16_t sample;
            std::memcpy(&sample, data.data() + i * 2, 2);
            const double value = sample / 32768.0;
            low += 0.12 * (value - low);
            highest = std::max(highest, float(std::abs(value)));
            strong += low * low + 0.15 * value * value;
        }
        sound.loud << highest;
        energy << float(strong / kStep);
    }
    sound.beats = findBeats(energy, Sound::kPerSecond);
    return sound;
}

QVector<double> findBeats(const QVector<float>& energy, double perSecond) {
    const int count = int(energy.size());
    // How much louder it gets from one moment to the next. Ears notice how many
    // times louder something is, which is what the logarithm measures.
    QVector<double> rise(count);
    for (int i = 1; i < count; ++i) rise[i] = std::max(0.0, std::log10(energy[i] + 1e-5) - std::log10(energy[i - 1] + 1e-5));
    QVector<double> beats;
    const int around = int(perSecond * 0.7), near = std::max(1, int(perSecond * 0.1));
    for (int i = 1; i + 1 < count; ++i) {
        if (energy[i] < 1e-5) continue;
        double usual = 0;
        int counted = 0;
        for (int k = std::max(0, i - around); k < std::min(count, i + around + 1); ++k, ++counted) usual += rise[k];
        usual /= std::max(1, counted);
        bool highest = true;
        for (int k = std::max(0, i - near); k <= std::min(count - 1, i + near) && highest; ++k) highest = rise[k] < rise[i] || k == i || (rise[k] == rise[i] && k > i);
        if (!highest || rise[i] < 2.2 * usual + 0.12) continue;
        const double when = i / perSecond;
        if (beats.isEmpty() || when - beats.last() > 0.18) beats << when;
    }
    return beats;
}

bool isSongName(const QString& file) {
    return QStringList{"mp3", "m4a", "wav", "aac", "flac", "ogg", "aif", "aiff"}.contains(QFileInfo(file).suffix().toLower());
}

}  // namespace sounds

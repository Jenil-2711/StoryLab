#include "app/pictures.h"

#include <cstdio>

#include "engine/process.h"
#include "engine/video_info.h"

namespace pictures {

namespace {

QVector<QImage> read(const std::vector<std::string>& command) {
    QVector<QImage> images;
    std::string data;
    try {
        data = storylab::run(command).output;
    } catch (const storylab::Error&) {
        return images;
    }
    size_t position = 0;
    int width = 0, height = 0, highest = 0, header = 0;
    while (position < data.size() &&
           std::sscanf(data.c_str() + position, "P6 %d %d %d%n", &width, &height, &highest, &header) == 3) {
        position += size_t(header) + 1;
        const size_t size = size_t(width) * size_t(height) * 3;
        if (position + size > data.size()) break;
        const auto* pixels = reinterpret_cast<const uchar*>(data.data() + position);
        images.append(QImage(pixels, width, height, width * 3, QImage::Format_RGB888).copy());
        position += size;
    }
    return images;
}

std::string path(const QString& video) { return storylab::ffmpegPath(video.toStdString()); }

}  // namespace

QImage at(const QString& video, double second, int height) {
    const QVector<QImage> images =
        read({"ffmpeg", "-v", "error", "-ss", std::to_string(second), "-i", path(video), "-map", "0:V:0", "-frames:v",
              "1", "-vf", "scale=-2:" + std::to_string(height), "-f", "image2pipe", "-c:v", "ppm", "-"});
    return images.isEmpty() ? QImage() : images.first();
}

QVector<QImage> strip(const QString& video, double perSecond, int height) {
    return read({"ffmpeg", "-v", "error", "-i", path(video), "-map", "0:V:0", "-vf",
                 "fps=" + std::to_string(perSecond) + ",scale=-2:" + std::to_string(height), "-f", "image2pipe", "-c:v",
                 "ppm", "-"});
}

}  // namespace pictures

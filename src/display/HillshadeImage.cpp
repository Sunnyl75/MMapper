// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 The MMapper Authors

#include "HillshadeImage.h"

#include "../map/Map.h"
#include "../map/RoomHandle.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <utility>

#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QStringList>

namespace {
struct Bounds final
{
    glm::ivec2 origin;
    glm::ivec2 roomCount;
};

struct ImageTransform final
{
    double west;
    double stepX;
    double rotationX;
    double north;
    double rotationY;
    double stepY;
};

NODISCARD std::array<double, 6> parseTransform(const QStringList &fields)
{
    if (fields.size() != 6) {
        throw std::runtime_error("Expected six numbers in the hillshade alignment");
    }
    std::array<double, 6> transform{};
    for (qsizetype i = 0; i < fields.size(); ++i) {
        bool ok = false;
        const double value = fields[i].toDouble(&ok);
        if (!ok || !std::isfinite(value)) {
            throw std::runtime_error("Invalid number in the hillshade alignment");
        }
        transform[static_cast<size_t>(i)] = value;
    }
    return transform;
}

NODISCARD ImageTransform loadTransform(const QString &imagePath, const QImage &image)
{
    const auto embedded = image.text(QStringLiteral("MUME geotransform"));
    if (!embedded.isEmpty()) {
        const auto [west, stepX, rotationX, north, rotationY, stepY] = parseTransform(
            embedded.split(','));
        return {west, stepX, rotationX, north, rotationY, stepY};
    }

    const QFileInfo imageFile(imagePath);
    QFile world(imageFile.absolutePath() + '/' + imageFile.completeBaseName()
                + QStringLiteral(".pgw"));
    if (!world.open(QIODevice::ReadOnly)) {
        throw std::runtime_error(
            "Hillshade PNG has no embedded alignment. Keep its matching .pgw file beside it.");
    }
    const auto contents = world.read(1024);
    if (!world.atEnd()) {
        throw std::runtime_error("Hillshade .pgw alignment file is too large");
    }
    const auto [dx, rotationY, rotationX, dy, firstX, firstY] = parseTransform(
        QString::fromLatin1(contents).simplified().split(' '));
    // The world file uses a pixel centre, while the embedded transform uses the image corner.
    return {firstX - dx * .5, dx, rotationX, firstY - dy * .5, rotationY, dy};
}

NODISCARD Bounds loadBounds(const QString &imagePath, const QImage &image)
{
    const auto [west, dx, rotationX, north, rotationY, dy] = loadTransform(imagePath, image);
    constexpr double epsilon = 1.e-6;
    if (dx <= 0. || dy >= 0. || std::abs(rotationX) > epsilon || std::abs(rotationY) > epsilon) {
        throw std::runtime_error("Hillshade alignment must be north-up in MMapper room coordinates");
    }
    const double east = west + dx * image.width();
    const double south = north + dy * image.height();
    const auto roomEdge = [epsilon](const double edge) {
        const double rounded = std::round(edge);
        if (!std::isfinite(rounded) || std::abs(rounded) > 1000000.
            || std::abs(edge - rounded) > epsilon) {
            throw std::runtime_error(
                "Hillshade image edges must align with MMapper room boundaries");
        }
        return static_cast<int>(rounded);
    };
    const glm::ivec2 origin{roomEdge(west), roomEdge(south)};
    const auto rooms = glm::ivec2{roomEdge(east), roomEdge(north)} - origin;
    if (rooms.x < 1 || rooms.y < 1 || rooms.x >= 2048 || rooms.y >= 2048) {
        throw std::runtime_error("Hillshade image covers an invalid number of rooms");
    }
    return {origin, rooms};
}
} // namespace

HillshadeImage::HillshadeImage(const glm::ivec2 origin, const glm::ivec2 maskSize, QImage pixels)
    : m_origin{origin}
    , m_maskSize{maskSize}
    , m_pixels{std::move(pixels)}
{}

HillshadeImage HillshadeImage::load(const QString &path)
{
    QImageReader reader(path, "png");
    const auto size = reader.size();
    if (size.isEmpty() || size.width() > 8192 || size.height() > 8192
        || static_cast<qint64>(size.width()) * size.height() > 32 * 1024 * 1024) {
        throw std::runtime_error("Could not read the hillshade PNG or its dimensions are too large");
    }
    const auto source = reader.read();
    if (source.size() != size || !source.hasAlphaChannel()) {
        throw std::runtime_error("Expected a hillshade PNG with an alpha channel");
    }
    const auto bounds = loadBounds(path, source);
    const auto rgba = source.convertToFormat(QImage::Format_RGBA8888);
    QImage packed(size, QImage::Format_Grayscale8);
    if (rgba.isNull() || packed.isNull()) {
        throw std::runtime_error("Could not allocate memory for the hillshade PNG");
    }
    // Store black shadows and white highlights in one channel, with 128 neutral.
    for (int y = 0; y < size.height(); ++y) {
        const auto *pixels = rgba.constScanLine(y);
        auto *output = packed.scanLine(y);
        for (int x = 0; x < size.width(); ++x) {
            const int alpha = pixels[4 * x + 3];
            const int signedAlpha = pixels[4 * x] < 128 ? -alpha : alpha;
            output[x] = static_cast<uchar>(std::clamp(128 + signedAlpha, 0, 255));
        }
    }
    return HillshadeImage{bounds.origin, bounds.roomCount + glm::ivec2{1}, std::move(packed)};
}

bool HillshadeImage::isExcludedSector(const RoomTerrainEnum terrain)
{
    switch (terrain) {
    case RoomTerrainEnum::UNDEFINED:
    case RoomTerrainEnum::INDOORS:
    case RoomTerrainEnum::CITY:
    case RoomTerrainEnum::UNDERWATER:
    case RoomTerrainEnum::TUNNEL:
    case RoomTerrainEnum::CAVERN:
        return true;
    case RoomTerrainEnum::FIELD:
    case RoomTerrainEnum::FOREST:
    case RoomTerrainEnum::HILLS:
    case RoomTerrainEnum::MOUNTAINS:
    case RoomTerrainEnum::SHALLOW:
    case RoomTerrainEnum::WATER:
    case RoomTerrainEnum::RAPIDS:
    case RoomTerrainEnum::ROAD:
    case RoomTerrainEnum::BRUSH:
        return false;
    }
    return true;
}

QImage HillshadeImage::makeGroundMask(const Map &foreground,
                                      const std::vector<glm::ivec2> &backgroundExcluded,
                                      const std::vector<glm::ivec2> &backgroundSurface) const
{
    const auto count = static_cast<size_t>(m_maskSize.x * m_maskSize.y);
    std::vector<uint8_t> coverage(count);
    std::vector<float> weights(count, 1.f);
    const auto index = [this](const int x, const int y) {
        return static_cast<size_t>(y * m_maskSize.x + x);
    };
    // Fade the overlay out around the four corners of each excluded room.
    constexpr int taper = 3;
    const auto exclude = [&](const glm::ivec2 coord) {
        if (coord.x < m_origin.x - taper - 1 || coord.y < m_origin.y - taper - 1
            || coord.x >= m_origin.x + m_maskSize.x + taper
            || coord.y >= m_origin.y + m_maskSize.y + taper) {
            return;
        }
        const auto local = coord - m_origin;
        for (int y = std::max(0, local.y - taper);
             y <= std::min(m_maskSize.y - 1, local.y + 1 + taper);
             ++y) {
            for (int x = std::max(0, local.x - taper);
                 x <= std::min(m_maskSize.x - 1, local.x + 1 + taper);
                 ++x) {
                const int dx = std::max({local.x - x, x - local.x - 1, 0});
                const int dy = std::max({local.y - y, y - local.y - 1, 0});
                const float distance = std::hypot(static_cast<float>(dx), static_cast<float>(dy));
                auto &weight = weights[index(x, y)];
                weight = std::min(weight, std::min(1.f, distance / taper));
            }
        }
    };
    const auto markCoverage = [&](const glm::ivec2 coord, const uint8_t layer) {
        if (coord.x >= m_origin.x && coord.y >= m_origin.y
            && coord.x < m_origin.x + m_maskSize.x - 1 && coord.y < m_origin.y + m_maskSize.y - 1) {
            const auto local = coord - m_origin;
            coverage[index(local.x, local.y)] |= layer;
        }
    };
    for (const auto id : foreground.getRooms()) {
        const auto room = foreground.getRoomHandle(id);
        const auto pos = room.getPosition();
        if (pos.z == 0) {
            markCoverage({pos.x, pos.y}, 1);
            if (isExcludedSector(room.getTerrainType())) {
                exclude({pos.x, pos.y});
            }
        }
    }
    for (const auto coord : backgroundExcluded) {
        exclude(coord);
    }

    for (const auto coord : backgroundSurface) {
        markCoverage(coord, 2);
    }

    QImage mask(m_maskSize.x, m_maskSize.y, QImage::Format_RGBA8888);
    if (mask.isNull()) {
        return {};
    }
    for (int y = 0; y < m_maskSize.y; ++y) {
        auto *row = mask.scanLine(y);
        for (int x = 0; x < m_maskSize.x; ++x) {
            const int border = std::min({x, y, m_maskSize.x - 1 - x, m_maskSize.y - 1 - y});
            const auto i = index(x, y);
            const float t = std::min(weights[i], std::min(1.f, static_cast<float>(border) / taper));
            const float weight = t * t * (3.f - 2.f * t);
            // Store the corner weight, foreground coverage and background coverage in G, B and A.
            row[4 * x] = 0;
            row[4 * x + 1] = static_cast<uchar>(std::lround(255.f * weight));
            row[4 * x + 2] = (coverage[i] & 1) ? 255 : 0;
            row[4 * x + 3] = (coverage[i] & 2) ? 255 : 0;
        }
    }
    return mask;
}

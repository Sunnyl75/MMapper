// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 The MMapper Authors

#include "../mapstorage/MapLoadHelper.h"
#include "BackgroundMapData.h"
#include "Filenames.h"
#include "RoadIndex.h"

#include <stdexcept>

#include <QDir>
#include <QFileInfo>

namespace backgroundmap {

Geometry loadGeometry(const QString &filename, const std::shared_ptr<ProgressCounter> &progress)
{
    auto source = MapSource::alloc(filename);
    auto storage = maploadhelper::detectAndCreateStorage(source, nullptr);
    storage->setProgressCounter(progress);
    auto data = storage->loadData();
    if (!data || data->rooms.empty()) {
        throw std::runtime_error("Background map contains no rooms");
    }
    return buildGeometry(data->rooms, *progress);
}

QStringList textureFiles(const QString &tileset, const QString &directory)
{
    QStringList result;
    const bool useForeground = tileset == QStringLiteral("foreground");
    const bool useCustom = tileset == QStringLiteral("custom") && !directory.isEmpty();
    const QDir root(directory);
    const auto add = [&](const QString &current) {
        if (useForeground) {
            result.push_back(current);
            return;
        }
        const auto name = QFileInfo(current).fileName();
        if (useCustom) {
            const auto nested = root.filePath(QStringLiteral("pixmaps/") + name);
            if (QFileInfo(nested).isFile()) {
                result.push_back(nested);
                return;
            }
            const auto direct = root.filePath(name);
            if (QFileInfo(direct).isFile()) {
                result.push_back(direct);
                return;
            }
        }
        result.push_back(QStringLiteral(":/pixmaps/") + name);
    };
    for (size_t i = 0; i < NUM_ROOM_TERRAIN_TYPES; ++i) {
        add(getPixmapFilename(static_cast<RoomTerrainEnum>(i)));
    }
    for (int i = 0; i < NUM_ROAD_INDICES; ++i) {
        add(getPixmapFilename(TaggedRoad{static_cast<RoadIndexMaskEnum>(i)}));
    }
    return result;
}

} // namespace backgroundmap

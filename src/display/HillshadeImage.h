#pragma once
// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 The MMapper Authors

#include "../map/mmapper2room.h"

#include <vector>

#include <glm/glm.hpp>

#include <QImage>
#include <QString>

class Map;

class NODISCARD HillshadeImage final
{
    glm::ivec2 m_origin;
    glm::ivec2 m_maskSize;
    QImage m_pixels;

    HillshadeImage(glm::ivec2 origin, glm::ivec2 maskSize, QImage pixels);

public:
    static HillshadeImage load(const QString &path);
    static bool isExcludedSector(RoomTerrainEnum terrain);
    QImage makeGroundMask(const Map &foreground,
                          const std::vector<glm::ivec2> &backgroundExcluded,
                          const std::vector<glm::ivec2> &backgroundSurface) const;

    glm::ivec2 origin() const { return m_origin; }
    const QImage &pixels() const { return m_pixels; }
};

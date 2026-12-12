#pragma once
// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 The MMapper Authors

#include "../map/ExitDirection.h"
#include "../map/RoomHandle.h"
#include "../map/RoomIdSet.h"
#include "../map/roomid.h"

#include <array>
#include <functional>
#include <optional>
#include <set>
#include <tuple>

#include <glm/glm.hpp>

class Map;

struct NODISCARD HighlightedConnection final
{
    ExternalRoomId source{0};
    ExternalRoomId target{0};
    ExitDirEnum direction = ExitDirEnum::UNKNOWN;
    bool oneway = false;

    struct NODISCARD Resolved final
    {
        RoomHandle source;
        RoomHandle target;
        ExitDirEnum direction;
        bool oneway;

        NODISCARD bool hasValidExitFlags() const;
        NODISCARD std::array<glm::vec3, 2> endpoints() const;
    };

    NODISCARD static std::optional<HighlightedConnection> fromOutgoing(const RoomHandle &source,
                                                                       ExitDirEnum direction,
                                                                       const RoomHandle &target);
    NODISCARD std::optional<Resolved> resolve(const Map &map) const;

    NODISCARD bool operator<(const HighlightedConnection &other) const
    {
        return std::tie(source, target, direction, oneway)
               < std::tie(other.source, other.target, other.direction, other.oneway);
    }
    NODISCARD bool operator==(const HighlightedConnection &) const = default;
};

// Canvas-owned session state. Store IDs rather than retaining old map snapshots.
class NODISCARD ConnectionHighlights final
{
    std::set<HighlightedConnection> m_connections;

public:
    void toggle(const HighlightedConnection &connection);
    void clear() { m_connections.clear(); }
    void removeMissing(const Map &map);
    NODISCARD const auto &get() const { return m_connections; }
};

using ConnectionEndpointProjector = std::function<std::optional<glm::vec3>(glm::vec3)>;

NODISCARD std::optional<HighlightedConnection> findConnectionEndpoint(
    const Map &map,
    const RoomIdSet &nearbyRooms,
    int layer,
    glm::vec2 mouse,
    const ConnectionEndpointProjector &project,
    float radius = 7.f);

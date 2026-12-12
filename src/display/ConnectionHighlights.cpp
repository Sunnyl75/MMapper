// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 The MMapper Authors

#include "ConnectionHighlights.h"

#include "../map/Map.h"
#include "ConnectionLineBuilder.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

#include <glm/gtx/norm.hpp>

NODISCARD static float endpointDistanceSquared(const glm::vec2 point,
                                               const std::array<glm::vec2, 3> &triangle)
{
    const auto cross = [](const glm::vec2 a, const glm::vec2 b) { return a.x * b.y - a.y * b.x; };
    const auto a = triangle[0];
    const auto b = triangle[1];
    const auto c = triangle[2];
    if (std::abs(cross(b - a, c - a)) > 1e-6f) {
        const float x = cross(b - a, point - a);
        const float y = cross(c - b, point - b);
        const float z = cross(a - c, point - c);
        if ((x >= 0.f && y >= 0.f && z >= 0.f) || (x <= 0.f && y <= 0.f && z <= 0.f)) {
            return 0.f;
        }
    }
    float distance = std::numeric_limits<float>::infinity();
    for (size_t i = 0; i < triangle.size(); ++i) {
        const auto start = triangle[i];
        const auto delta = triangle[(i + 1) % triangle.size()] - start;
        const auto lengthSquared = glm::length2(delta);
        const auto t = lengthSquared > 1e-6f
                           ? std::clamp(glm::dot(point - start, delta) / lengthSquared, 0.f, 1.f)
                           : 0.f;
        distance = std::min(distance, glm::length2(point - (start + t * delta)));
    }
    return distance;
}

std::optional<HighlightedConnection> HighlightedConnection::fromOutgoing(
    const RoomHandle &sourceRoom, const ExitDirEnum dir, const RoomHandle &targetRoom)
{
    const auto &exit = sourceRoom.getExit(dir);
    if (!exit.containsOut(targetRoom.getId())) {
        return std::nullopt;
    }
    const bool twoway = targetRoom.getExit(opposite(dir)).containsOut(sourceRoom.getId())
                        && exit.containsIn(targetRoom.getId());
    const auto a = sourceRoom.getPosition();
    const auto b = targetRoom.getPosition();
    if (twoway && isNESW(dir) && b == a + exitDir(dir)) {
        // Ordinary adjacent cardinal exits have no separately drawn arrow.
        return std::nullopt;
    }
    HighlightedConnection result{sourceRoom.getIdExternal(),
                                 targetRoom.getIdExternal(),
                                 dir,
                                 !twoway};
    if (twoway
        && (result.target < result.source
            || (result.target == result.source && opposite(dir) < dir))) {
        std::swap(result.source, result.target);
        result.direction = opposite(dir);
    }
    return result;
}

std::optional<HighlightedConnection::Resolved> HighlightedConnection::resolve(const Map &map) const
{
    const auto a = map.findRoomHandle(source);
    const auto b = map.findRoomHandle(target);
    if (!a || !b) {
        return std::nullopt;
    }
    const auto current = fromOutgoing(a, direction, b);
    if (!current || *current != *this) {
        return std::nullopt;
    }
    return Resolved{a, b, direction, oneway};
}

bool HighlightedConnection::Resolved::hasValidExitFlags() const
{
    return source.getExit(direction).exitIsExit()
           && (oneway || target.getExit(opposite(direction)).exitIsExit());
}

std::array<glm::vec3, 2> HighlightedConnection::Resolved::endpoints() const
{
    const auto a = source.getPosition();
    const auto b = target.getPosition();
    const auto delta = b.to_vec3() - a.to_vec3();
    const bool neighbours = a.z == b.z && std::abs(a.x - b.x) + std::abs(a.y - b.y) == 1;
    std::vector<glm::vec3> points;
    ConnectionLineBuilder builder{points};
    builder.drawConnLineStart(direction, neighbours, static_cast<float>(a.z));
    if (oneway) {
        builder.drawConnLineEnd1Way(opposite(direction), delta.x, delta.y, static_cast<float>(b.z));
    } else {
        builder.drawConnLineEnd2Way(opposite(direction),
                                    neighbours,
                                    delta.x,
                                    delta.y,
                                    static_cast<float>(b.z));
    }
    const glm::vec3 offset{static_cast<float>(a.x), static_cast<float>(a.y), 0.f};
    return {points.front() + offset, points.back() + offset};
}

void ConnectionHighlights::toggle(const HighlightedConnection &connection)
{
    if (m_connections.erase(connection) == 0) {
        m_connections.insert(connection);
    }
}

void ConnectionHighlights::removeMissing(const Map &map)
{
    std::erase_if(m_connections,
                  [&map](const auto &connection) { return !connection.resolve(map); });
}

std::optional<HighlightedConnection> findConnectionEndpoint(
    const Map &map,
    const RoomIdSet &nearbyRooms,
    const int layer,
    const glm::vec2 mouse,
    const ConnectionEndpointProjector &project,
    const float radius)
{
    std::set<HighlightedConnection> candidates;
    const auto add = [&candidates](const RoomHandle &a, const ExitDirEnum dir, const RoomHandle &b) {
        if (const auto connection = HighlightedConnection::fromOutgoing(a, dir, b)) {
            candidates.insert(*connection);
        }
    };
    for (const RoomId id : nearbyRooms) {
        const auto room = map.findRoomHandle(id);
        if (!room || room.getPosition().z != layer) {
            continue;
        }
        for (const auto dir : ALL_EXITS7) {
            const auto &exit = room.getExit(dir);
            for (const auto targetId : exit.getOutgoingSet()) {
                add(room, dir, map.getRoomHandle(targetId));
            }
            // Also allow clicking the destination of a one-way connection.
            for (const auto sourceId : exit.getIncomingSet()) {
                const auto sourceRoom = map.getRoomHandle(sourceId);
                for (const auto sourceDir : ALL_EXITS7) {
                    if (sourceRoom.getExit(sourceDir).containsOut(id)) {
                        add(sourceRoom, sourceDir, room);
                    }
                }
            }
        }
    }
    std::optional<HighlightedConnection> nearest;
    float distanceSquared = std::numeric_limits<float>::infinity();
    for (const auto &candidate : candidates) {
        const auto resolved = candidate.resolve(map);
        if (!resolved) {
            continue;
        }
        const auto endpoints = resolved->endpoints();
        for (size_t i = 0; i < endpoints.size(); ++i) {
            const auto endpoint = endpoints[i];
            if (static_cast<int>(endpoint.z) != layer) {
                continue;
            }
            const auto dir = i == 0 ? resolved->direction : opposite(resolved->direction);
            std::array<glm::vec3, 3> shape{endpoint, endpoint, endpoint};
            if (isNESW(dir) && (!resolved->oneway || i == 1)) {
                // The exact arrowhead triangle, rather than a growing circular
                // hit area that could pick an adjacent exit at high zoom.
                const auto normal = exitDir(dir).to_vec3();
                const glm::vec3 side{-normal.y, normal.x, 0.f};
                shape = {endpoint + side * 0.07f, endpoint - side * 0.07f, endpoint - normal * 0.2f};
            } else if ((dir == ExitDirEnum::UNKNOWN && (!resolved->oneway || i == 1))
                       || (i == 1 && resolved->oneway && isUpDown(dir))) {
                const auto room = i == 0 ? resolved->source : resolved->target;
                const auto origin = room.getPosition().to_vec3();
                shape = {origin + glm::vec3{0.5f, 0.5f, 0.f},
                         origin + glm::vec3{0.55f, 0.3f, 0.f},
                         origin + glm::vec3{0.7f, 0.45f, 0.f}};
            }
            std::array<glm::vec2, 3> screenShape;
            bool visible = true;
            for (size_t vertex = 0; vertex < shape.size(); ++vertex) {
                if (const auto projected = project(shape[vertex])) {
                    screenShape[vertex] = glm::vec2{*projected};
                } else {
                    visible = false;
                    break;
                }
            }
            if (visible) {
                const float distance = endpointDistanceSquared(mouse, screenShape);
                if (distance <= radius * radius && distance < distanceSquared) {
                    distanceSquared = distance;
                    nearest = candidate;
                }
            }
        }
    }
    return nearest;
}

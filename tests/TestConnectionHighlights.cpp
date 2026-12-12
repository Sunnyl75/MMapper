// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 The MMapper Authors

#include "../src/display/ConnectionHighlights.h"
#include "../src/global/progresscounter.h"
#include "../src/map/Map.h"

#include <QtTest/QtTest>

class TestConnectionHighlights final : public QObject
{
    Q_OBJECT

private:
    static Map example(const bool adjacent = false, const bool crossLayer = false)
    {
        std::vector<ExternalRawRoom> rooms(3);
        for (size_t i = 0; i < rooms.size(); ++i) {
            rooms[i].setId(ExternalRoomId{static_cast<uint32_t>((i + 1) * 10)});
            rooms[i].setName(RoomName{"Test room"});
            rooms[i].status = RoomStatusEnum::Permanent;
        }
        rooms[0].setPosition(Coordinate{0, 0, 0});
        rooms[1].setPosition(adjacent ? Coordinate{1, 0, 0} : Coordinate{12, 4, crossLayer ? 1 : 0});
        rooms[2].setPosition(Coordinate{20, 8, 0});
        const auto link = [](ExternalRawRoom &a, const ExitDirEnum dir, const ExternalRawRoom &b) {
            auto &exit = a.getExit(dir);
            exit.setExitFlags(ExitFlags{ExitFlagEnum::EXIT});
            exit.outgoing.insert(b.getId());
        };
        link(rooms[0], ExitDirEnum::EAST, rooms[1]);
        link(rooms[1], ExitDirEnum::WEST, rooms[0]);
        link(rooms[0], ExitDirEnum::NORTH, rooms[2]);
        ProgressCounter pc;
        return Map::fromRooms(pc, rooms, {}).modified;
    }

    static std::optional<glm::vec3> project(const glm::vec3 p)
    {
        return glm::vec3{p.x * 32.f, p.y * 32.f, p.z};
    }

private slots:
    void eitherEndAndMultipleHighlights()
    {
        const auto map = example();
        const auto a = map.getRoomHandle(ExternalRoomId{10});
        const auto b = map.getRoomHandle(ExternalRoomId{20});
        const auto c = map.getRoomHandle(ExternalRoomId{30});
        const auto forward = HighlightedConnection::fromOutgoing(a, ExitDirEnum::EAST, b);
        const auto reverse = HighlightedConnection::fromOutgoing(b, ExitDirEnum::WEST, a);
        const auto another = HighlightedConnection::fromOutgoing(a, ExitDirEnum::NORTH, c);
        QVERIFY(forward && reverse && another);
        QVERIFY(*forward == *reverse);
        ConnectionHighlights highlights;
        highlights.toggle(*forward);
        highlights.toggle(*another);
        QCOMPARE(highlights.get().size(), size_t{2});
        highlights.toggle(*reverse);
        QCOMPARE(highlights.get().size(), size_t{1});
        QVERIFY(highlights.get().contains(*another));
        highlights.toggle(*another);
        QVERIFY(highlights.get().empty());
    }

    void destinationOfOneWayConnection()
    {
        const auto map = example();
        const auto a = map.getRoomHandle(ExternalRoomId{10});
        const auto c = map.getRoomHandle(ExternalRoomId{30});
        const auto connection = HighlightedConnection::fromOutgoing(a, ExitDirEnum::NORTH, c);
        QVERIFY(connection && connection->oneway);
        const auto endpoints = connection->resolve(map)->endpoints();
        RoomIdSet nearby;
        nearby.insert(c.getId());
        const auto picked = findConnectionEndpoint(map,
                                                   nearby,
                                                   0,
                                                   glm::vec2{*project(endpoints[1])},
                                                   project);
        QVERIFY(picked && *picked == *connection);
        QVERIFY(!findConnectionEndpoint(map,
                                        nearby,
                                        0,
                                        glm::vec2{*project(endpoints[1])} + glm::vec2{20.f},
                                        project));
        QVERIFY(!findConnectionEndpoint(map, nearby, 1, glm::vec2{*project(endpoints[1])}, project));
    }

    void crossLayerEndpoint()
    {
        const auto map = example(false, true);
        const auto a = map.getRoomHandle(ExternalRoomId{10});
        const auto b = map.getRoomHandle(ExternalRoomId{20});
        const auto connection = HighlightedConnection::fromOutgoing(a, ExitDirEnum::EAST, b);
        QVERIFY(connection);
        const auto endpoints = connection->resolve(map)->endpoints();
        RoomIdSet nearby;
        nearby.insert(b.getId());
        const auto picked = findConnectionEndpoint(map,
                                                   nearby,
                                                   1,
                                                   glm::vec2{*project(endpoints[1])},
                                                   project);
        QVERIFY(picked && *picked == *connection);
        const auto clipped = [](glm::vec3) -> std::optional<glm::vec3> { return std::nullopt; };
        QVERIFY(!findConnectionEndpoint(map, nearby, 1, glm::vec2{*project(endpoints[1])}, clipped));
    }

    void ordinaryExitsAreNotClickTargets()
    {
        const auto map = example(true);
        const auto a = map.getRoomHandle(ExternalRoomId{10});
        const auto b = map.getRoomHandle(ExternalRoomId{20});
        QVERIFY(!HighlightedConnection::fromOutgoing(a, ExitDirEnum::EAST, b));
        QVERIFY(!HighlightedConnection::fromOutgoing(b, ExitDirEnum::WEST, a));
    }

    void zoomedArrowheadIsClickable()
    {
        const auto map = example();
        const auto a = map.getRoomHandle(ExternalRoomId{10});
        const auto b = map.getRoomHandle(ExternalRoomId{20});
        const auto connection = HighlightedConnection::fromOutgoing(a, ExitDirEnum::EAST, b);
        QVERIFY(connection);
        RoomIdSet nearby;
        nearby.insert(a.getId());
        const auto zoomed = [](const glm::vec3 p) -> std::optional<glm::vec3> {
            return glm::vec3{p.x * 256.f, p.y * 256.f, p.z};
        };
        const auto port = connection->resolve(map)->endpoints()[0];
        const auto tip = port - glm::vec3{0.2f, 0.f, 0.f};
        const auto picked = findConnectionEndpoint(map, nearby, 0, glm::vec2{*zoomed(tip)}, zoomed);
        QVERIFY(picked && *picked == *connection);
    }

    void sessionAndMissingConnections()
    {
        const auto map = example();
        const auto connection
            = HighlightedConnection::fromOutgoing(map.getRoomHandle(ExternalRoomId{10}),
                                                  ExitDirEnum::EAST,
                                                  map.getRoomHandle(ExternalRoomId{20}));
        QVERIFY(connection);
        ConnectionHighlights highlights;
        highlights.toggle(*connection);
        highlights.removeMissing(map);
        QCOMPARE(highlights.get().size(), size_t{1});
        ConnectionHighlights freshSession;
        QVERIFY(freshSession.get().empty());
        highlights.removeMissing(Map{});
        QVERIFY(highlights.get().empty());
        highlights.toggle(*connection);
        highlights.clear();
        QVERIFY(highlights.get().empty());
    }
};

QTEST_GUILESS_MAIN(TestConnectionHighlights)
#include "TestConnectionHighlights.moc"

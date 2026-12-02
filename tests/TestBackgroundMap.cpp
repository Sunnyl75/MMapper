// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 The MMapper Authors

#include "../src/configuration/configuration.h"
#include "../src/display/BackgroundMapData.h"
#include "../src/display/HillshadeImage.h"
#include "../src/display/RoadIndex.h"
#include "../src/global/progresscounter.h"
#include "../src/preferences/BackgroundMapPage.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include <glm/gtc/matrix_transform.hpp>

#include <QApplication>
#include <QCheckBox>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QSettings>
#include <QSlider>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

namespace {
ExternalRawRoom room(const uint32_t id,
                     const Coordinate pos,
                     const RoomTerrainEnum terrain = RoomTerrainEnum::FIELD)
{
    ExternalRawRoom result;
    result.id = ExternalRoomId{id};
    result.status = RoomStatusEnum::Permanent;
    result.setPosition(pos);
    result.setTerrainType(terrain);
    return result;
}
} // namespace

class TestBackgroundMap final : public QObject
{
    Q_OBJECT

private slots:
    void coordinatesAndIndependentGeometry()
    {
        ProgressCounter pc;
        auto rooms = std::vector{room(0, Coordinate{-1, -65, 0}), room(1, Coordinate{64, 63, 2})};
        auto geometry = backgroundmap::buildGeometry(rooms, pc);
        QCOMPARE(geometry.size(), size_t{2});
        const auto &negative = geometry.at({0, -1, -2}).front().vertTexCol;
        QCOMPARE(negative.x, -1);
        QCOMPARE(negative.y, -65);
        QCOMPARE(negative.z, 0);
        QCOMPARE(geometry.at({2, 1, 0}).front().vertTexCol.z, 2);
        // A foreground/source object changing does not mutate cached geometry.
        rooms[0].setPosition(Coordinate{500, 500, 0});
        QCOMPARE(geometry.at({0, -1, -2}).front().vertTexCol.x, -1);
    }

    void directionalRoads()
    {
        ProgressCounter pc;
        auto road = room(0, Coordinate{0, 0, 0}, RoomTerrainEnum::ROAD);
        road.getExit(ExitDirEnum::NORTH).setExitFlags(ExitFlagEnum::EXIT | ExitFlagEnum::ROAD);
        road.getExit(ExitDirEnum::EAST).setExitFlags(ExitFlagEnum::EXIT | ExitFlagEnum::ROAD);
        const auto geometry = backgroundmap::buildGeometry({road}, pc);
        const auto mask = getRoadIndex(ExitDirEnum::NORTH) | getRoadIndex(ExitDirEnum::EAST);
        QCOMPARE(geometry.begin()->second.front().vertTexCol.w & 255,
                 backgroundmap::ROAD_TEXTURE_OFFSET + static_cast<int>(mask));
    }

    void rejectsOverlappingRoomsAndHonorsCancellation()
    {
        ProgressCounter pc;
        const auto rooms = std::vector{room(0, Coordinate{1, 1, 0}), room(1, Coordinate{1, 1, 0})};
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,
                                 static_cast<void>(backgroundmap::buildGeometry(rooms, pc)));
        ProgressCounter canceled;
        canceled.requestCancel();
        QVERIFY_THROWS_EXCEPTION(ProgressCanceledException,
                                 static_cast<void>(backgroundmap::buildGeometry(rooms, canceled)));
    }

    void shadowOnlyOnExposedEdges()
    {
        ProgressCounter pc;
        const auto pair = Map::fromRooms(pc,
                                         {room(0, Coordinate{0, 0, 1}),
                                          room(1, Coordinate{1, 0, 1})},
                                         {});
        const auto map = pair.modified;
        const auto shadow = backgroundmap::buildShadow(map, pc);
        QCOMPARE(shadow.size(), size_t{1});
        QCOMPARE(shadow.at(1).size(), size_t{24}); // Six outer edges, no shared-edge seam.
        QVERIFY(std::all_of(shadow.at(1).begin(), shadow.at(1).end(), [](const ColorVert &v) {
            return std::abs(v.vert.z - 1.f) < .001f;
        }));
        QVERIFY(map.isSamePointer(pair.modified));
        QCOMPARE(map.getRoomsCount(), size_t{2});
    }

    void chunkCullingUsesWorldCoordinates()
    {
        const auto projection = glm::ortho(-1.f, 65.f, -1.f, 65.f, -3.f, 3.f);
        QVERIFY(backgroundmap::isChunkVisible({0, 0, 0}, projection));
        QVERIFY(backgroundmap::isChunkVisible({0, -1, -1}, projection));
        QVERIFY(!backgroundmap::isChunkVisible({0, 2, 0}, projection));
        QVERIFY(!backgroundmap::isChunkVisible({4, 0, 0}, projection));
        // Layer 2 is still in view: projection already handles layer spacing.
        QVERIFY(backgroundmap::isChunkVisible({2, 0, 0}, projection));
        const auto highView = glm::ortho(-1.f, 65.f, -1.f, 65.f, -4.f, -2.f);
        QVERIFY(!backgroundmap::isChunkVisible({0, 0, 0}, highView));
        const auto lowView = glm::ortho(-1.f, 65.f, -1.f, 65.f, 2.f, 4.f);
        QVERIFY(!backgroundmap::isChunkVisible({0, 0, 0}, lowView));
    }

    void tileImagesAreCachedAndSofteningIsOptional()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto path = directory.filePath("tile.png");
        QImage original(64, 64, QImage::Format_ARGB32);
        original.fill(Qt::red);
        for (int y = 0; y < 64; ++y) {
            for (int x = 32; x < 64; ++x) {
                original.setPixelColor(x, y, Qt::blue);
            }
        }
        QVERIFY(original.save(path));
        ProgressCounter pc;
        const auto sharp = backgroundmap::loadTextures({path}, false, pc);
        const auto soft = backgroundmap::loadTextures({path}, true, pc);
        QCOMPARE(sharp[0].pixelColor(31, 32), QColor(Qt::red));
        QVERIFY(soft[0].pixelColor(31, 32).blue() > 0);
        original.fill(Qt::green);
        QVERIFY(original.save(path));
        QCOMPARE(sharp[0].pixelColor(31, 32), QColor(Qt::red));
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,
                                 static_cast<void>(
                                     backgroundmap::loadTextures({path + "missing"}, false, pc)));
    }

    void opacityDoesNotInvalidateBackgroundContent()
    {
        auto &canvas = setConfig().canvas;
        canvas.backgroundMapOpacity.set(40);
        canvas.terrainHillshadeOpacity.set(35);
        ChangeMonitor::Lifetime lifetime;
        int opacityChanges = 0;
        int contentChanges = 0;
        canvas.backgroundMapOpacity.registerChangeCallback(lifetime, [&]() { ++opacityChanges; });
        const auto contentChanged = [&]() { ++contentChanges; };
        canvas.backgroundMapFile.registerChangeCallback(lifetime, contentChanged);
        canvas.backgroundMapTileset.registerChangeCallback(lifetime, contentChanged);
        canvas.backgroundMapTilesDirectory.registerChangeCallback(lifetime, contentChanged);
        canvas.backgroundMapSoften.registerChangeCallback(lifetime, contentChanged);
        canvas.backgroundMapReload.registerChangeCallback(lifetime, contentChanged);
        BackgroundMapPage page(nullptr);
        page.slot_loadConfig();
        QCOMPARE(opacityChanges, 0);
        QCOMPARE(contentChanges, 0);
        auto *slider = page.findChild<QSlider *>("backgroundMapOpacity");
        QVERIFY(slider);
        slider->setValue(0);
        QCOMPARE(canvas.backgroundMapOpacity.get(), 0);
        slider->setValue(100);
        QCOMPARE(canvas.backgroundMapOpacity.get(), 100);
        QCOMPARE(opacityChanges, 2);
        auto *hillshade = page.findChild<QSlider *>("terrainHillshadeOpacity");
        QVERIFY(hillshade);
        QCOMPARE(hillshade->value(), 35);
        hillshade->setValue(75);
        QCOMPARE(canvas.terrainHillshadeOpacity.get(), 75);
        auto *black = page.findChild<QSlider *>("hillshadeBlackPoint");
        auto *white = page.findChild<QSlider *>("hillshadeWhitePoint");
        QVERIFY(black);
        QVERIFY(white);
        QCOMPARE(black->minimum(), 0);
        QCOMPARE(black->maximum(), 49);
        QCOMPARE(white->minimum(), 51);
        QCOMPARE(white->maximum(), 100);
        black->setValue(12);
        white->setValue(83);
        QCOMPARE(black->parentWidget()->findChild<QLabel *>()->text(), QStringLiteral("12%"));
        QCOMPARE(white->parentWidget()->findChild<QLabel *>()->text(), QStringLiteral("83%"));
        QCOMPARE(canvas.hillshadeBlackPoint.get(), 12);
        QCOMPARE(canvas.hillshadeWhitePoint.get(), 83);
        auto *image = page.findChild<QLineEdit *>("hillshadeImageFile");
        QVERIFY(image);
        image->setText(QStringLiteral("  /maps/arda.hillshade.png "));
        QVERIFY(QMetaObject::invokeMethod(image, "editingFinished"));
        QCOMPARE(canvas.hillshadeImageFile.get(), QStringLiteral("/maps/arda.hillshade.png"));
        QCOMPARE(contentChanges, 0);
    }

    void loadsAlignedHillshadeWithoutHeightData()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto filename = directory.filePath("sample.hillshade.png");
        QImage image(24, 24, QImage::Format_RGBA8888);
        image.fill(Qt::transparent);
        image.setPixelColor(0, 0, QColor{0, 0, 0, 100});
        image.setPixelColor(1, 0, QColor{255, 255, 255, 60});
        QVERIFY(image.save(filename));

        QVERIFY_THROWS_EXCEPTION(std::runtime_error,
                                 static_cast<void>(HillshadeImage::load(filename)));
        QFile world(directory.filePath("sample.hillshade.pgw"));
        QVERIFY(world.open(QIODevice::WriteOnly));
        world.write("0.5\n0\n0\n-0.5\n-4.75\n3.75\n");
        world.close();

        const auto hillshade = HillshadeImage::load(filename);
        QCOMPARE(hillshade.origin().x, -5);
        QCOMPARE(hillshade.origin().y, -8);
        const auto &packed = hillshade.pixels();
        QCOMPARE(packed.size(), QSize(24, 24));
        QCOMPARE(packed.constScanLine(0)[0], uchar{28});
        QCOMPARE(packed.constScanLine(0)[1], uchar{188});
        QCOMPARE(packed.constScanLine(0)[2], uchar{128});

        QVERIFY(world.open(QIODevice::WriteOnly | QIODevice::Truncate));
        world.write("0.5\n0\n0\n-0.5\n-4.5\n3.75\n");
        world.close();
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,
                                 static_cast<void>(HillshadeImage::load(filename)));

        QVERIFY(world.remove());
        image.setText(QStringLiteral("MUME geotransform"), QStringLiteral("-5,0.5,0,4,0,-0.5"));
        QVERIFY(image.save(filename));
        const auto embedded = HillshadeImage::load(filename);
        QCOMPARE(embedded.origin().x, hillshade.origin().x);
        QCOMPARE(embedded.origin().y, hillshade.origin().y);
        QCOMPARE(embedded.pixels(), hillshade.pixels());

        QVERIFY(world.open(QIODevice::WriteOnly));
        world.write("0.5\n0\n0\n-0.5\n-2.75\n3.75\n");
        world.close();
        QCOMPARE(HillshadeImage::load(filename).origin().x, -5);

        image.setText(QStringLiteral("MUME geotransform"), QStringLiteral("-5,0.5,0,4,0,0.5"));
        QVERIFY(image.save(filename));
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,
                                 static_cast<void>(HillshadeImage::load(filename)));
    }

    void hillshadeMaskFadesAroundExcludedRoomsAndTracksBothMaps()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto filename = directory.filePath("sample.png");
        QImage image(50, 50, QImage::Format_RGBA8888);
        image.fill(Qt::transparent);
        QVERIFY(image.save(filename));
        QFile world(directory.filePath("sample.pgw"));
        QVERIFY(world.open(QIODevice::WriteOnly));
        world.write("0.4\n0\n0\n-0.4\n0.2\n19.8\n");
        world.close();
        const auto hillshade = HillshadeImage::load(filename);

        ProgressCounter pc;
        const auto map = Map::fromRooms(pc,
                                        {room(0, Coordinate{3, 3, 0}, RoomTerrainEnum::CITY),
                                         room(1, Coordinate{9, 3, 0}, RoomTerrainEnum::INDOORS),
                                         room(2, Coordinate{3, 9, 0}, RoomTerrainEnum::TUNNEL),
                                         room(3, Coordinate{9, 9, 0}, RoomTerrainEnum::CAVERN),
                                         room(4, Coordinate{7, 3, -1}, RoomTerrainEnum::INDOORS),
                                         room(5, Coordinate{7, 3, 0}, RoomTerrainEnum::FOREST)},
                                        {})
                             .modified;
        const auto mask = hillshade.makeGroundMask(map, {{5, 11}}, {{3, 3}, {15, 6}});
        QCOMPARE(mask.size(), QSize(21, 21));
        for (const auto pos : {glm::ivec2{3, 3},
                               glm::ivec2{9, 3},
                               glm::ivec2{3, 9},
                               glm::ivec2{9, 9},
                               glm::ivec2{5, 11}}) {
            for (int y = pos.y; y <= pos.y + 1; ++y) {
                for (int x = pos.x; x <= pos.x + 1; ++x) {
                    QCOMPARE(mask.pixelColor(x, y).green(), 0);
                }
            }
        }
        QVERIFY(mask.pixelColor(7, 3).green() > 0);
        QVERIFY(mask.pixelColor(7, 3).green() < 255);
        QCOMPARE(mask.pixelColor(15, 6).green(), 255);
        QCOMPARE(mask.pixelColor(0, 6).green(), 0);
        QCOMPARE(mask.pixelColor(3, 3).blue(), 255);
        QCOMPARE(mask.pixelColor(3, 3).alpha(), 255);
        QCOMPARE(mask.pixelColor(7, 3).blue(), 255);
        QCOMPARE(mask.pixelColor(7, 3).alpha(), 0);
        QCOMPARE(mask.pixelColor(15, 6).blue(), 0);
        QCOMPARE(mask.pixelColor(15, 6).alpha(), 255);
        QCOMPARE(mask.pixelColor(13, 10).blue(), 0);
        QCOMPARE(mask.pixelColor(13, 10).alpha(), 0);
    }

    void preferencesRoundTripAndClamp()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        QSettings settings(directory.filePath("settings.ini"), QSettings::IniFormat);
        auto &config = setConfig();
        config.readFrom(settings);
        QCOMPARE(config.canvas.terrainHillshadeOpacity.get(), 70);
        QCOMPARE(config.canvas.hillshadeBlackPoint.get(), 0);
        QCOMPARE(config.canvas.hillshadeWhitePoint.get(), 100);
        QCOMPARE(config.canvas.backgroundMapColor.get(), QColor(Qt::black));
        const auto normalColor = config.canvas.backgroundColor.getColor().getQColor();
        config.canvas.backgroundMapEnabled.set(true);
        config.canvas.backgroundMapFile.set(QStringLiteral("/maps/background.mm2xml"));
        config.canvas.backgroundMapTileset.set(QStringLiteral("custom"));
        config.canvas.backgroundMapTilesDirectory.set(QStringLiteral("/tiles/background"));
        config.canvas.backgroundMapOpacity.set(37);
        config.canvas.backgroundMapColor.set(QColor(QStringLiteral("#123456")));
        config.canvas.backgroundMapSoften.set(false);
        config.canvas.backgroundMapShadow.set(false);
        config.canvas.hillshadeImageFile.set(QStringLiteral("/maps/fitted.png"));
        config.canvas.terrainHillshadeOpacity.set(51);
        config.canvas.hillshadeBlackPoint.set(12);
        config.canvas.hillshadeWhitePoint.set(83);
        config.writeTo(settings);
        config.canvas.backgroundMapFile.set({});
        config.canvas.hillshadeImageFile.set({});
        config.canvas.terrainHillshadeOpacity.set(0);
        config.canvas.backgroundMapOpacity.set(0);
        config.canvas.backgroundMapColor.set(Qt::black);
        config.readFrom(settings);
        QCOMPARE(config.canvas.backgroundMapFile.get(), QStringLiteral("/maps/background.mm2xml"));
        QCOMPARE(config.canvas.backgroundMapTileset.get(), QStringLiteral("custom"));
        QCOMPARE(config.canvas.backgroundMapOpacity.get(), 37);
        QCOMPARE(config.canvas.backgroundMapColor.get(), QColor(QStringLiteral("#123456")));
        QCOMPARE(config.canvas.backgroundColor.getColor().getQColor(), normalColor);
        QVERIFY(config.canvas.backgroundMapEnabled.get());
        QVERIFY(!config.canvas.backgroundMapSoften.get());
        QVERIFY(!config.canvas.backgroundMapShadow.get());
        QCOMPARE(config.canvas.hillshadeImageFile.get(), QStringLiteral("/maps/fitted.png"));
        QCOMPARE(config.canvas.terrainHillshadeOpacity.get(), 51);
        QCOMPARE(config.canvas.hillshadeBlackPoint.get(), 12);
        QCOMPARE(config.canvas.hillshadeWhitePoint.get(), 83);
        settings.remove("Canvas/HILLSHADE_IMAGE_FILE");
        settings.setValue("Canvas/TERRAIN_HILLSHADE_OPACITY", -1);
        settings.setValue("Canvas/HILLSHADE_WHITE_POINT", 30);
        settings.setValue("Canvas/BACKGROUND_MAP_OPACITY", 300);
        settings.setValue("Canvas/BACKGROUND_MAP_TILESET", "invalid");
        settings.setValue("Canvas/BACKGROUND_MAP_COLOR", "invalid");
        config.readFrom(settings);
        QCOMPARE(config.canvas.backgroundMapOpacity.get(), 100);
        QVERIFY(config.canvas.hillshadeImageFile.get().isEmpty());
        QCOMPARE(config.canvas.terrainHillshadeOpacity.get(), 0);
        QCOMPARE(config.canvas.hillshadeWhitePoint.get(), 51);
        QCOMPARE(config.canvas.backgroundMapColor.get(), QColor(Qt::black));
        QCOMPARE(config.canvas.backgroundMapTileset.get(), QStringLiteral("builtin"));
    }
};

int main(int argc, char **argv)
{
    setEnteredMain();
    QApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setOrganizationName(QStringLiteral("MMapperTests"));
    QCoreApplication::setApplicationName(QStringLiteral("BackgroundMap"));
    TestBackgroundMap test;
    return QTest::qExec(&test, argc, argv);
}

#include "TestBackgroundMap.moc"

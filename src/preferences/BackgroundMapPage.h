#pragma once
// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 The MMapper Authors

#include "../global/macros.h"

#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSlider;

class NODISCARD_QOBJECT BackgroundMapPage final : public QWidget
{
    Q_OBJECT

private:
    QCheckBox *m_enabled = nullptr;
    QLineEdit *m_file = nullptr;
    QComboBox *m_tileset = nullptr;
    QWidget *m_directoryRow = nullptr;
    QLineEdit *m_directory = nullptr;
    QSlider *m_opacity = nullptr;
    QLabel *m_percent = nullptr;
    QPushButton *m_color = nullptr;
    QCheckBox *m_soften = nullptr;
    QCheckBox *m_shadow = nullptr;
    QLineEdit *m_hillshadeFile = nullptr;
    struct PercentageControl final
    {
        QSlider *slider = nullptr;
        QLabel *label = nullptr;

        void load(int value) const;
    };
    PercentageControl m_hillshadeOpacity;
    PercentageControl m_hillshadeBlack;
    PercentageControl m_hillshadeWhite;

public:
    explicit BackgroundMapPage(QWidget *parent);

public slots:
    void slot_loadConfig();

private:
    void browseMap();
    void browseTiles();
    void browseHillshade();
    void selectHillshade(const QString &filename);
    void updateColorButton();
    void selectMap(const QString &filename);
};

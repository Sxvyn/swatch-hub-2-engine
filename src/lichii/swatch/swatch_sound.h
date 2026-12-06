// SPDX-FileCopyrightText: Copyright 2026 Swatch Hub 2 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Home's menu sounds and background music. The sounds and the built-in music track are
// synthesized when first needed (no audio files ship with Swatch Hub 2); players can also pick
// their own music file. Needs Qt Multimedia (SWATCH_HAS_MULTIMEDIA); without it Sound is silent.

#pragma once

#include <QObject>
#include <QPoint>
#include <QString>

class QWidget;

namespace SwatchHub {

class Sound final : public QObject {
public:
    explicit Sound(QObject* parent);
    ~Sound() override;

    /// Plays a HomeSound if menu sounds are on.
    void Play(int which);
    /// One of Home's windows appeared or went away (`source` tells them apart). Music plays
    /// while any is on screen.
    void SetVisible(int source, bool visible);
    /// The Sounds & Music settings menu.
    void ShowMenu(QWidget* parent, QPoint global_pos);

private:
    struct Impl;
    void Apply();
    void Save() const;

    Impl* impl = nullptr;
    bool sounds_on = true;
    bool music_on = true;
    int volume = 60; // 0..100
    QString music_file; // empty = built-in track
    unsigned visible_mask = 0;
};

} // namespace SwatchHub

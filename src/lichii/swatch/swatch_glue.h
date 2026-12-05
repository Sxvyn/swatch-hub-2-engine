// SPDX-FileCopyrightText: Copyright 2026 Swatch Hub 2 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Glue between Swatch Hub 2's Home screen and the emulator: reads the library into GameEntry
// values, and turns the controller's buttons into Home navigation and Home-button presses.

#pragma once

#include <functional>
#include <QObject>
#include <QTimer>
#include <QVector>

#include "lichii/swatch/swatch_home.h"

class QStandardItemModel;
class QWidget;

namespace Common {
struct UUID;
}
namespace Service::Account {
class ProfileManager;
}

namespace Core::HID {
class EmulatedController;
class HIDCore;
} // namespace Core::HID

namespace SwatchHub {

/// Every game in the library model, with its icon and when it was last played.
QVector<GameEntry> CollectGames(const QStandardItemModel* model);

/// The emulated console's users, in slot order, with their pictures.
QVector<UserEntry> CollectUsers(const Service::Account::ProfileManager& manager);

/// Saves `picture` as the user's profile picture (what games and Home show).
bool SaveUserPicture(const Common::UUID& uuid, const QPixmap& picture);

/// A small "Captured" note in the corner of `over` (the game window) for a moment.
void ShowCapturedToast(QWidget* over);

/// Watches player 1 and the handheld controller.
///  - on_home: the Home button was pressed and let go without another button (Home + X style
///    shortcuts keep working).
///  - on_nav: D-pad / left stick as arrows, A as Enter, B as Escape, X or + as Menu. Only sent
///    while navigation is on (Home is on screen), with key repeat on directions.
class PadInput final : public QObject {
public:
    PadInput(Core::HID::HIDCore& hid, QObject* parent);
    ~PadInput() override;

    std::function<void()> on_home;
    std::function<void(Qt::Key)> on_nav;
    /// The Capture button (Pro Controller / left Joy-Con) was pressed.
    std::function<void()> on_capture;
    void SetNavigation(bool enabled);

private:
    struct Snapshot {
        quint64 npad = 0;
        bool home = false;
        bool capture = false;
    };
    Snapshot Read() const;
    void Process(Snapshot s);

    Core::HID::EmulatedController* player1 = nullptr;
    Core::HID::EmulatedController* handheld = nullptr;
    int player1_key = -1;
    int handheld_key = -1;

    bool navigation = false;
    Snapshot last;
    bool home_down = false;
    bool home_combo = false;
    Qt::Key repeat_key = Qt::Key_unknown;
    QTimer repeat;
};

} // namespace SwatchHub

// SPDX-FileCopyrightText: Copyright 2026 Swatch Hub 2 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "lichii/swatch/swatch_glue.h"

#include <functional>
#include <QIcon>
#include <QPixmap>
#include <QSet>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QPointer>
#include <QStandardItemModel>
#include <QTimer>

#include <fmt/format.h>

#include "common/fs/fs_paths.h"
#include "common/fs/path_util.h"
#include "common/uuid.h"
#include "core/constants.h"
#include "core/hle/service/acc/profile_manager.h"
#include "core/launch_timestamp_cache.h"
#include "hid_core/frontend/emulated_controller.h"
#include "hid_core/hid_core.h"
#include "hid_core/hid_types.h"
#include "qt_common/game_list/game_list_p.h"
#include "qt_common/util/game.h"

namespace SwatchHub {

QVector<GameEntry> CollectGames(const QStandardItemModel* model) {
    QVector<GameEntry> out;
    if (!model) {
        return out;
    }
    QSet<quint64> seen;
    const std::function<void(const QStandardItem*)> visit = [&](const QStandardItem* parent) {
        for (int row = 0; row < parent->rowCount(); ++row) {
            const QStandardItem* item = parent->child(row);
            if (!item) {
                continue;
            }
            if (item->data(GameListItem::TypeRole).value<GameListItemType>() ==
                GameListItemType::Game) {
                GameEntry g;
                g.program_id = item->data(GameListItemPath::ProgramIdRole).toULongLong();
                g.path = item->data(GameListItemPath::FullPathRole).toString();
                g.title = item->data(GameListItemPath::TitleRole).toString();
                if (!g.path.isEmpty() && !seen.contains(g.program_id)) {
                    seen.insert(g.program_id);
                    // Artwork the player picked comes first, then the game's own icon
                    const auto custom = QtCommon::Game::ReadCustomArtwork(g.program_id);
                    if (!custom.empty()) {
                        g.icon.loadFromData(custom.data(), static_cast<uint>(custom.size()));
                    }
                    if (g.icon.isNull()) {
                        const QVariant deco = item->data(Qt::DecorationRole);
                        g.icon = deco.value<QPixmap>();
                        if (g.icon.isNull()) {
                            g.icon = deco.value<QIcon>().pixmap(256, 256);
                        }
                    }
                    g.last_played = Core::LaunchTimestampCache::GetLaunchTimestamp(g.program_id);
                    out.push_back(std::move(g));
                }
            }
            visit(item);
        }
    };
    visit(model->invisibleRootItem());
    return out;
}

namespace {
QString AvatarPath(const Common::UUID& uuid) {
    const auto path =
        Common::FS::GetEdenPath(Common::FS::EdenPath::NANDDir) /
        fmt::format("system/save/8000000000000010/su/avators/{}.jpg", uuid.FormattedString());
    return QString::fromStdString(Common::FS::PathToUTF8String(path));
}
} // namespace

QVector<UserEntry> CollectUsers(const Service::Account::ProfileManager& manager) {
    QVector<UserEntry> out;
    for (std::size_t i = 0; i < manager.GetUserCount(); ++i) {
        const auto uuid = manager.GetUser(i);
        if (!uuid) {
            continue;
        }
        Service::Account::ProfileBase profile{};
        if (!manager.GetProfileBase(*uuid, profile)) {
            continue;
        }
        UserEntry u;
        const auto* name = reinterpret_cast<const char*>(profile.username.data());
        u.name = QString::fromUtf8(name, static_cast<qsizetype>(
                                             qstrnlen(name, profile.username.size())));
        u.icon = QPixmap(AvatarPath(*uuid));
        if (u.icon.isNull()) {
            u.icon.loadFromData(Core::Constants::ACCOUNT_BACKUP_JPEG.data(),
                                static_cast<uint>(Core::Constants::ACCOUNT_BACKUP_JPEG.size()));
        }
        u.index = static_cast<int>(i);
        out.push_back(std::move(u));
    }
    return out;
}

bool SaveUserPicture(const Common::UUID& uuid, const QPixmap& picture) {
    if (picture.isNull()) {
        return false;
    }
    const QString path = AvatarPath(uuid);
    QDir().mkpath(QFileInfo(path).absolutePath());
    if (QFile::exists(path)) {
        QFile::remove(path);
    }
    return picture.scaled(256, 256, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation)
        .copy(0, 0, 256, 256)
        .save(path, "JPEG", 95);
}

void ShowCapturedToast(QWidget* over) {
    if (!over) {
        return;
    }
    static QPointer<QLabel> toast;
    if (!toast) {
        toast = new QLabel(nullptr, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint |
                                        Qt::WindowDoesNotAcceptFocus);
        toast->setAttribute(Qt::WA_TranslucentBackground);
        toast->setAttribute(Qt::WA_ShowWithoutActivating);
        toast->setAttribute(Qt::WA_TransparentForMouseEvents);
        toast->setStyleSheet(QStringLiteral(
            "QLabel { color: white; background: rgba(20, 22, 28, 225); border-radius: 22px;"
            " padding: 12px 26px; font-size: 18px; font-weight: 600; }"));
    }
    toast->setText(QObject::tr("Captured"));
    toast->adjustSize();
    const QPoint corner = over->mapToGlobal(QPoint(0, over->height()));
    toast->move(corner.x() + 32, corner.y() - toast->height() - 32);
    toast->show();
    toast->raise();
    static QTimer* timer = nullptr;
    if (!timer) {
        timer = new QTimer(toast);
        timer->setSingleShot(true);
        QObject::connect(timer, &QTimer::timeout, toast, &QWidget::hide);
    }
    timer->start(1800);
}

PadInput::PadInput(Core::HID::HIDCore& hid, QObject* parent) : QObject(parent) {
    player1 = hid.GetEmulatedController(Core::HID::NpadIdType::Player1);
    handheld = hid.GetEmulatedController(Core::HID::NpadIdType::Handheld);
    // Controller callbacks arrive on the input thread: copy the state and handle it on ours.
    const auto make = [this](Core::HID::EmulatedController* controller) {
        Core::HID::ControllerUpdateCallback callback{
            .on_change =
                [this](Core::HID::ControllerTriggerType type) {
                    if (type != Core::HID::ControllerTriggerType::Button) {
                        return;
                    }
                    const Snapshot s = Read();
                    QMetaObject::invokeMethod(this, [this, s] { Process(s); }, Qt::QueuedConnection);
                },
            .is_npad_service = false,
        };
        return controller->SetCallback(callback);
    };
    if (player1) {
        player1_key = make(player1);
    }
    if (handheld) {
        handheld_key = make(handheld);
    }
    repeat.setInterval(110);
    connect(&repeat, &QTimer::timeout, this, [this] {
        if (navigation && on_nav && repeat_key != Qt::Key_unknown) {
            on_nav(repeat_key);
        }
    });
}

PadInput::~PadInput() {
    if (player1 && player1_key >= 0) {
        player1->DeleteCallback(player1_key);
    }
    if (handheld && handheld_key >= 0) {
        handheld->DeleteCallback(handheld_key);
    }
}

void PadInput::SetNavigation(bool enabled) {
    navigation = enabled;
    if (!enabled) {
        repeat.stop();
        repeat_key = Qt::Key_unknown;
    }
}

PadInput::Snapshot PadInput::Read() const {
    Snapshot s;
    for (auto* c : {player1, handheld}) {
        if (!c) {
            continue;
        }
        s.npad |= static_cast<quint64>(c->GetNpadButtons().raw);
        s.home = s.home || c->GetHomeButtons().home.Value() != 0;
        s.capture = s.capture || c->GetCaptureButtons().capture.Value() != 0;
    }
    return s;
}

void PadInput::Process(Snapshot s) {
    Core::HID::NpadButtonState now{};
    now.raw = static_cast<Core::HID::NpadButton>(s.npad);
    Core::HID::NpadButtonState before{};
    before.raw = static_cast<Core::HID::NpadButton>(last.npad);

    // Capture: fire on press (any time, Home open or not; MainWindow decides)
    const bool capture_pressed = s.capture && !last.capture;
    if (capture_pressed && on_capture) {
        on_capture();
    }

    // Home: fire on release, unless another button was pressed while it was held
    if (s.home && !last.home) {
        home_down = true;
        home_combo = false;
    }
    if (s.home && s.npad != 0) {
        home_combo = true;
    }
    const bool home_released = !s.home && last.home;
    last = s;
    if (home_released) {
        const bool fire = home_down && !home_combo;
        home_down = false;
        if (fire && on_home) {
            on_home();
        }
        return;
    }
    if (s.home || !navigation || !on_nav) {
        return;
    }

    const auto pressed = [](u64 now_bit, u64 before_bit) { return now_bit && !before_bit; };
    if (pressed(now.a.Value(), before.a.Value())) on_nav(Qt::Key_Enter);
    if (pressed(now.b.Value(), before.b.Value())) on_nav(Qt::Key_Escape);
    if (pressed(now.x.Value() || now.plus.Value(), before.x.Value() || before.plus.Value())) on_nav(Qt::Key_Menu);

    const auto dir = [](const Core::HID::NpadButtonState& b) {
        if (b.left.Value() || b.stick_l_left.Value()) return Qt::Key_Left;
        if (b.right.Value() || b.stick_l_right.Value()) return Qt::Key_Right;
        if (b.up.Value() || b.stick_l_up.Value()) return Qt::Key_Up;
        if (b.down.Value() || b.stick_l_down.Value()) return Qt::Key_Down;
        return Qt::Key_unknown;
    };
    const Qt::Key d = dir(now);
    if (d != repeat_key) {
        repeat_key = d;
        repeat.stop();
        if (d != Qt::Key_unknown) {
            on_nav(d);
            // first repeat after a short hold, then every 110 ms
            QTimer::singleShot(380, this, [this, d] {
                if (repeat_key == d && navigation) {
                    repeat.start();
                }
            });
        }
    }
}

} // namespace SwatchHub

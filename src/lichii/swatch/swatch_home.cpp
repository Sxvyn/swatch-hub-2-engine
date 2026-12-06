// SPDX-FileCopyrightText: Copyright 2026 Swatch Hub 2 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "lichii/swatch/swatch_home.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <QApplication>
#include <QCoreApplication>
#include <QDateTime>
#include <QKeyEvent>
#include <QLinearGradient>
#include <QLocale>
#include <QTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QMenu>
#include <QDesktopServices>
#include <QUrl>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QWheelEvent>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace SwatchHub {

namespace {
const QColor Accent(46, 230, 224);
const QColor Base(29, 31, 36);
const QColor Panel(44, 47, 54);
const QColor DockFill(66, 72, 84, 190);
const QColor Text(244, 246, 248);
const QColor TextDim(174, 180, 189);
constexpr int MaxRow = 12;

struct SettingsCard {
    const char* title;
    const char* subtitle;
    const char* icon;
    QColor color;
};
// Same order as HomeActions::settings_category
const SettingsCard Cards[] = {
    {QT_TRANSLATE_NOOP("SwatchHome", "General"), QT_TRANSLATE_NOOP("SwatchHome", "Language, theme, startup"), "globe", QColor(46, 230, 224)},
    {QT_TRANSLATE_NOOP("SwatchHome", "Library"), QT_TRANSLATE_NOOP("SwatchHome", "Game folders, updates, DLC"), "folder", QColor(61, 220, 151)},
    {QT_TRANSLATE_NOOP("SwatchHome", "Graphics"), QT_TRANSLATE_NOOP("SwatchHome", "Presets, resolution, GPU"), "monitor", QColor(255, 196, 64)},
    {QT_TRANSLATE_NOOP("SwatchHome", "Audio"), QT_TRANSLATE_NOOP("SwatchHome", "Volume and output"), "speaker", QColor(47, 155, 255)},
    {QT_TRANSLATE_NOOP("SwatchHome", "Controls"), QT_TRANSLATE_NOOP("SwatchHome", "Controllers and buttons"), "pad", QColor(196, 139, 255)},
    {QT_TRANSLATE_NOOP("SwatchHome", "System"), QT_TRANSLATE_NOOP("SwatchHome", "Console, region, profiles"), "cpu", QColor(255, 107, 125)},
    {QT_TRANSLATE_NOOP("SwatchHome", "Multiplayer"), QT_TRANSLATE_NOOP("SwatchHome", "Local wireless, LAN, online"), "users", QColor(61, 220, 151)},
    {QT_TRANSLATE_NOOP("SwatchHome", "Shortcuts"), QT_TRANSLATE_NOOP("SwatchHome", "Keyboard and controller hotkeys"), "keyboard", QColor(255, 196, 64)},
    {QT_TRANSLATE_NOOP("SwatchHome", "System Update"), QT_TRANSLATE_NOOP("SwatchHome", "Get the newest Swatch Hub 2"), "download", QColor(46, 230, 224)},
    {QT_TRANSLATE_NOOP("SwatchHome", "Downloads"), QT_TRANSLATE_NOOP("SwatchHome", "Where web downloads are saved"), "folder", QColor(255, 107, 125)},
    {QT_TRANSLATE_NOOP("SwatchHome", "Profile"), QT_TRANSLATE_NOOP("SwatchHome", "Photo, name and users"), "person", QColor(196, 139, 255)},
    {QT_TRANSLATE_NOOP("SwatchHome", "Sounds & Music"), QT_TRANSLATE_NOOP("SwatchHome", "Menu sounds, Home music"), "music", QColor(61, 220, 151)},
    {QT_TRANSLATE_NOOP("SwatchHome", "Keys & Firmware"), QT_TRANSLATE_NOOP("SwatchHome", "Install prod.keys and system files"), "key", QColor(255, 196, 64)},
};
constexpr int UpdateCard = 8;
constexpr int DownloadsCard = 9;
constexpr int ProfileCard = 10;
constexpr int SoundCard = 11;
constexpr int KeysCard = 12;
constexpr int CardCount = int(sizeof(Cards) / sizeof(Cards[0]));
QString Tr(const char* text) {
    return QCoreApplication::translate("SwatchHome", text);
}

QFont Font(qreal px, int weight = QFont::DemiBold) {
    QFont f(QStringLiteral("Segoe UI"));
    f.setPixelSize(std::max(1, qRound(px)));
    f.setWeight(static_cast<QFont::Weight>(weight));
    return f;
}

QColor Hue(const QString& s) {
    uint h = 0;
    for (const QChar c : s) {
        h = h * 31 + c.unicode();
    }
    return QColor::fromHsv(int(h % 360), 150, 200);
}
} // namespace

Home::Home(HomeActions actions_, QWidget* parent) : QWidget(parent), actions{std::move(actions_)} {
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setAttribute(Qt::WA_OpaquePaintEvent, false);
    user_name = QStringLiteral("Player");

    dock = {
        {tr("Web"), QStringLiteral("compass"), QColor(255, 93, 115), [this] { if (actions.web) actions.web(); }},
        {tr("All Software"), QStringLiteral("grid"), QColor(255, 176, 32), [this] {
             if (actions.all_software) actions.all_software(); else SetMode(Mode::Library);
         }},
        {tr("Add Games"), QStringLiteral("plus"), QColor(61, 220, 151), [this] { if (actions.add_games) actions.add_games(); }},
        {tr("Album"), QStringLiteral("album"), QColor(47, 155, 255), [this] {
             if (!album_folder.isEmpty()) { LoadAlbum(); SetMode(Mode::Album); }
             else if (actions.album) actions.album();
         }},
        {tr("Controllers"), QStringLiteral("pad"), QColor(184, 192, 204), [this] {
             if (actions.settings_category) actions.settings_category(4); else if (actions.controllers) actions.controllers();
         }},
        {tr("Settings"), QStringLiteral("gear"), QColor(201, 207, 216), [this] { SetMode(Mode::Settings); }},
        {tr("Full Screen"), QStringLiteral("screen"), QColor(196, 139, 255), [this] { if (actions.fullscreen) actions.fullscreen(); }},
        {tr("Power"), QStringLiteral("power"), QColor(201, 207, 216), [this] {
             QMenu menu(this);
             if (has_running) {
                 menu.addAction(tr("Close %1").arg(running.title), this, [this] { ConfirmClose(); });
             }
             if (actions.check_updates) {
                 menu.addAction(tr("Check for updates"), this, [this] { actions.check_updates(); });
             }
             menu.addAction(tr("Quit Swatch Hub 2"), this, [this] { if (actions.quit) actions.quit(); });
             const QRectF r = DockRect(int(dock.size()) - 1);
             menu.exec(mapToGlobal(QPoint(int(r.left()), int(r.top()) - 8)));
         }},
    };

    connect(&frame_timer, &QTimer::timeout, this, [this] { Tick(); });
    frame_timer.setInterval(16);
    const auto refresh_status = [this] {
#ifdef _WIN32
        SYSTEM_POWER_STATUS power{};
        if (GetSystemPowerStatus(&power) && power.BatteryLifePercent <= 100 &&
            !(power.BatteryFlag & 128)) {
            battery_known = true;
            battery_percent = power.BatteryLifePercent;
            battery_charging = power.ACLineStatus == 1;
        } else {
            battery_known = false;
        }
#endif
        update();
    };
    connect(&clock_timer, &QTimer::timeout, this, refresh_status);
    clock_timer.start(10000);
    refresh_status();
    Rebuild();
}

Home::~Home() = default;

void Home::SetGames(QVector<GameEntry> games_) {
    games = std::move(games_);
    std::stable_sort(games.begin(), games.end(), [](const GameEntry& a, const GameEntry& b) {
        if (a.last_played != b.last_played) {
            return a.last_played > b.last_played;
        }
        return a.title.localeAwareCompare(b.title) < 0;
    });
    const quint64 keep = (sel >= 0 && sel < items.size()) ? items[sel].game.program_id : 0;
    Rebuild();
    for (int i = 0; i < items.size(); ++i) {
        if (keep && items[i].game.program_id == keep) {
            sel = i;
        }
    }
    Select(sel);
}

void Home::SetRunning(const GameEntry& game) {
    running = game;
    has_running = true;
    Rebuild();
    Select(0);
}

void Home::ClearRunning() {
    has_running = false;
    running = {};
    Rebuild();
    Select(std::min(sel, int(items.size()) - 1));
}

void Home::SetUsers(QVector<UserEntry> users_, int current) {
    users = std::move(users_);
    current_user = current;
    avatar_sel = std::clamp(avatar_sel, 0, int(users.size()));
    user_pick = std::clamp(user_pick, 0, int(users.size()));
    update();
}

void Home::SetInstalls(QVector<InstallEntry> installs_) {
    const bool changed_count = installs_.size() != installs.size();
    installs = std::move(installs_);
    if (changed_count) {
        const int keep = sel;
        Rebuild();
        Select(keep);
    }
    for (Item& it : items) {
        if (it.kind == Kind::Installing) {
            for (const auto& in : std::as_const(installs)) {
                if (in.title == it.game.title) it.percent = in.percent;
            }
        }
    }
    update();
}

void Home::SetAlbumFolder(const QString& folder) {
    album_folder = folder;
}

void Home::SetBackdrop(const QImage& frame) {
    backdrop = frame;
    update();
}

void Home::SetUserName(const QString& name) {
    user_name = name.isEmpty() ? QStringLiteral("Player") : name;
    update();
}

void Home::Rebuild() {
    items.clear();
    if (has_running) {
        items.push_back({Kind::Running, running});
    }
    for (const auto& in : std::as_const(installs)) {
        GameEntry g;
        g.title = in.title;
        items.push_back({Kind::Installing, g, in.percent});
    }
    int shown = 0;
    for (const auto& g : std::as_const(games)) {
        if (has_running && g.program_id == running.program_id && g.path == running.path) {
            continue;
        }
        if (shown++ >= MaxRow) {
            break;
        }
        items.push_back({Kind::Game, g});
    }
    if (games.isEmpty()) {
        items.push_back({Kind::Empty, {}});
    }
    items.push_back({Kind::AllSoftware, {}});
    sel = std::clamp(sel, 0, int(items.size()) - 1);
    update();
}

// ---------- Showing ----------

void Home::ShowOverlay(QWidget* over) {
    overlay = true;
    if (over_window) {
        over_window->removeEventFilter(this);
    }
    over_window = over;
    if (!isWindow()) {
        setParent(over->window(), Qt::Tool | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint);
        setAttribute(Qt::WA_TranslucentBackground);
    }
    over->window()->installEventFilter(this);
    over->installEventFilter(this);
    FollowContainer();
    mode = Mode::Home;
    zone = Zone::Row;
    Select(0);
    show();
    raise();
    activateWindow();
    setFocus();
    frame_timer.start();
}

void Home::ShowEmbedded(QWidget* container_) {
    overlay = false;
    if (container) {
        container->removeEventFilter(this);
    }
    container = container_;
    if (parentWidget() != container) {
        setParent(container);
    }
    container->installEventFilter(this);
    FollowContainer();
    show();
    raise();
    setFocus();
    frame_timer.start();
    if (mode == Mode::Users) {
        mode = Mode::Home;
    }
}

void Home::FollowContainer() {
    if (overlay && over_window) {
        const QPoint origin = over_window->mapToGlobal(QPoint(0, 0));
        setGeometry(QRect(origin, over_window->size()));
    } else if (container) {
        setGeometry(container->rect());
    }
    UpdateBackground();
}

bool Home::eventFilter(QObject* watched, QEvent* event) {
    switch (event->type()) {
    case QEvent::Move:
    case QEvent::Resize:
    case QEvent::WindowStateChange:
        if (isVisible()) {
            QTimer::singleShot(0, this, [this] { FollowContainer(); });
        }
        break;
    default:
        break;
    }
    return QWidget::eventFilter(watched, event);
}

void Home::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    if (actions.visible) {
        actions.visible(true);
    }
}

void Home::hideEvent(QHideEvent* event) {
    QWidget::hideEvent(event);
    if (actions.visible) {
        actions.visible(false);
    }
}

void Home::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    UpdateBackground();
    scroll = TargetScroll();
}

// ---------- Layout ----------

qreal Home::Unit() const {
    return std::max<qreal>(0.2, height() / 1080.0);
}

QRectF Home::TileRect(int index, qreal scroll_) const {
    const qreal u = Unit();
    const qreal size = 330 * u, big = 372 * u, gap = 34 * u, pad = 70 * u, center = 478 * u;
    qreal x = pad - scroll_;
    for (int i = 0; i < index; ++i) {
        x += (i == sel ? big : size) + gap;
    }
    const qreal s = index == sel ? big : size;
    return QRectF(x, center - s / 2, s, s);
}

qreal Home::TargetScroll() const {
    const qreal u = Unit();
    const qreal pad = 70 * u;
    const QRectF r = TileRect(sel, 0);
    qreal target = scroll;
    if (r.left() - target < pad) {
        target = r.left() - pad;
    }
    if (r.right() - target > width() - pad) {
        target = r.right() - (width() - pad);
    }
    return std::max<qreal>(0, target);
}

QRectF Home::DockRect(int index) const {
    const qreal u = Unit();
    const qreal d = 82 * u, gap = 26 * u;
    const qreal total = dock.size() * d + (dock.size() - 1) * gap;
    const qreal x = (width() - total) / 2 + index * (d + gap);
    return QRectF(x, 808 * u - d / 2, d, d);
}

int Home::HitTile(const QPointF& p) const {
    for (int i = 0; i < items.size(); ++i) {
        if (TileRect(i, scroll).contains(p)) {
            return i;
        }
    }
    return -1;
}

int Home::HitDock(const QPointF& p) const {
    for (int i = 0; i < dock.size(); ++i) {
        if (DockRect(i).adjusted(-6, -6, 6, 6).contains(p)) {
            return i;
        }
    }
    return -1;
}

// ---------- Behaviour ----------

void Home::Select(int index) {
    sel = std::clamp(index, 0, std::max(0, int(items.size()) - 1));
    UpdateBackground();
    if (!frame_timer.isActive() && isVisible()) {
        frame_timer.start();
    }
    update();
}

void Home::Move(int dx, int dy) {
    if (zone == Zone::Row) {
        if (dx) {
            Select(sel + dx);
        } else if (dy > 0) {
            zone = Zone::Dock;
        } else if (dy < 0) {
            zone = Zone::Avatar;
        }
    } else if (zone == Zone::Dock) {
        if (dx) {
            dock_sel = std::clamp(dock_sel + dx, 0, int(dock.size()) - 1);
        } else if (dy < 0) {
            zone = Zone::Row;
        }
    } else if (zone == Zone::Avatar) {
        if (dy > 0) {
            zone = Zone::Row;
        } else if (dx) {
            avatar_sel = std::clamp(avatar_sel + dx, 0, int(users.size())); // last = add user
        }
    }
    update();
}

void Home::Activate() {
    if (zone == Zone::Dock) {
        dock[dock_sel].act();
        return;
    }
    if (zone == Zone::Avatar) {
        if (avatar_sel < users.size()) {
            UserMenu(avatar_sel);
        } else if (actions.add_user) {
            actions.add_user();
        }
        return;
    }
    if (items.isEmpty()) {
        return;
    }
    const Item& it = items[sel];
    switch (it.kind) {
    case Kind::Running:
        if (actions.resume) {
            actions.resume();
        }
        break;
    case Kind::Game:
        if (has_running) {
            const auto answer = QMessageBox::question(
                this, tr("Swatch Hub 2"),
                tr("Close %1 and start %2?\n\nAnything you haven't saved will be lost.")
                    .arg(running.title, it.game.title));
            if (answer != QMessageBox::Yes) {
                return;
            }
        }
        PickUserThenStart(it.game);
        break;
    case Kind::Installing:
        break;
    case Kind::AllSoftware:
        if (actions.all_software) {
            actions.all_software();
        } else {
            SetMode(Mode::Library);
        }
        break;
    case Kind::Empty:
        if (actions.add_games) {
            actions.add_games();
        }
        break;
    }
}

void Home::Back() {
    if (zone != Zone::Row) {
        zone = Zone::Row;
        update();
        return;
    }
    if (overlay && actions.resume) {
        actions.resume();
    }
}

void Home::ConfirmClose() {
    if (!has_running) {
        return;
    }
    const auto answer = QMessageBox::question(
        this, tr("Swatch Hub 2"),
        tr("Close %1?\n\nAnything you haven't saved will be lost.").arg(running.title));
    if (answer == QMessageBox::Yes && actions.close_game) {
        actions.close_game();
    }
}

void Home::OpenOptions() {
    if (zone != Zone::Row || items.isEmpty()) {
        return;
    }
    const Item it = items[sel];
    QMenu menu(this);
    if (it.kind == Kind::Running) {
        menu.addAction(tr("Resume"), this, [this] { if (actions.resume) actions.resume(); });
        menu.addAction(tr("Close software"), this, [this] { ConfirmClose(); });
    } else if (it.kind == Kind::Game) {
        menu.addAction(has_running ? tr("Close current game and start") : tr("Start"), this,
                       [this] { Activate(); });
        if (actions.properties) {
            menu.addAction(tr("Properties"), this, [this, g = it.game] { actions.properties(g); });
        }
    } else {
        return;
    }
    const QRectF r = TileRect(sel, scroll);
    menu.exec(mapToGlobal(QPoint(int(r.left() + 20), int(r.top() + 20))));
}

void Home::Navigate(Qt::Key key) {
    if (actions.sound) {
        switch (key) {
        case Qt::Key_Left: case Qt::Key_Right: case Qt::Key_Up: case Qt::Key_Down:
            actions.sound(SoundMove);
            break;
        case Qt::Key_Enter: case Qt::Key_Return: actions.sound(SoundSelect); break;
        case Qt::Key_Escape: actions.sound(SoundBack); break;
        case Qt::Key_Menu: case Qt::Key_F1: actions.sound(SoundOpen); break;
        default: break;
        }
    }
    // A menu or a question box is open: steer that instead
    if (QWidget* popup = QApplication::activePopupWidget() ? QApplication::activePopupWidget()
                                                           : QApplication::activeModalWidget()) {
        const Qt::Key k = key == Qt::Key_Enter ? Qt::Key_Return : key;
        if (k == Qt::Key_Menu) {
            return;
        }
        QWidget* target = popup->focusWidget() ? popup->focusWidget() : popup;
        QApplication::postEvent(target, new QKeyEvent(QEvent::KeyPress, k, Qt::NoModifier));
        QApplication::postEvent(target, new QKeyEvent(QEvent::KeyRelease, k, Qt::NoModifier));
        return;
    }
    if (mode == Mode::Users) {
        const int count = int(users.size()) + 1; // last card adds a user
        switch (key) {
        case Qt::Key_Left: user_pick = std::max(0, user_pick - 1); break;
        case Qt::Key_Right: user_pick = std::min(count - 1, user_pick + 1); break;
        case Qt::Key_Escape: mode = Mode::Home; has_pending = false; break;
        case Qt::Key_Enter:
        case Qt::Key_Return:
            if (user_pick < users.size()) {
                const int index = users[user_pick].index;
                mode = Mode::Home;
                if (actions.set_user) actions.set_user(index);
                current_user = index;
                if (has_pending) {
                    has_pending = false;
                    if (actions.start) actions.start(pending_start);
                }
            } else if (actions.add_user) {
                actions.add_user();
            }
            break;
        default: break;
        }
        update();
        return;
    }
    if (mode == Mode::Viewer) {
        switch (key) {
        case Qt::Key_Left: grid_sel = std::max(0, grid_sel - 1); break;
        case Qt::Key_Right: grid_sel = std::min(int(shots.size()) - 1, grid_sel + 1); break;
        case Qt::Key_Escape: mode = Mode::Album; break;
        case Qt::Key_Menu: Navigate(Qt::Key_F1); break;
        default: break;
        }
        update();
        return;
    }
    if (mode == Mode::Album && (key == Qt::Key_Enter || key == Qt::Key_Return)) {
        if (grid_sel < shots.size()) mode = Mode::Viewer;
        update();
        return;
    }
    if ((mode == Mode::Album && key == Qt::Key_Menu) || key == Qt::Key_F1) {
        if (grid_sel >= shots.size()) return;
        const Shot shot = shots[grid_sel];
        QMenu menu(this);
        menu.addAction(tr("Delete"), this, [this, shot] {
            if (QMessageBox::question(this, tr("Swatch Hub 2"), tr("Delete this screenshot?")) ==
                QMessageBox::Yes) {
                QFile::remove(shot.path);
                thumbs.remove(shot.path);
                LoadAlbum();
                grid_sel = std::clamp(grid_sel, 0, std::max(0, int(shots.size()) - 1));
                if (shots.isEmpty() && mode == Mode::Viewer) mode = Mode::Album;
                update();
            }
        });
        menu.addAction(tr("Show in folder"), this, [this] {
            QDesktopServices::openUrl(QUrl::fromLocalFile(album_folder));
        });
        menu.exec(mapToGlobal(QPoint(width() / 2 - 100, height() / 2)));
        return;
    }
    if (mode != Mode::Home) {
        switch (key) {
        case Qt::Key_Left: MoveGrid(-1, 0); break;
        case Qt::Key_Right: MoveGrid(1, 0); break;
        case Qt::Key_Up: MoveGrid(0, -1); break;
        case Qt::Key_Down: MoveGrid(0, 1); break;
        case Qt::Key_Escape: SetMode(Mode::Home); break;
        case Qt::Key_Enter:
        case Qt::Key_Return:
            if (mode == Mode::Settings) {
                if (grid_sel == UpdateCard) {
                    if (actions.check_updates) actions.check_updates();
                } else if (grid_sel == DownloadsCard) {
                    if (actions.choose_downloads_folder) actions.choose_downloads_folder();
                } else if (grid_sel == ProfileCard) {
                    int me = 0;
                    for (int i = 0; i < users.size(); ++i) {
                        if (users[i].index == current_user) me = i;
                    }
                    UserMenu(me);
                } else if (grid_sel == SoundCard) {
                    if (actions.sound_settings) actions.sound_settings();
                } else if (grid_sel == KeysCard) {
                    if (actions.keys_firmware) actions.keys_firmware();
                } else if (actions.settings_category) actions.settings_category(grid_sel);
                else if (actions.settings) actions.settings();
            } else if (grid_sel < games.size()) {
                const GameEntry g = games[grid_sel];
                if (has_running && g.program_id == running.program_id && g.path == running.path) {
                    if (actions.resume) actions.resume();
                    return;
                }
                if (has_running) {
                    const auto answer = QMessageBox::question(
                        this, tr("Swatch Hub 2"),
                        tr("Close %1 and start %2?\n\nAnything you haven't saved will be lost.")
                            .arg(running.title, g.title));
                    if (answer != QMessageBox::Yes) return;
                }
                PickUserThenStart(g);
            }
            break;
        case Qt::Key_Menu:
            if (mode == Mode::Library && grid_sel < games.size() && actions.properties) {
                QMenu menu(this);
                const GameEntry g = games[grid_sel];
                menu.addAction(tr("Properties"), this, [this, g] { actions.properties(g); });
                const QRectF r = GridRect(grid_sel);
                menu.exec(mapToGlobal(QPoint(int(r.left() + 20), int(r.top() + 20))));
            }
            break;
        default: break;
        }
        update();
        return;
    }
    switch (key) {
    case Qt::Key_Left: Move(-1, 0); break;
    case Qt::Key_Right: Move(1, 0); break;
    case Qt::Key_Up: Move(0, -1); break;
    case Qt::Key_Down: Move(0, 1); break;
    case Qt::Key_Enter:
    case Qt::Key_Return: Activate(); break;
    case Qt::Key_Escape: Back(); break;
    case Qt::Key_Menu: OpenOptions(); break;
    default: break;
    }
}

void Home::keyPressEvent(QKeyEvent* event) {
    switch (event->key()) {
    case Qt::Key_Left: case Qt::Key_A: Navigate(Qt::Key_Left); break;
    case Qt::Key_Right: case Qt::Key_D: Navigate(Qt::Key_Right); break;
    case Qt::Key_Up: case Qt::Key_W: Navigate(Qt::Key_Up); break;
    case Qt::Key_Down: case Qt::Key_S: Navigate(Qt::Key_Down); break;
    case Qt::Key_Return: case Qt::Key_Enter: case Qt::Key_Space: Navigate(Qt::Key_Enter); break;
    case Qt::Key_Escape: case Qt::Key_Backspace: Navigate(Qt::Key_Escape); break;
    case Qt::Key_X: case Qt::Key_Plus: case Qt::Key_Equal: Navigate(Qt::Key_Menu); break;
    default: QWidget::keyPressEvent(event); return;
    }
    event->accept();
}

void Home::mousePressEvent(QMouseEvent* event) {
    const QPointF p = event->position();
    if (mode == Mode::Users) {
        for (int i = 0; i <= users.size(); ++i) {
            if (UserCardRect(i).contains(p)) {
                user_pick = i;
                Navigate(Qt::Key_Enter);
                return;
            }
        }
        if (p.y() < height() * 0.45) Navigate(Qt::Key_Escape);
        return;
    }
    if (mode == Mode::Viewer) {
        if (p.x() < width() * 0.2) Navigate(Qt::Key_Left);
        else if (p.x() > width() * 0.8) Navigate(Qt::Key_Right);
        else Navigate(Qt::Key_Escape);
        return;
    }
    if (mode == Mode::Home) {
        for (int i = 0; i <= users.size(); ++i) {
            if (AvatarRect(i).contains(p) && (i < users.size() || zone == Zone::Avatar)) {
                zone = Zone::Avatar;
                avatar_sel = i;
                if (actions.sound) actions.sound(SoundSelect);
                Activate();
                return;
            }
        }
    }
    if (mode != Mode::Home) {
        if (const int g = HitGrid(p); g >= 0) {
            if (g == grid_sel && event->button() == Qt::LeftButton) {
                Navigate(Qt::Key_Enter);
            } else {
                grid_sel = g;
                update();
                if (event->button() == Qt::RightButton) Navigate(Qt::Key_Menu);
                else if (actions.sound) actions.sound(SoundMove);
            }
        } else if (p.y() > 985 * Unit()) {
            SetMode(Mode::Home);
        }
        return;
    }
    if (const int t = HitTile(p); t >= 0) {
        zone = Zone::Row;
        if (event->button() == Qt::RightButton) {
            Select(t);
            OpenOptions();
        } else if (t == sel) {
            if (actions.sound) actions.sound(SoundSelect);
            Activate();
        } else {
            if (actions.sound) actions.sound(SoundMove);
            Select(t);
        }
        return;
    }
    if (const int d = HitDock(p); d >= 0) {
        zone = Zone::Dock;
        dock_sel = d;
        update();
        if (actions.sound) actions.sound(SoundSelect);
        dock[d].act();
        return;
    }
    // Hints along the bottom
    const qreal u = Unit();
    if (p.y() > 985 * u && p.x() > width() - 520 * u) {
        if (p.x() > width() - 230 * u) {
            Activate();
        } else {
            OpenOptions();
        }
    }
}

void Home::mouseMoveEvent(QMouseEvent* event) {
    const int d = HitDock(event->position());
    if (d >= 0 && (zone != Zone::Dock || dock_sel != d)) {
        zone = Zone::Dock;
        dock_sel = d;
        update();
    }
}

void Home::wheelEvent(QWheelEvent* event) {
    if (mode != Mode::Home) {
        MoveGrid(0, event->angleDelta().y() < 0 ? 1 : -1);
        return;
    }
    zone = Zone::Row;
    const int delta = event->angleDelta().y() + event->angleDelta().x();
    if (delta != 0) {
        Select(sel + (delta < 0 ? 1 : -1));
    }
}

void Home::Tick() {
    if (!isVisible()) {
        frame_timer.stop();
        return;
    }
    const qreal target = TargetScroll();
    scroll += (target - scroll) * 0.22;
    if (std::abs(target - scroll) < 0.5) {
        scroll = target;
    }
    if (mode != Mode::Home && GridCount() > 0) {
        const QRectF r = GridRect(grid_sel).translated(0, grid_scroll);
        const qreal u = Unit();
        qreal target = grid_scroll;
        if (r.top() - target < 220 * u) target = r.top() - 220 * u;
        if (r.bottom() + 60 * u - target > 960 * u) target = r.bottom() + 60 * u - 960 * u;
        target = std::max<qreal>(0, target);
        grid_scroll += (target - grid_scroll) * 0.22;
        if (std::abs(target - grid_scroll) < 0.5) grid_scroll = target;
    }
    glow_phase += 0.016 / 1.8;
    if (glow_phase > 1) {
        glow_phase -= 1;
    }
    update();
}

void Home::UpdateBackground() {
    if (items.isEmpty() || width() <= 0) {
        return;
    }
    const GameEntry& g = items[std::clamp(sel, 0, int(items.size()) - 1)].game;
    const quint64 id = g.icon.isNull() ? 0 : (g.program_id ? g.program_id : qHash(g.path));
    if (id == background_id && !background.isNull() && background.size() == size()) {
        return;
    }
    background_id = id;
    if (g.icon.isNull()) {
        background = QPixmap();
        return;
    }
    // Blur by shrinking hard and scaling back up smoothly
    const QImage tiny = g.icon.toImage().scaled(24, 24, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    const QImage soft = tiny.scaled(96, 96, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    background = QPixmap::fromImage(
        soft.scaled(size(), Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));
}

// ---------- Painting ----------

void Home::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    PaintBackground(p);
    if (mode == Mode::Viewer) {
        PaintViewer(p);
        PaintBottomBar(p);
        return;
    }
    PaintTopBar(p);
    if (mode == Mode::Library || mode == Mode::Settings || mode == Mode::Album) {
        PaintGrid(p);
        PaintBottomBar(p);
        return;
    }

    const qreal u = Unit();
    for (int i = 0; i < items.size(); ++i) {
        const QRectF r = TileRect(i, scroll);
        if (r.right() < -50 || r.left() > width() + 50) {
            continue;
        }
        PaintTile(p, i, r, i == sel);
    }
    // Title above the selected tile
    if (zone == Zone::Row && !items.isEmpty()) {
        const Item& it = items[sel];
        QString title = it.kind == Kind::AllSoftware ? tr("All Software")
                        : it.kind == Kind::Empty     ? tr("Get started")
                                                     : it.game.title;
        const QRectF r = TileRect(sel, scroll);
        p.setFont(Font(30 * u));
        p.setPen(Accent);
        const QFontMetricsF fm(p.font());
        title = fm.elidedText(title, Qt::ElideRight, std::max<qreal>(r.width() * 2.2, 400 * u));
        p.drawText(QPointF(r.left() + 4 * u, r.top() - 26 * u), title);
    }
    PaintDock(p);
    PaintBottomBar(p);
    if (mode == Mode::Users) {
        PaintUsers(p);
    }
}

void Home::PaintBackground(QPainter& p) {
    const QRectF all = rect();
    if (overlay) {
        // The paused game's last frame, then dimmed so Home stays readable
        if (!backdrop.isNull()) {
            const QSize fit = backdrop.size().scaled(size(), Qt::KeepAspectRatioByExpanding);
            p.drawImage(QRectF((width() - fit.width()) / 2.0, (height() - fit.height()) / 2.0, fit.width(), fit.height()), backdrop);
        }
        QLinearGradient g(0, 0, 0, height());
        g.setColorAt(0, QColor(8, 10, 14, 190));
        g.setColorAt(0.32, QColor(8, 10, 14, 100));
        g.setColorAt(0.62, QColor(8, 10, 14, 120));
        g.setColorAt(1, QColor(8, 10, 14, 225));
        p.fillRect(all, g);
        return;
    }
    p.fillRect(all, Base);
    if (!background.isNull()) {
        p.setOpacity(0.55);
        p.drawPixmap(QPointF((width() - background.width()) / 2.0, (height() - background.height()) / 2.0),
                     background);
        p.setOpacity(1);
    } else {
        QRadialGradient glow(width() * 0.75, height() * 0.3, width() * 0.7);
        glow.setColorAt(0, QColor(70, 60, 120));
        glow.setColorAt(1, Base);
        p.fillRect(all, glow);
    }
    QLinearGradient side(0, 0, width(), 0);
    side.setColorAt(0, QColor(14, 16, 20, 210));
    side.setColorAt(0.55, QColor(14, 16, 20, 0));
    p.fillRect(all, side);
    QLinearGradient vert(0, 0, 0, height());
    vert.setColorAt(0, QColor(14, 16, 20, 140));
    vert.setColorAt(0.3, QColor(14, 16, 20, 0));
    vert.setColorAt(0.55, QColor(14, 16, 20, 0));
    vert.setColorAt(1, QColor(14, 16, 20, 210));
    p.fillRect(all, vert);
}

void Home::PaintTopBar(QPainter& p) {
    const qreal u = Unit();
    if (!users.isEmpty()) {
        const int count = int(users.size()) + (zone == Zone::Avatar ? 1 : 0);
        for (int i = 0; i < count; ++i) {
            const QRectF a = AvatarRect(i);
            const bool focused = zone == Zone::Avatar && avatar_sel == i;
            if (i < users.size()) {
                QPainterPath circle;
                circle.addEllipse(a);
                p.save();
                p.setClipPath(circle);
                p.fillRect(a, Hue(users[i].name));
                if (!users[i].icon.isNull()) p.drawPixmap(a.toRect(), users[i].icon);
                p.restore();
                p.setBrush(Qt::NoBrush);
                p.setPen(QPen(QColor(255, 255, 255, 220), 3 * u));
                p.drawEllipse(a);
                if (users[i].index == current_user) {
                    p.setPen(Qt::NoPen);
                    p.setBrush(Accent);
                    p.drawEllipse(QPointF(a.right() - 6 * u, a.top() + 6 * u), 6 * u, 6 * u);
                }
            } else {
                p.setPen(QPen(Text, 3 * u));
                p.setBrush(QColor(255, 255, 255, 30));
                p.drawEllipse(a);
                p.drawLine(QPointF(a.center().x(), a.top() + a.height() * 0.3), QPointF(a.center().x(), a.bottom() - a.height() * 0.3));
                p.drawLine(QPointF(a.left() + a.width() * 0.3, a.center().y()), QPointF(a.right() - a.width() * 0.3, a.center().y()));
            }
            if (focused) {
                p.setBrush(Qt::NoBrush);
                p.setPen(QPen(Accent, 4.5 * u));
                p.drawEllipse(a.adjusted(-6 * u, -6 * u, 6 * u, 6 * u));
                p.setFont(Font(20 * u));
                p.setPen(Accent);
                p.drawText(QPointF(a.left(), a.bottom() + 34 * u), i < users.size() ? users[i].name : tr("Add User"));
            }
        }
    } else {
    // Profile bubble
    const QRectF av(36 * u, 36 * u, 72 * u, 72 * u);
    QLinearGradient ag(av.topLeft(), av.bottomRight());
    ag.setColorAt(0, QColor(255, 93, 115));
    ag.setColorAt(1, QColor(255, 179, 71));
    p.setPen(QPen(QColor(255, 255, 255, 230), 3.5 * u));
    p.setBrush(ag);
    p.drawEllipse(av);
    if (zone == Zone::Avatar) {
        p.setPen(QPen(Accent, 4.5 * u));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(av.adjusted(-6 * u, -6 * u, 6 * u, 6 * u));
    }
    p.setPen(Qt::white);
    p.setFont(Font(32 * u, QFont::Bold));
    p.drawText(av, Qt::AlignCenter, user_name.left(1).toUpper());
    }

    // Right side: [Game paused] clock wifi [battery]
    qreal x = width() - 64 * u;
    const qreal cy = 74 * u;
    if (battery_known) {
        const QRectF b(x - 36 * u, cy - 10 * u, 31 * u, 20 * u);
        p.setPen(QPen(Text, 2.2 * u));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(b, 4 * u, 4 * u);
        p.setPen(Qt::NoPen);
        p.setBrush(Text);
        p.drawRoundedRect(QRectF(b.right() + 1.5 * u, cy - 4 * u, 3 * u, 8 * u), 1 * u, 1 * u);
        p.setBrush(battery_percent <= 15 && !battery_charging ? QColor(255, 107, 125) : Text);
        p.drawRoundedRect(QRectF(b.left() + 3 * u, b.top() + 3 * u, (b.width() - 6 * u) * battery_percent / 100.0, b.height() - 6 * u), 2 * u, 2 * u);
        x = b.left() - 10 * u;
        p.setPen(Text);
        p.setFont(Font(25 * u));
        const QString pct = QStringLiteral("%1%").arg(battery_percent);
        const qreal w = QFontMetricsF(p.font()).horizontalAdvance(pct);
        p.drawText(QPointF(x - w, cy + 9 * u), pct);
        x -= w + 18 * u;
    }
    // Wi-Fi arcs
    p.setPen(QPen(Text, 3.2 * u, Qt::SolidLine, Qt::RoundCap));
    p.setBrush(Qt::NoBrush);
    const QPointF wc(x - 16 * u, cy + 10 * u);
    for (int i = 1; i <= 3; ++i) {
        const qreal r = 7.5 * u * i;
        p.drawArc(QRectF(wc.x() - r, wc.y() - r, 2 * r, 2 * r), 45 * 16, 90 * 16);
    }
    p.setPen(Qt::NoPen);
    p.setBrush(Text);
    p.drawEllipse(wc, 2.6 * u, 2.6 * u);
    x -= 50 * u;
    // Clock
    const QString clock = QLocale::system().toString(QTime::currentTime(), QStringLiteral("h:mmAP"));
    p.setFont(Font(32 * u));
    p.setPen(Text);
    const qreal cw = QFontMetricsF(p.font()).horizontalAdvance(clock);
    p.drawText(QPointF(x - cw, cy + 11 * u), clock);
    x -= cw + 22 * u;
    if (overlay) {
        p.setFont(Font(21 * u, QFont::Bold));
        const QString text = tr("Game paused");
        const qreal tw = QFontMetricsF(p.font()).horizontalAdvance(text);
        const QRectF pill(x - tw - 46 * u, cy - 19 * u, tw + 46 * u, 38 * u);
        p.setBrush(QColor(255, 255, 255, 40));
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(pill, 19 * u, 19 * u);
        p.setBrush(Text);
        p.drawRect(QRectF(pill.left() + 16 * u, cy - 8 * u, 4 * u, 16 * u));
        p.drawRect(QRectF(pill.left() + 23 * u, cy - 8 * u, 4 * u, 16 * u));
        p.setPen(Text);
        p.drawText(QPointF(pill.left() + 36 * u, cy + 7.5 * u), text);
    }
}

void Home::PaintTile(QPainter& p, int index, const QRectF& r, bool selected) {
    const qreal u = Unit();
    const Item& it = items[index];
    const qreal radius = 16 * u;

    // Shadow
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 70));
    p.drawRoundedRect(r.translated(0, 8 * u), radius, radius);

    QPainterPath clip;
    clip.addRoundedRect(r, radius, radius);
    p.save();
    p.setClipPath(clip);
    switch (it.kind) {
    case Kind::Game:
    case Kind::Running:
        if (!it.game.icon.isNull()) {
            p.drawPixmap(r.toRect(), it.game.icon);
        } else {
            const QColor c = Hue(it.game.title);
            QLinearGradient g(r.topLeft(), r.bottomRight());
            g.setColorAt(0, c.lighter(115));
            g.setColorAt(1, c.darker(170));
            p.fillRect(r, g);
            p.setPen(Qt::white);
            p.setFont(Font(30 * u, QFont::ExtraBold));
            p.drawText(r.adjusted(22 * u, 22 * u, -22 * u, -22 * u),
                       Qt::AlignLeft | Qt::AlignBottom | Qt::TextWordWrap, it.game.title);
        }
        break;
    case Kind::AllSoftware: {
        p.fillRect(r, Panel);
        p.setBrush(QColor(174, 180, 189, 140));
        const qreal s = 50 * u, g = 10 * u;
        const QPointF c = r.center() - QPointF(0, 18 * u);
        for (int i = 0; i < 4; ++i) {
            const QRectF sq(c.x() - s - g / 2 + (i % 2) * (s + g), c.y() - s - g / 2 + (i / 2) * (s + g), s, s);
            p.drawRoundedRect(sq, 9 * u, 9 * u);
        }
        p.setPen(Text);
        p.setFont(Font(23 * u));
        p.drawText(r.adjusted(0, 0, 0, -26 * u), Qt::AlignHCenter | Qt::AlignBottom, tr("All Software"));
        break;
    }
    case Kind::Installing: {
        p.fillRect(r, Panel);
        p.setPen(Text);
        p.setFont(Font(26 * u, QFont::Bold));
        p.drawText(r.adjusted(24 * u, 24 * u, -24 * u, -90 * u), Qt::AlignLeft | Qt::AlignBottom | Qt::TextWordWrap, it.game.title);
        const QRectF bar(r.left() + 24 * u, r.bottom() - 56 * u, r.width() - 48 * u, 10 * u);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 50));
        p.drawRoundedRect(bar, 5 * u, 5 * u);
        p.setBrush(Accent);
        p.drawRoundedRect(QRectF(bar.left(), bar.top(), bar.width() * std::clamp(it.percent, 0, 100) / 100.0, bar.height()), 5 * u, 5 * u);
        p.setPen(TextDim);
        p.setFont(Font(19 * u, QFont::Normal));
        p.drawText(QPointF(bar.left(), bar.bottom() + 28 * u), tr("Downloading... %1%").arg(it.percent));
        break;
    }
    case Kind::Empty:
        p.fillRect(r, Panel);
        p.setPen(Text);
        p.setFont(Font(26 * u, QFont::Bold));
        p.drawText(r.adjusted(24 * u, 0, -24 * u, -40 * u), Qt::AlignCenter | Qt::TextWordWrap,
                   tr("No games yet"));
        p.setPen(TextDim);
        p.setFont(Font(19 * u, QFont::Normal));
        p.drawText(r.adjusted(24 * u, 60 * u, -24 * u, 0), Qt::AlignCenter | Qt::TextWordWrap,
                   tr("Press A to add a games folder"));
        break;
    }
    p.restore();

    if (selected && zone == Zone::Row) {
        const qreal pulse = 0.5 + 0.5 * std::sin(glow_phase * 2 * std::numbers::pi);
        QColor glow = Accent;
        glow.setAlphaF(0.25 + 0.2 * pulse);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(glow, 14 * u));
        p.drawRoundedRect(r.adjusted(-8 * u, -8 * u, 8 * u, 8 * u), radius + 8 * u, radius + 8 * u);
        p.setPen(QPen(Accent.lighter(100 + int(20 * pulse)), 5.5 * u));
        p.drawRoundedRect(r.adjusted(-8 * u, -8 * u, 8 * u, 8 * u), radius + 8 * u, radius + 8 * u);
    }
    if (it.kind == Kind::Running) {
        p.setFont(Font(19 * u, QFont::Bold));
        const QString text = tr("Running");
        const qreal tw = QFontMetricsF(p.font()).horizontalAdvance(text);
        const QRectF pill(r.center().x() - (tw + 44 * u) / 2, r.bottom() - 17 * u, tw + 44 * u, 34 * u);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(56, 60, 69));
        p.drawRoundedRect(pill, 17 * u, 17 * u);
        p.setBrush(QColor(61, 220, 151));
        p.drawEllipse(QPointF(pill.left() + 18 * u, pill.center().y()), 5 * u, 5 * u);
        p.setPen(Text);
        p.drawText(pill.adjusted(30 * u, 0, 0, 0), Qt::AlignVCenter | Qt::AlignLeft, text);
    }

}

void Home::PaintDock(QPainter& p) {
    const qreal u = Unit();
    for (int i = 0; i < dock.size(); ++i) {
        QRectF r = DockRect(i);
        const bool focus = zone == Zone::Dock && i == dock_sel;
        if (focus) {
            r = r.adjusted(-5 * u, -5 * u, 5 * u, 5 * u);
        }
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 60));
        p.drawEllipse(r.translated(0, 4 * u));
        p.setBrush(focus ? QColor(90, 98, 112, 235) : DockFill);
        p.drawEllipse(r);
        if (focus) {
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(Accent, 5 * u));
            p.drawEllipse(r);
        }
        const qreal s = r.width() * 0.48;
        PaintIcon(p, dock[i].icon, QRectF(r.center().x() - s / 2, r.center().y() - s / 2, s, s), dock[i].color);
        if (focus) {
            p.setFont(Font(20 * u));
            const qreal tw = QFontMetricsF(p.font()).horizontalAdvance(dock[i].label);
            const QRectF tip(r.center().x() - tw / 2 - 16 * u, r.top() - 62 * u, tw + 32 * u, 44 * u);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(56, 60, 69));
            p.drawRoundedRect(tip, 10 * u, 10 * u);
            p.setPen(Text);
            p.drawText(tip, Qt::AlignCenter, dock[i].label);
        }
    }
}

void Home::PaintBottomBar(QPainter& p) {
    const qreal u = Unit();
    const qreal y = 988 * u;
    p.setPen(QPen(QColor(255, 255, 255, 60), 2.5 * u));
    p.drawLine(QPointF(20 * u, y), QPointF(width() - 20 * u, y));
    // Controller glyph
    p.setPen(QPen(Text, 2.2 * u));
    p.setBrush(Qt::NoBrush);
    const QRectF pad(48 * u, y + 24 * u, 90 * u, 40 * u);
    p.drawRoundedRect(QRectF(pad.left(), pad.top(), 18 * u, pad.height()), 9 * u, 9 * u);
    p.drawRoundedRect(QRectF(pad.right() - 18 * u, pad.top(), 18 * u, pad.height()), 9 * u, 9 * u);
    p.drawRoundedRect(QRectF(pad.left() + 20 * u, pad.top() + 2 * u, pad.width() - 40 * u, pad.height() - 4 * u), 3 * u, 3 * u);

    // Hints: (+) Options   (A) Start
    QString start = tr("Start");
    if (mode == Mode::Settings) {
        start = tr("Open");
    } else if (mode == Mode::Users) {
        start = tr("OK");
    } else if (mode == Mode::Album) {
        start = tr("View");
    } else if (mode == Mode::Viewer) {
        start = QString();
    } else if (zone == Zone::Avatar) {
        start = avatar_sel < users.size() ? tr("Options") : tr("Add User");
    } else if (mode == Mode::Library) {
        start = tr("Start");
    } else if (zone == Zone::Row && !items.isEmpty()) {
        const Kind k = items[sel].kind;
        start = k == Kind::Running ? tr("Resume") : k == Kind::Game ? tr("Start") : k == Kind::Empty ? tr("Add") : tr("Open");
    } else if (zone == Zone::Dock) {
        start = tr("Open");
    }
    p.setFont(Font(28 * u, QFont::Normal));
    const QFontMetricsF fm(p.font());
    qreal x = width() - 48 * u;
    const qreal cy = y + 46 * u;
    const auto hint = [&](const QString& glyph, const QString& label) {
        const qreal lw = fm.horizontalAdvance(label);
        x -= lw;
        p.setPen(Text);
        p.drawText(QPointF(x, cy + 10 * u), label);
        x -= 48 * u;
        p.setPen(Qt::NoPen);
        p.setBrush(Text);
        p.drawEllipse(QRectF(x, cy - 18 * u, 36 * u, 36 * u));
        p.setPen(Base);
        p.setFont(Font(22 * u, QFont::ExtraBold));
        p.drawText(QRectF(x, cy - 18 * u, 36 * u, 36 * u), Qt::AlignCenter, glyph);
        p.setFont(Font(28 * u, QFont::Normal));
        x -= 44 * u;
    };
    if (!start.isEmpty()) {
        hint(QStringLiteral("A"), start);
    }
    if (mode == Mode::Home) {
        hint(QStringLiteral("+"), tr("Options"));
    } else {
        if (mode == Mode::Album || mode == Mode::Viewer) {
            hint(QStringLiteral("+"), tr("Options"));
        }
        hint(QStringLiteral("B"), tr("Back"));
    }
}

// ---------- Users, Album ----------

QRectF Home::AvatarRect(int index) const {
    const qreal u = Unit();
    return QRectF(36 * u + index * 86 * u, 36 * u, 72 * u, 72 * u);
}

QRectF Home::UserCardRect(int index) const {
    const qreal u = Unit();
    const int count = int(users.size()) + 1;
    const qreal w = 170 * u, gap = 16 * u;
    const qreal total = count * w + (count - 1) * gap;
    const qreal top = height() * 0.5 + 60 * u;
    return QRectF((width() - total) / 2 + index * (w + gap), top, w, 220 * u);
}

void Home::PickUserThenStart(const GameEntry& game) {
    if (users.size() > 1) {
        pending_start = game;
        has_pending = true;
        user_pick = 0;
        for (int i = 0; i < users.size(); ++i) {
            if (users[i].index == current_user) user_pick = i;
        }
        mode = Mode::Users;
        update();
        return;
    }
    if (users.size() == 1 && actions.set_user) {
        actions.set_user(users[0].index);
    }
    if (actions.start) {
        actions.start(game);
    }
}

void Home::UserMenu(int user) {
    if (user < 0 || user >= users.size()) return;
    const UserEntry u = users[user];
    QMenu menu(this);
    menu.addAction(tr("Play as %1").arg(u.name), this, [this, u] {
        current_user = u.index;
        if (actions.set_user) actions.set_user(u.index);
        update();
    });
    if (actions.change_user_photo) {
        menu.addAction(tr("Change photo"), this, [this, u] { actions.change_user_photo(u.index); });
    }
    if (actions.change_user_picture) {
        menu.addAction(tr("Change name"), this, [this, u] { actions.change_user_picture(u.index); });
    }
    if (actions.add_user) {
        menu.addAction(tr("Add user"), this, [this] { actions.add_user(); });
    }
    if (actions.settings_category) {
        menu.addAction(tr("Manage users"), this, [this] { actions.settings_category(5); });
    }
    const QRectF a = mode == Mode::Settings ? GridRect(ProfileCard) : AvatarRect(user);
    menu.exec(mapToGlobal(QPoint(int(a.left() + (mode == Mode::Settings ? 20 : 0)),
                                 int(mode == Mode::Settings ? a.top() + 20 : a.bottom() + 40))));
}

void Home::PaintUsers(QPainter& p) {
    const qreal u = Unit();
    p.fillRect(rect(), QColor(8, 10, 14, 150));
    const QRectF sheet(0, height() * 0.5 - 40 * u, width(), height() * 0.5 + 40 * u);
    p.fillRect(sheet, QColor(240, 240, 240));
    p.setPen(QColor(40, 40, 40));
    p.setFont(Font(30 * u, QFont::Normal));
    p.drawText(QPointF(70 * u, sheet.top() + 70 * u), tr("Select a user."));
    p.setPen(QPen(QColor(40, 40, 40), 1.5 * u));
    p.drawLine(QPointF(30 * u, sheet.top() + 110 * u), QPointF(width() - 30 * u, sheet.top() + 110 * u));
    for (int i = 0; i <= users.size(); ++i) {
        const QRectF r = UserCardRect(i);
        if (i < users.size()) {
            const QRectF pic(r.left(), r.top(), r.width(), r.width());
            p.fillRect(pic, Hue(users[i].name));
            if (!users[i].icon.isNull()) p.drawPixmap(pic.toRect(), users[i].icon);
            p.fillRect(QRectF(r.left(), pic.bottom(), r.width(), r.height() - r.width()), Qt::white);
            p.setPen(QColor(40, 40, 40));
            p.setFont(Font(22 * u, QFont::Normal));
            p.drawText(QRectF(r.left(), pic.bottom(), r.width(), r.height() - r.width()), Qt::AlignCenter, users[i].name);
        } else {
            const QRectF c(r.center().x() - 32 * u, r.top() + 60 * u, 64 * u, 64 * u);
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(QColor(110, 110, 110), 2.5 * u));
            p.drawEllipse(c);
            p.drawLine(QPointF(c.center().x(), c.top() + 18 * u), QPointF(c.center().x(), c.bottom() - 18 * u));
            p.drawLine(QPointF(c.left() + 18 * u, c.center().y()), QPointF(c.right() - 18 * u, c.center().y()));
        }
        if (i == user_pick) {
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(Accent, 6 * u));
            p.drawRect(r.adjusted(-4 * u, -4 * u, 4 * u, 4 * u));
        }
    }
}

void Home::LoadAlbum() {
    shots.clear();
    QDirIterator it(album_folder, {QStringLiteral("*.png"), QStringLiteral("*.jpg"), QStringLiteral("*.jpeg")}, QDir::Files);
    while (it.hasNext()) {
        const QFileInfo info(it.next());
        Shot s;
        s.path = info.absoluteFilePath();
        s.when = info.lastModified();
        // Captures are named <16-digit program id>_<date>.png
        bool ok = false;
        const quint64 id = info.fileName().left(16).toULongLong(&ok, 16);
        s.program_id = ok ? id : 0;
        shots.push_back(s);
    }
    std::sort(shots.begin(), shots.end(), [](const Shot& a, const Shot& b) { return a.when > b.when; });
    grid_sel = 0;
    grid_scroll = 0;
}

QPixmap Home::Thumb(int index) {
    if (index < 0 || index >= shots.size()) return {};
    const QString& path = shots[index].path;
    if (const auto found = thumbs.constFind(path); found != thumbs.constEnd()) return *found;
    QImageReader reader(path);
    const QSize full = reader.size();
    if (full.isValid()) reader.setScaledSize(full.scaled(480, 270, Qt::KeepAspectRatioByExpanding));
    const QPixmap pm = QPixmap::fromImage(reader.read());
    thumbs.insert(path, pm);
    return pm;
}

QString Home::GameTitleFor(quint64 program_id) const {
    for (const auto& g : games) {
        if (g.program_id == program_id) return g.title;
    }
    return {};
}

void Home::PaintViewer(QPainter& p) {
    const qreal u = Unit();
    p.fillRect(rect(), QColor(6, 7, 9));
    if (grid_sel < 0 || grid_sel >= shots.size()) return;
    const Shot& s = shots[grid_sel];
    const QImage img(s.path);
    if (!img.isNull()) {
        const QRectF area(40 * u, 40 * u, width() - 80 * u, 900 * u);
        const QSize fit = img.size().scaled(area.size().toSize(), Qt::KeepAspectRatio);
        p.drawImage(QRectF(area.center().x() - fit.width() / 2.0, area.center().y() - fit.height() / 2.0, fit.width(), fit.height()), img);
    }
    p.setPen(Text);
    p.setFont(Font(24 * u));
    const QString title = GameTitleFor(s.program_id);
    p.drawText(QPointF(60 * u, 1040 * u), (title.isEmpty() ? QString() : title + QStringLiteral("   ")) +
                                             QLocale::system().toString(s.when, QLocale::ShortFormat));
    p.setPen(TextDim);
    p.drawText(QRectF(0, 1015 * u, width(), 40 * u), Qt::AlignCenter, QStringLiteral("%1 / %2").arg(grid_sel + 1).arg(shots.size()));
}

// ---------- All Software and Settings grids ----------

void Home::SetMode(Mode m) {
    mode = m;
    grid_sel = 0;
    grid_scroll = 0;
    if (m == Mode::Home) {
        zone = Zone::Row;
    }
    if (!frame_timer.isActive() && isVisible()) {
        frame_timer.start();
    }
    update();
}

int Home::GridCount() const {
    switch (mode) {
    case Mode::Settings: return CardCount;
    case Mode::Library: return int(games.size());
    case Mode::Album: return int(shots.size());
    default: return 0;
    }
}

int Home::GridColumns() const {
    const qreal u = Unit();
    if (mode == Mode::Settings) {
        return std::clamp(int((width() - 140 * u + 36 * u) / (380 * u + 36 * u)), 1, 4);
    }
    if (mode == Mode::Album) {
        return std::max(1, int((width() - 180 * u + 26 * u) / (300 * u + 26 * u)));
    }
    return std::max(1, int((width() - 180 * u + 36 * u) / (230 * u + 36 * u)));
}

QRectF Home::GridRect(int index) const {
    const qreal u = Unit();
    const int cols = GridColumns();
    const bool album = mode == Mode::Album;
    const qreal gap = album ? 26 * u : 36 * u;
    const qreal w = mode == Mode::Settings ? 380 * u : album ? 300 * u : 230 * u;
    const qreal h = mode == Mode::Settings ? 196 * u : album ? 169 * u : 230 * u;
    const qreal cell_h = mode == Mode::Settings ? h + 30 * u : album ? h + 26 * u : h + 74 * u;
    const qreal total = cols * w + (cols - 1) * gap;
    const qreal left = (width() - total) / 2;
    const qreal top = mode == Mode::Settings ? 250 * u : 230 * u;
    const int row = index / cols, col = index % cols;
    return QRectF(left + col * (w + gap), top + row * cell_h - grid_scroll, w, h);
}

int Home::HitGrid(const QPointF& p) const {
    for (int i = 0; i < GridCount(); ++i) {
        if (GridRect(i).contains(p)) {
            return i;
        }
    }
    return -1;
}

void Home::MoveGrid(int dx, int dy) {
    const int count = GridCount();
    if (count == 0) {
        return;
    }
    const int cols = GridColumns();
    int next = grid_sel + dx + dy * cols;
    if (dy != 0 && (next < 0 || next >= count)) {
        if (dy < 0 && next < 0) {
            return;
        }
        next = std::min(next, count - 1);
    }
    grid_sel = std::clamp(next, 0, count - 1);
    if (!frame_timer.isActive() && isVisible()) {
        frame_timer.start();
    }
    update();
}

void Home::PaintGrid(QPainter& p) {
    const qreal u = Unit();
    p.setPen(Text);
    p.setFont(Font(44 * u, QFont::Bold));
    p.drawText(QPointF(90 * u, 170 * u), mode == Mode::Settings ? tr("Settings")
                                         : mode == Mode::Album  ? tr("Album")
                                                                : tr("All Software"));
    if (mode == Mode::Album) {
        p.setPen(TextDim);
        p.setFont(Font(22 * u, QFont::Normal));
        p.drawText(QPointF(92 * u, 205 * u), tr("Newest First  |  All (%1)").arg(shots.size()));
    }
    if (mode == Mode::Library) {
        p.setPen(TextDim);
        p.setFont(Font(22 * u, QFont::Normal));
        p.drawText(QPointF(92 * u, 205 * u), games.size() == 1 ? tr("1 game") : tr("%1 games").arg(games.size()));
    }
    p.save();
    p.setClipRect(QRectF(0, 200 * u, width(), 780 * u));
    const qreal pulse = 0.5 + 0.5 * std::sin(glow_phase * 2 * std::numbers::pi);
    for (int i = 0; i < GridCount(); ++i) {
        const QRectF r = GridRect(i);
        if (r.bottom() < 150 * u || r.top() > 1000 * u) {
            continue;
        }
        const qreal radius = 16 * u;
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 70));
        p.drawRoundedRect(r.translated(0, 6 * u), radius, radius);
        if (mode == Mode::Album) {
            QPainterPath clip;
            clip.addRoundedRect(r, 10 * u, 10 * u);
            p.save();
            p.setClipPath(clip, Qt::IntersectClip);
            p.fillRect(r, Panel);
            const QPixmap t = Thumb(i);
            if (!t.isNull()) {
                const QSize fit = t.size().scaled(r.size().toSize(), Qt::KeepAspectRatioByExpanding);
                p.drawPixmap(QRectF(r.center().x() - fit.width() / 2.0, r.center().y() - fit.height() / 2.0, fit.width(), fit.height()), t, t.rect());
            }
            p.restore();
        } else if (mode == Mode::Settings) {
            const SettingsCard& c = Cards[i];
            p.setBrush(QColor(44, 47, 54, overlay ? 230 : 255));
            p.drawRoundedRect(r, radius, radius);
            const QRectF bubble(r.left() + 26 * u, r.top() + 26 * u, 64 * u, 64 * u);
            QColor soft = c.color;
            soft.setAlpha(46);
            p.setBrush(soft);
            p.drawEllipse(bubble);
            PaintIcon(p, QString::fromLatin1(c.icon), bubble.adjusted(16 * u, 16 * u, -16 * u, -16 * u), c.color);
            p.setPen(Text);
            p.setFont(Font(30 * u, QFont::Bold));
            p.drawText(QPointF(r.left() + 28 * u, r.bottom() - 64 * u), Tr(c.title));
            p.setPen(TextDim);
            p.setFont(Font(19 * u, QFont::Normal));
            p.drawText(QPointF(r.left() + 28 * u, r.bottom() - 30 * u), Tr(c.subtitle));
        } else {
            const GameEntry& g = games[i];
            QPainterPath clip;
            clip.addRoundedRect(r, radius, radius);
            p.save();
            p.setClipPath(clip, Qt::IntersectClip);
            if (!g.icon.isNull()) {
                p.drawPixmap(r.toRect(), g.icon);
            } else {
                const QColor c = Hue(g.title);
                QLinearGradient gr(r.topLeft(), r.bottomRight());
                gr.setColorAt(0, c.lighter(115));
                gr.setColorAt(1, c.darker(170));
                p.fillRect(r, gr);
            }
            p.restore();
            p.setPen(i == grid_sel ? Accent : Text);
            p.setFont(Font(20 * u, i == grid_sel ? QFont::Bold : QFont::Normal));
            const QFontMetricsF fm(p.font());
            p.drawText(QPointF(r.left() + 4 * u, r.bottom() + 36 * u),
                       fm.elidedText(g.title, Qt::ElideRight, r.width()));
            if (has_running && g.program_id == running.program_id && g.path == running.path) {
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(61, 220, 151));
                p.drawEllipse(QPointF(r.right() - 20 * u, r.top() + 20 * u), 8 * u, 8 * u);
            }
        }
        if (i == grid_sel) {
            QColor glow = Accent;
            glow.setAlphaF(0.25 + 0.2 * pulse);
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(glow, 12 * u));
            p.drawRoundedRect(r.adjusted(-7 * u, -7 * u, 7 * u, 7 * u), radius + 7 * u, radius + 7 * u);
            p.setPen(QPen(Accent, 5 * u));
            p.drawRoundedRect(r.adjusted(-7 * u, -7 * u, 7 * u, 7 * u), radius + 7 * u, radius + 7 * u);
        }
    }
    p.restore();
    if (mode == Mode::Album && shots.isEmpty()) {
        p.setPen(TextDim);
        p.setFont(Font(26 * u, QFont::Normal));
        p.drawText(QRectF(0, 400 * u, width(), 100 * u), Qt::AlignCenter, tr("No screenshots yet. Press the Capture button during a game."));
    }
    if (mode == Mode::Library && games.isEmpty()) {
        p.setPen(TextDim);
        p.setFont(Font(26 * u, QFont::Normal));
        p.drawText(QRectF(0, 400 * u, width(), 100 * u), Qt::AlignCenter, tr("No games yet. Use Add Games on Home to add a games folder."));
    }
}

void Home::PaintIcon(QPainter& p, const QString& name, const QRectF& r, const QColor& color) {
    const qreal w = r.width();
    p.save();
    p.setPen(QPen(color, w * 0.085, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    if (name == QStringLiteral("grid")) {
        const qreal s = w * 0.4, g = w * 0.18;
        for (int i = 0; i < 4; ++i) {
            p.drawRoundedRect(QRectF(r.left() + (i % 2) * (s + g) + w * 0.01, r.top() + (i / 2) * (s + g) + w * 0.01, s, s), w * 0.08, w * 0.08);
        }
    } else if (name == QStringLiteral("plus")) {
        p.drawRoundedRect(r.adjusted(w * 0.05, w * 0.05, -w * 0.05, -w * 0.05), w * 0.2, w * 0.2);
        p.drawLine(QPointF(r.center().x(), r.top() + w * 0.3), QPointF(r.center().x(), r.bottom() - w * 0.3));
        p.drawLine(QPointF(r.left() + w * 0.3, r.center().y()), QPointF(r.right() - w * 0.3, r.center().y()));
    } else if (name == QStringLiteral("album")) {
        const QRectF f(r.left(), r.top() + w * 0.18, w * 0.8, w * 0.68);
        p.drawRoundedRect(f, w * 0.08, w * 0.08);
        p.drawPolyline(QPolygonF({QPointF(f.left() + w * 0.06, f.bottom() - w * 0.08), QPointF(f.left() + w * 0.28, f.top() + w * 0.32), QPointF(f.left() + w * 0.45, f.bottom() - w * 0.2), QPointF(f.left() + w * 0.56, f.top() + w * 0.42), QPointF(f.right() - w * 0.06, f.bottom() - w * 0.08)}));
        p.drawPolyline(QPolygonF({QPointF(r.left() + w * 0.2, r.top() + w * 0.08), QPointF(r.right(), r.top() + w * 0.08), QPointF(r.right(), r.bottom() - w * 0.3)}));
    } else if (name == QStringLiteral("pad")) {
        QPainterPath body;
        body.addRoundedRect(QRectF(r.left(), r.top() + w * 0.22, w, w * 0.56), w * 0.26, w * 0.26);
        p.drawPath(body);
        p.drawLine(QPointF(r.left() + w * 0.28, r.center().y() - w * 0.1), QPointF(r.left() + w * 0.28, r.center().y() + w * 0.1));
        p.drawLine(QPointF(r.left() + w * 0.18, r.center().y()), QPointF(r.left() + w * 0.38, r.center().y()));
        p.setBrush(color);
        p.drawEllipse(QPointF(r.right() - w * 0.3, r.center().y() - w * 0.05), w * 0.035, w * 0.035);
        p.drawEllipse(QPointF(r.right() - w * 0.2, r.center().y() + w * 0.06), w * 0.035, w * 0.035);
    } else if (name == QStringLiteral("gear")) {
        p.drawEllipse(r.center(), w * 0.17, w * 0.17);
        for (int i = 0; i < 8; ++i) {
            const qreal a = i * std::numbers::pi / 4;
            p.drawLine(r.center() + QPointF(std::cos(a), std::sin(a)) * w * 0.3, r.center() + QPointF(std::cos(a), std::sin(a)) * w * 0.47);
        }
    } else if (name == QStringLiteral("screen")) {
        const qreal c = w * 0.28;
        p.drawPolyline(QPolygonF({QPointF(r.left(), r.top() + c), r.topLeft(), QPointF(r.left() + c, r.top())}));
        p.drawPolyline(QPolygonF({QPointF(r.right() - c, r.top()), r.topRight(), QPointF(r.right(), r.top() + c)}));
        p.drawPolyline(QPolygonF({QPointF(r.right(), r.bottom() - c), r.bottomRight(), QPointF(r.right() - c, r.bottom())}));
        p.drawPolyline(QPolygonF({QPointF(r.left() + c, r.bottom()), r.bottomLeft(), QPointF(r.left(), r.bottom() - c)}));
    } else if (name == QStringLiteral("compass")) {
        p.drawEllipse(r);
        QPainterPath needle;
        needle.moveTo(r.center().x() + w * 0.2, r.center().y() - w * 0.2);
        needle.lineTo(r.center().x() + w * 0.06, r.center().y() + w * 0.06);
        needle.lineTo(r.center().x() - w * 0.2, r.center().y() + w * 0.2);
        needle.lineTo(r.center().x() - w * 0.06, r.center().y() - w * 0.06);
        needle.closeSubpath();
        p.drawPath(needle);
    } else if (name == QStringLiteral("download")) {
        p.drawLine(QPointF(r.center().x(), r.top()), QPointF(r.center().x(), r.top() + w * 0.62));
        p.drawPolyline(QPolygonF({QPointF(r.center().x() - w * 0.24, r.top() + w * 0.4), QPointF(r.center().x(), r.top() + w * 0.64), QPointF(r.center().x() + w * 0.24, r.top() + w * 0.4)}));
        p.drawPolyline(QPolygonF({QPointF(r.left(), r.top() + w * 0.66), QPointF(r.left(), r.bottom()), QPointF(r.right(), r.bottom()), QPointF(r.right(), r.top() + w * 0.66)}));
    } else if (name == QStringLiteral("globe")) {
        p.drawEllipse(r);
        p.drawEllipse(QRectF(r.center().x() - w * 0.22, r.top(), w * 0.44, w));
        p.drawLine(QPointF(r.left(), r.center().y()), QPointF(r.right(), r.center().y()));
    } else if (name == QStringLiteral("folder")) {
        QPainterPath f;
        f.moveTo(r.left(), r.top() + w * 0.2);
        f.lineTo(r.left() + w * 0.38, r.top() + w * 0.2);
        f.lineTo(r.left() + w * 0.48, r.top() + w * 0.32);
        f.lineTo(r.right(), r.top() + w * 0.32);
        f.lineTo(r.right(), r.bottom() - w * 0.12);
        f.lineTo(r.left(), r.bottom() - w * 0.12);
        f.closeSubpath();
        p.drawPath(f);
    } else if (name == QStringLiteral("monitor")) {
        p.drawRoundedRect(QRectF(r.left(), r.top() + w * 0.08, w, w * 0.62), w * 0.08, w * 0.08);
        p.drawLine(QPointF(r.center().x(), r.top() + w * 0.7), QPointF(r.center().x(), r.bottom() - w * 0.06));
        p.drawLine(QPointF(r.left() + w * 0.28, r.bottom() - w * 0.06), QPointF(r.right() - w * 0.28, r.bottom() - w * 0.06));
    } else if (name == QStringLiteral("speaker")) {
        QPainterPath sp;
        sp.moveTo(r.left(), r.top() + w * 0.36);
        sp.lineTo(r.left() + w * 0.2, r.top() + w * 0.36);
        sp.lineTo(r.left() + w * 0.48, r.top() + w * 0.1);
        sp.lineTo(r.left() + w * 0.48, r.bottom() - w * 0.1);
        sp.lineTo(r.left() + w * 0.2, r.bottom() - w * 0.36);
        sp.lineTo(r.left(), r.bottom() - w * 0.36);
        sp.closeSubpath();
        p.drawPath(sp);
        p.drawArc(QRectF(r.left() + w * 0.42, r.top() + w * 0.25, w * 0.32, w * 0.5), -50 * 16, 100 * 16);
        p.drawArc(QRectF(r.left() + w * 0.42, r.top() + w * 0.08, w * 0.56, w * 0.84), -50 * 16, 100 * 16);
    } else if (name == QStringLiteral("cpu")) {
        p.drawRoundedRect(r.adjusted(w * 0.2, w * 0.2, -w * 0.2, -w * 0.2), w * 0.06, w * 0.06);
        for (int i = 0; i < 3; ++i) {
            const qreal o = r.left() + w * (0.32 + i * 0.18);
            p.drawLine(QPointF(o, r.top()), QPointF(o, r.top() + w * 0.18));
            p.drawLine(QPointF(o, r.bottom()), QPointF(o, r.bottom() - w * 0.18));
            const qreal v = r.top() + w * (0.32 + i * 0.18);
            p.drawLine(QPointF(r.left(), v), QPointF(r.left() + w * 0.18, v));
            p.drawLine(QPointF(r.right(), v), QPointF(r.right() - w * 0.18, v));
        }
    } else if (name == QStringLiteral("users")) {
        p.drawEllipse(QPointF(r.left() + w * 0.36, r.top() + w * 0.3), w * 0.17, w * 0.17);
        p.drawArc(QRectF(r.left() + w * 0.04, r.top() + w * 0.56, w * 0.64, w * 0.6), 0, 180 * 16);
        p.drawEllipse(QPointF(r.left() + w * 0.72, r.top() + w * 0.36), w * 0.13, w * 0.13);
        p.drawArc(QRectF(r.left() + w * 0.56, r.top() + w * 0.6, w * 0.44, w * 0.5), 0, 120 * 16);
    } else if (name == QStringLiteral("keyboard")) {
        p.drawRoundedRect(QRectF(r.left(), r.top() + w * 0.2, w, w * 0.6), w * 0.08, w * 0.08);
        for (int i = 0; i < 4; ++i) {
            p.drawPoint(QPointF(r.left() + w * (0.2 + i * 0.2), r.top() + w * 0.4));
        }
        p.drawLine(QPointF(r.left() + w * 0.25, r.top() + w * 0.62), QPointF(r.right() - w * 0.25, r.top() + w * 0.62));
    } else if (name == QStringLiteral("person")) {
        p.drawEllipse(QPointF(r.center().x(), r.top() + w * 0.3), w * 0.2, w * 0.2);
        p.drawArc(QRectF(r.left() + w * 0.12, r.top() + w * 0.58, w * 0.76, w * 0.7), 0, 180 * 16);
    } else if (name == QStringLiteral("music")) {
        p.drawEllipse(QPointF(r.left() + w * 0.24, r.bottom() - w * 0.18), w * 0.15, w * 0.12);
        p.drawEllipse(QPointF(r.right() - w * 0.2, r.bottom() - w * 0.28), w * 0.15, w * 0.12);
        p.drawLine(QPointF(r.left() + w * 0.39, r.bottom() - w * 0.18), QPointF(r.left() + w * 0.39, r.top() + w * 0.2));
        p.drawLine(QPointF(r.right() - w * 0.05, r.bottom() - w * 0.28), QPointF(r.right() - w * 0.05, r.top() + w * 0.06));
        p.drawLine(QPointF(r.left() + w * 0.39, r.top() + w * 0.2), QPointF(r.right() - w * 0.05, r.top() + w * 0.06));
    } else if (name == QStringLiteral("key")) {
        p.drawEllipse(QPointF(r.left() + w * 0.28, r.center().y()), w * 0.2, w * 0.2);
        p.drawLine(QPointF(r.left() + w * 0.48, r.center().y()), QPointF(r.right(), r.center().y()));
        p.drawLine(QPointF(r.right() - w * 0.08, r.center().y()), QPointF(r.right() - w * 0.08, r.center().y() + w * 0.18));
        p.drawLine(QPointF(r.right() - w * 0.26, r.center().y()), QPointF(r.right() - w * 0.26, r.center().y() + w * 0.14));
    } else if (name == QStringLiteral("power")) {
        p.drawLine(QPointF(r.center().x(), r.top()), QPointF(r.center().x(), r.center().y()));
        p.drawArc(r.adjusted(w * 0.05, w * 0.12, -w * 0.05, w * 0.02), 60 * 16, -300 * 16);
    }
    p.restore();
}

} // namespace SwatchHub

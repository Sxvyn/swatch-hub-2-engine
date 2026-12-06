// SPDX-FileCopyrightText: Copyright 2026 Swatch Hub 2 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Swatch Hub 2 Home: the console-style home screen (tile row, dock, top bar, button hints).
// It runs in two modes:
//  - Embedded: fills the main window when no game is running (the app's start screen).
//  - Overlay: a see-through top-level window over a paused game, opened with the Home button.
// It only depends on Qt; MainWindow feeds it games and wires its actions.

#pragma once

#include <functional>
#include <QDateTime>
#include <QHash>
#include <QImage>
#include <QPixmap>
#include <QString>
#include <QTimer>
#include <QVector>
#include <QWidget>

namespace SwatchHub {

struct GameEntry {
    QString title;
    QString path;
    quint64 program_id = 0;
    QPixmap icon;
    qint64 last_played = 0; // seconds since epoch, 0 = never
};

struct UserEntry {
    QString name;
    QPixmap icon;
    int index = 0; // the emulated console's user slot
};

/// A download in progress; shown on Home with a progress bar.
struct InstallEntry {
    QString title;
    int percent = 0;
};

/// Menu sounds Home asks for (HomeActions::sound).
enum HomeSound { SoundMove, SoundSelect, SoundBack, SoundOpen };

struct HomeActions {
    std::function<void(const GameEntry&)> start;
    std::function<void()> resume;     // overlay: back to the paused game
    std::function<void()> close_game; // overlay: quit the running game (already confirmed)
    std::function<void()> all_software;
    std::function<void()> add_games;
    std::function<void()> album;
    std::function<void()> controllers;
    std::function<void()> settings;
    std::function<void()> fullscreen;
    std::function<void()> quit;
    std::function<void(const GameEntry&)> properties;
    /// Opens the full settings on one category: 0 General, 1 Library, 2 Graphics, 3 Audio,
    /// 4 Controls, 5 System, 6 Multiplayer, 7 Shortcuts.
    std::function<void(int)> settings_category;
    /// Looks for a newer Swatch Hub 2 on GitHub and offers to install it.
    std::function<void()> check_updates;
    /// Makes `index` the user whose saves are used.
    std::function<void(int)> set_user;
    /// Creates a user (asks for a name and picture); MainWindow then calls SetUsers.
    std::function<void()> add_user;
    std::function<void(int)> change_user_picture;
    /// Opens the built-in web browser.
    std::function<void()> web;
    /// Lets the player pick the folder downloads go to.
    std::function<void()> choose_downloads_folder;
    /// Picks a new photo for user `index`.
    std::function<void(int)> change_user_photo;
    /// Settings cards: menu sounds and music; installing keys and firmware.
    std::function<void()> sound_settings;
    std::function<void()> keys_firmware;
    /// Plays a menu sound (HomeSound).
    std::function<void(int)> sound;
    /// Home appeared (true) or went away (false); drives the Home music.
    std::function<void(bool)> visible;
};

class Home final : public QWidget {
public:
    Home(HomeActions actions, QWidget* parent);
    ~Home() override;

    void SetGames(QVector<GameEntry> games);
    /// The game that is running (shown first, marked Running); call ClearRunning() when it ends.
    void SetRunning(const GameEntry& game);
    void ClearRunning();
    bool HasRunning() const { return has_running; }
    void SetUserName(const QString& name);
    void SetUsers(QVector<UserEntry> users, int current);
    void SetInstalls(QVector<InstallEntry> installs);
    /// Screenshots live here (newest first in Album).
    void SetAlbumFolder(const QString& folder);
    /// The paused game's last frame, drawn behind the overlay.
    void SetBackdrop(const QImage& frame);

    /// Shows Home as a see-through window over `over` (the game window), with the game paused.
    void ShowOverlay(QWidget* over);
    /// Shows Home inside `container`, covering it (no game running).
    void ShowEmbedded(QWidget* container);
    bool IsOverlay() const { return overlay; }

    /// Navigation from a controller: Left/Right/Up/Down, Enter (A), Escape (B), Menu (X / +).
    void Navigate(Qt::Key key);

protected:
    void paintEvent(QPaintEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    enum class Zone { Row, Dock, Avatar };
    enum class Mode { Home, Library, Settings, Album, Viewer, Users };
    enum class Kind { Game, Running, AllSoftware, Empty, Installing };
    struct Item {
        Kind kind;
        GameEntry game;
        int percent = 0;
    };
    struct Shot {
        QString path;
        QDateTime when;
        quint64 program_id = 0;
    };
    struct DockButton {
        QString label;
        QString icon;
        QColor color;
        std::function<void()> act;
    };

    void Rebuild();
    void Activate();
    void Back();
    void OpenOptions();
    void ConfirmClose();
    void Move(int dx, int dy);
    void Select(int index);
    void Tick();
    void UpdateBackground();
    void FollowContainer();
    void SetMode(Mode m);
    void MoveGrid(int dx, int dy);
    int GridColumns() const;
    QRectF GridRect(int index) const;
    int GridCount() const;
    int HitGrid(const QPointF& p) const;
    void PaintGrid(QPainter& p);
    void PaintUsers(QPainter& p);
    void PaintViewer(QPainter& p);
    void LoadAlbum();
    QPixmap Thumb(int index);
    QString GameTitleFor(quint64 program_id) const;
    void PickUserThenStart(const GameEntry& game);
    void UserMenu(int user);
    QRectF AvatarRect(int index) const;
    QRectF UserCardRect(int index) const;

    qreal Unit() const;
    QRectF TileRect(int index, qreal scroll) const;
    QRectF DockRect(int index) const;
    qreal TargetScroll() const;
    int HitTile(const QPointF& p) const;
    int HitDock(const QPointF& p) const;

    void PaintBackground(QPainter& p);
    void PaintTopBar(QPainter& p);
    void PaintTile(QPainter& p, int index, const QRectF& r, bool selected);
    void PaintDock(QPainter& p);
    void PaintBottomBar(QPainter& p);
    void PaintIcon(QPainter& p, const QString& name, const QRectF& r, const QColor& color);

    HomeActions actions;
    QVector<GameEntry> games;
    QVector<UserEntry> users;
    int current_user = 0;
    int avatar_sel = 0;
    int user_pick = 0;
    GameEntry pending_start;
    bool has_pending = false;
    QVector<InstallEntry> installs;
    QString album_folder;
    QVector<Shot> shots;
    QHash<QString, QPixmap> thumbs;
    QImage backdrop;
    GameEntry running;
    bool has_running = false;
    QVector<Item> items;
    QVector<DockButton> dock;
    QString user_name;

    Zone zone = Zone::Row;
    Mode mode = Mode::Home;
    int grid_sel = 0;
    qreal grid_scroll = 0;
    int sel = 0;
    int dock_sel = 0;
    qreal scroll = 0;
    qreal glow_phase = 0;
    bool overlay = false;
    bool battery_known = false;
    int battery_percent = 100;
    bool battery_charging = false;

    QWidget* container = nullptr;
    QWidget* over_window = nullptr;
    QPixmap background;
    quint64 background_id = ~0ULL;
    QTimer frame_timer;
    QTimer clock_timer;
};

} // namespace SwatchHub

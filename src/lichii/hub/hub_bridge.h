// SPDX-FileCopyrightText: Copyright 2026 Swatch Hub 2 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Swatch Hub 2 bridge: lets the Swatch Hub 2 home menu control a running game, and hands it
// the library (real titles and icons) after every scan.
//
//  - Hub mode is on when the process was started with SWATCHHUB_BRIDGE=1 in its environment.
//    In hub mode a local socket named "swatchhub2-engine" (\\.\pipe\swatchhub2-engine on
//    Windows) accepts one command per line: status, pause, resume, stop, focus.
//    Replies: "ok <command>", "status <idle|running|paused> <title>", "error <text>".
//    Events pushed to every client: "event started <title>", "event stopped".
//  - The library export runs in every mode: <data dir>/hub/library.json and hub/icons/<id>.png.

#pragma once

#include <functional>
#include <QList>
#include <QString>

class QLocalServer;
class QLocalSocket;
class QObject;
class QStandardItemModel;

namespace HubBridge {

/// True when the hub started this process (SWATCHHUB_BRIDGE=1).
bool Enabled();

struct Actions {
    std::function<QString()> status; // "idle", "running" or "paused", then a space and the title
    std::function<bool()> pause;
    std::function<bool()> resume;
    std::function<bool()> stop;
    std::function<void()> focus;
};

class Server {
public:
    Server(QObject* owner, Actions actions);
    ~Server();
    /// Sends "event <text>" to every connected hub.
    void Broadcast(const QString& event);

private:
    void OnNewConnection();
    void Handle(QLocalSocket* socket, const QString& line);

    QLocalServer* server = nullptr;
    QList<QLocalSocket*> clients;
    Actions actions;
};

/// Writes every game in the model to <data dir>/hub/library.json, with its icon as
/// hub/icons/<16-digit program id>.png.
void ExportLibrary(const QStandardItemModel* model);

} // namespace HubBridge

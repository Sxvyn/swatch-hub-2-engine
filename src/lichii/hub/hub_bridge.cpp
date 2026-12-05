// SPDX-FileCopyrightText: Copyright 2026 Swatch Hub 2 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "lichii/hub/hub_bridge.h"

#include <functional>
#include <QDir>
#include <QFile>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QPixmap>
#include <QSaveFile>
#include <QSet>
#include <QStandardItemModel>
#include <QtGlobal>

#include "common/fs/path_util.h"
#include "common/logging.h"
#include "qt_common/game_list/game_list_p.h"

namespace HubBridge {

namespace {
constexpr char PipeName[] = "swatchhub2-engine";

QString HubDir() {
    return QString::fromStdString(
               Common::FS::GetEdenPathString(Common::FS::EdenPath::EdenDir)) +
           QStringLiteral("/hub");
}
} // namespace

bool Enabled() {
    return qEnvironmentVariableIntValue("SWATCHHUB_BRIDGE") == 1;
}

Server::Server(QObject* owner, Actions actions_) : actions{std::move(actions_)} {
    server = new QLocalServer(owner);
    server->setSocketOptions(QLocalServer::UserAccessOption);
    QLocalServer::removeServer(QString::fromLatin1(PipeName));
    if (!server->listen(QString::fromLatin1(PipeName))) {
        LOG_WARNING(Frontend, "Swatch Hub bridge could not listen: {}",
                    server->errorString().toStdString());
        return;
    }
    QObject::connect(server, &QLocalServer::newConnection, server, [this] { OnNewConnection(); });
    LOG_INFO(Frontend, "Swatch Hub bridge listening on {}", PipeName);
}

Server::~Server() {
    if (server) {
        server->disconnect();
        server->close();
    }
    for (auto* client : std::as_const(clients)) {
        client->disconnect();
    }
}

void Server::OnNewConnection() {
    while (QLocalSocket* socket = server->nextPendingConnection()) {
        clients.append(socket);
        QObject::connect(socket, &QLocalSocket::readyRead, socket, [this, socket] {
            while (socket->canReadLine()) {
                const QString line = QString::fromUtf8(socket->readLine()).trimmed();
                if (!line.isEmpty()) {
                    Handle(socket, line);
                }
            }
        });
        QObject::connect(socket, &QLocalSocket::disconnected, socket, [this, socket] {
            clients.removeAll(socket);
            socket->deleteLater();
        });
    }
}

void Server::Handle(QLocalSocket* socket, const QString& line) {
    const QString command = line.section(QLatin1Char(' '), 0, 0).toLower();
    QString reply;
    const auto run = [&](const std::function<bool()>& fn) {
        reply = (fn && fn()) ? QStringLiteral("ok %1").arg(command)
                             : QStringLiteral("error %1 not possible now").arg(command);
    };
    if (command == QStringLiteral("status")) {
        reply = QStringLiteral("status ") + (actions.status ? actions.status() : QStringLiteral("idle"));
    } else if (command == QStringLiteral("pause")) {
        run(actions.pause);
    } else if (command == QStringLiteral("resume")) {
        run(actions.resume);
    } else if (command == QStringLiteral("stop")) {
        run(actions.stop);
    } else if (command == QStringLiteral("focus")) {
        if (actions.focus) {
            actions.focus();
        }
        reply = QStringLiteral("ok focus");
    } else {
        reply = QStringLiteral("error unknown command");
    }
    socket->write(reply.toUtf8() + '\n');
    socket->flush();
}

void Server::Broadcast(const QString& event) {
    const QByteArray data = QStringLiteral("event %1\n").arg(event).toUtf8();
    for (auto* client : std::as_const(clients)) {
        client->write(data);
        client->flush();
    }
}

void ExportLibrary(const QStandardItemModel* model) {
    if (!model) {
        return;
    }
    const QString dir = HubDir();
    QDir().mkpath(dir + QStringLiteral("/icons"));

    QJsonArray games;
    QSet<qulonglong> seen;
    const std::function<void(const QStandardItem*)> visit = [&](const QStandardItem* parent) {
        for (int row = 0; row < parent->rowCount(); ++row) {
            const QStandardItem* item = parent->child(row);
            if (!item) {
                continue;
            }
            if (item->data(GameListItem::TypeRole).value<GameListItemType>() ==
                GameListItemType::Game) {
                const qulonglong program_id =
                    item->data(GameListItemPath::ProgramIdRole).toULongLong();
                const QString path = item->data(GameListItemPath::FullPathRole).toString();
                if (!path.isEmpty() && !seen.contains(program_id)) {
                    seen.insert(program_id);
                    const QString id =
                        QStringLiteral("%1").arg(program_id, 16, 16, QLatin1Char('0')).toUpper();
                    QJsonObject game{
                        {QStringLiteral("id"), id},
                        {QStringLiteral("title"),
                         item->data(GameListItemPath::TitleRole).toString()},
                        {QStringLiteral("path"), path},
                        {QStringLiteral("type"),
                         item->data(GameListItemPath::FileTypeRole).toString()},
                        {QStringLiteral("switch2"),
                         item->data(GameListItemPath::Switch2Role).toBool()},
                    };
                    const QVariant deco = item->data(Qt::DecorationRole);
                    QPixmap icon = deco.value<QPixmap>();
                    if (icon.isNull()) {
                        icon = deco.value<QIcon>().pixmap(256, 256);
                    }
                    if (!icon.isNull()) {
                        const QString icon_path = dir + QStringLiteral("/icons/") + id +
                                                  QStringLiteral(".png");
                        if (icon.save(icon_path, "PNG")) {
                            game.insert(QStringLiteral("icon"), icon_path);
                        }
                    }
                    games.append(game);
                }
            }
            visit(item);
        }
    };
    visit(model->invisibleRootItem());

    QSaveFile file(dir + QStringLiteral("/library.json"));
    if (!file.open(QIODevice::WriteOnly)) {
        return;
    }
    const QJsonObject root{{QStringLiteral("version"), 1}, {QStringLiteral("games"), games}};
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    file.commit();
    LOG_INFO(Frontend, "Swatch Hub library export: {} games", games.size());
}

} // namespace HubBridge

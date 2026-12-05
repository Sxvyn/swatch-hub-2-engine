// SPDX-FileCopyrightText: Copyright 2026 Swatch Hub 2 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Swatch Hub 2's web browser (the Web button on Home) and the downloads it starts.
// Built only when Qt WebEngine is available (SWATCH_HAS_WEBENGINE).

#pragma once

#include <functional>
#include <QHash>
#include <QPointer>
#include <QVector>
#include <QWidget>

#include "lichii/swatch/swatch_home.h"

class QLineEdit;
class QToolButton;
class QWebEngineDownloadRequest;
class QWebEngineProfile;
class QWebEngineView;

namespace SwatchHub {

/// A full-window browser: Back, Forward, Reload, Home (Google), an address/search box and Close.
class Browser final : public QWidget {
public:
    explicit Browser(QWidget* parent = nullptr);
    ~Browser() override;

    /// Called after the window closes.
    std::function<void()> on_closed;

    void OpenHome();

protected:
    void closeEvent(QCloseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    void Go(const QString& text);

    QWebEngineView* view = nullptr;
    QLineEdit* address = nullptr;
    QToolButton* back = nullptr;
    QToolButton* forward = nullptr;
};

/// Tracks the browser's downloads and saves them into the folder the player chose.
class Downloads final : public QObject {
public:
    explicit Downloads(QObject* parent);
    ~Downloads() override;

    /// Returns the folder to save into; empty cancels the download.
    std::function<QString()> folder;
    /// The downloads still running, for Home's progress tiles.
    std::function<void(const QVector<InstallEntry>&)> on_change;
    /// A download finished; `path` is the saved file.
    std::function<void(const QString& path)> on_finished;

    void Attach(QWebEngineProfile* profile);

private:
    void Requested(QWebEngineDownloadRequest* request);
    void Publish();

    QVector<QPointer<QWebEngineDownloadRequest>> active;
};

} // namespace SwatchHub

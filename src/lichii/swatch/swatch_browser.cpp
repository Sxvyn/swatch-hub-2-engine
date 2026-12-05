// SPDX-FileCopyrightText: Copyright 2026 Swatch Hub 2 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "lichii/swatch/swatch_browser.h"

#include <QCloseEvent>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLineEdit>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <QWebEngineDownloadRequest>
#include <QWebEngineHistory>
#include <QWebEngineProfile>
#include <QWebEngineView>

namespace SwatchHub {

namespace {
const QUrl kHome{QStringLiteral("https://www.google.com/")};

QToolButton* MakeButton(QWidget* parent, const QString& glyph, const QString& tip) {
    auto* b = new QToolButton(parent);
    b->setText(glyph);
    b->setToolTip(tip);
    b->setAutoRaise(true);
    b->setFixedSize(40, 36);
    b->setCursor(Qt::PointingHandCursor);
    return b;
}
} // namespace

Browser::Browser(QWidget* parent) : QWidget(parent, Qt::Window) {
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(tr("Web"));
    setObjectName(QStringLiteral("SwatchBrowser"));
    setStyleSheet(QStringLiteral(
        "#SwatchBrowser { background: #16171c; }"
        "#SwatchBar { background: #1e2027; }"
        "QToolButton { color: #e8eaf0; font-size: 18px; border: none; border-radius: 18px; }"
        "QToolButton:hover { background: #2c2f39; }"
        "QToolButton:disabled { color: #5a5e6b; }"
        "QLineEdit { color: #e8eaf0; background: #2a2d36; border: 2px solid transparent;"
        "  border-radius: 18px; padding: 6px 16px; font-size: 15px; }"
        "QLineEdit:focus { border-color: #2ee6e0; }"));

    auto* bar = new QWidget(this);
    bar->setObjectName(QStringLiteral("SwatchBar"));
    bar->setAttribute(Qt::WA_StyledBackground);
    auto* row = new QHBoxLayout(bar);
    row->setContentsMargins(12, 8, 12, 8);
    row->setSpacing(6);
    back = MakeButton(bar, QStringLiteral("←"), tr("Back"));
    forward = MakeButton(bar, QStringLiteral("→"), tr("Forward"));
    auto* reload = MakeButton(bar, QStringLiteral("↻"), tr("Reload"));
    auto* home = MakeButton(bar, QStringLiteral("⌂"), tr("Google"));
    address = new QLineEdit(bar);
    address->setPlaceholderText(tr("Search Google or type a web address"));
    address->setClearButtonEnabled(true);
    auto* close_button = MakeButton(bar, QStringLiteral("✕"), tr("Close"));
    row->addWidget(back);
    row->addWidget(forward);
    row->addWidget(reload);
    row->addWidget(home);
    row->addWidget(address, 1);
    row->addWidget(close_button);

    view = new QWebEngineView(this);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(bar);
    layout->addWidget(view, 1);

    connect(back, &QToolButton::clicked, view, &QWebEngineView::back);
    connect(forward, &QToolButton::clicked, view, &QWebEngineView::forward);
    connect(reload, &QToolButton::clicked, view, &QWebEngineView::reload);
    connect(home, &QToolButton::clicked, this, [this] { OpenHome(); });
    connect(close_button, &QToolButton::clicked, this, &QWidget::close);
    connect(address, &QLineEdit::returnPressed, this, [this] { Go(address->text()); });
    connect(view, &QWebEngineView::urlChanged, this, [this](const QUrl& url) {
        if (!address->hasFocus()) {
            address->setText(url.toDisplayString());
        }
        back->setEnabled(view->history()->canGoBack());
        forward->setEnabled(view->history()->canGoForward());
    });
    connect(view, &QWebEngineView::titleChanged, this, [this](const QString& title) {
        setWindowTitle(title.isEmpty() ? tr("Web") : title);
    });
    back->setEnabled(false);
    forward->setEnabled(false);
}

Browser::~Browser() = default;

void Browser::OpenHome() {
    view->setUrl(kHome);
    view->setFocus();
}

void Browser::Go(const QString& text) {
    const QString t = text.trimmed();
    if (t.isEmpty()) {
        return;
    }
    // A web address if it has a scheme or looks like a host name; otherwise a Google search
    QUrl url = QUrl::fromUserInput(t);
    const bool looks_like_address =
        t.contains(QStringLiteral("://")) || (!t.contains(QLatin1Char(' ')) && t.contains(QLatin1Char('.')));
    if (!looks_like_address || !url.isValid()) {
        url = QUrl(QStringLiteral("https://www.google.com/search"));
        url.setQuery(QStringLiteral("q=") + QString::fromLatin1(QUrl::toPercentEncoding(t)));
    }
    view->setUrl(url);
    view->setFocus();
}

void Browser::closeEvent(QCloseEvent* event) {
    if (on_closed) {
        auto done = on_closed;
        on_closed = nullptr;
        done();
    }
    QWidget::closeEvent(event);
}

void Browser::keyPressEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Escape && !address->hasFocus()) {
        close();
        return;
    }
    if (event->key() == Qt::Key_L && event->modifiers().testFlag(Qt::ControlModifier)) {
        address->setFocus();
        address->selectAll();
        return;
    }
    QWidget::keyPressEvent(event);
}

// ---------- Downloads ----------

Downloads::Downloads(QObject* parent) : QObject(parent) {}

Downloads::~Downloads() = default;

void Downloads::Attach(QWebEngineProfile* profile) {
    connect(profile, &QWebEngineProfile::downloadRequested, this,
            [this](QWebEngineDownloadRequest* request) { Requested(request); });
}

void Downloads::Requested(QWebEngineDownloadRequest* request) {
    const QString dir = folder ? folder() : QString();
    if (dir.isEmpty() || !QDir().mkpath(dir)) {
        request->cancel();
        return;
    }
    request->setDownloadDirectory(dir);
    request->accept();
    active.push_back(request);

    connect(request, &QWebEngineDownloadRequest::receivedBytesChanged, this, [this] { Publish(); });
    connect(request, &QWebEngineDownloadRequest::isFinishedChanged, this, [this, request] {
        const bool ok = request->state() == QWebEngineDownloadRequest::DownloadCompleted;
        const QString path = QDir(request->downloadDirectory()).filePath(request->downloadFileName());
        active.removeAll(QPointer<QWebEngineDownloadRequest>(request));
        Publish();
        if (ok && on_finished) {
            on_finished(path);
        }
    });
    Publish();
}

void Downloads::Publish() {
    QVector<InstallEntry> list;
    for (const auto& r : active) {
        if (!r || r->isFinished()) {
            continue;
        }
        InstallEntry e;
        e.title = QFileInfo(r->downloadFileName()).completeBaseName();
        const qint64 total = r->totalBytes();
        e.percent = total > 0 ? static_cast<int>(r->receivedBytes() * 100 / total) : 0;
        list.push_back(e);
    }
    if (on_change) {
        on_change(list);
    }
}

} // namespace SwatchHub

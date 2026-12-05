// SPDX-FileCopyrightText: Copyright 2026 Swatch Hub 2 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Shows "Swatch Hub 2" wherever the interface would say Lichii or Eglantine, by sitting on top of
// Qt's translators. The About dialog is left alone, so the credits to the projects Swatch Hub 2
// is built on stay as written. Paths (the lowercase "lichii" folder) are untouched.

#pragma once

#include <cstring>
#include <QString>
#include <QTranslator>

namespace SwatchHub {

class Rebrand final : public QTranslator {
public:
    using QTranslator::QTranslator;

    bool isEmpty() const override {
        return false;
    }

    QString translate(const char* context, const char* source, const char* disambiguation,
                      int n) const override {
        (void)disambiguation;
        (void)n;
        if (!source || (context && (std::strcmp(context, "AboutDialog") == 0 ||
                                    std::strcmp(context, "DepsDialog") == 0))) {
            return {};
        }
        if (!std::strstr(source, "Lichii") && !std::strstr(source, "Eglantine")) {
            return {};
        }
        QString text = QString::fromUtf8(source);
        text.replace(QStringLiteral("Lichii"), QStringLiteral("Swatch Hub 2"));
        text.replace(QStringLiteral("Eglantine"), QStringLiteral("Swatch Hub 2"));
        return text;
    }
};

} // namespace SwatchHub

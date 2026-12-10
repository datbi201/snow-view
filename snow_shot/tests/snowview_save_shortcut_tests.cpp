// SPDX-License-Identifier: GPL-3.0-or-later
// SnowView 1.6.9-0.5: Ctrl+S saves in place and Ctrl+Shift+S opens Save As, including for
// configurations written by upstream builds that bound Ctrl+S to "Save as file".
#include "snow_shot/storage/configurationschema.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonObject>

#include <cstdlib>
#include <iostream>

namespace {
void require(bool condition, const char* message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

QJsonArray binding(const char* text) {
    return QJsonArray{QJsonObject{{QStringLiteral("portable"), QString::fromLatin1(text)}}};
}

QStringList portable(const QJsonValue& value) {
    QStringList texts;
    // Schema defaults are plain strings; stored bindings are {"portable": ...} objects.
    for (const auto& entry : value.toArray())
        texts.append(entry.isString()
                         ? entry.toString()
                         : entry.toObject().value(QStringLiteral("portable")).toString());
    return texts;
}

const QString kSave = QStringLiteral("screenshot_shortcuts/save");
const QString kSaveAs = QStringLiteral("screenshot_shortcuts/save_as_file");
const QString kQuickSave = QStringLiteral("screenshot_shortcuts/quick_save");

void defaultsSeparateSaveFromSaveAs() {
    using snow_shot::storage::ConfigurationSchema;
    require(portable(ConfigurationSchema::defaultValue(kSave)) ==
                QStringList{QStringLiteral("Ctrl+S")},
            "Save defaults to Ctrl+S");
    require(portable(ConfigurationSchema::defaultValue(kSaveAs)) ==
                QStringList{QStringLiteral("Ctrl+Shift+S")},
            "Save As defaults to Ctrl+Shift+S");
}

void upstreamBindingsMoveOnce() {
    using snow_shot::storage::ConfigurationSchema;
    QMap<QString, QJsonValue> stored{
        {kSave, QJsonArray{}}, {kSaveAs, binding("Ctrl+S")}, {kQuickSave, binding("Ctrl+Shift+S")}};
    const auto migrated = ConfigurationSchema::migrateLegacyValues(stored);
    require(portable(migrated.value(kSave)) == QStringList{QStringLiteral("Ctrl+S")},
            "an upstream Ctrl+S Save As binding becomes the Save binding");
    require(portable(migrated.value(kSaveAs)) == QStringList{QStringLiteral("Ctrl+Shift+S")},
            "Save As moves to Ctrl+Shift+S");
    require(portable(migrated.value(kQuickSave)).isEmpty(),
            "Quick save releases Ctrl+Shift+S for Save As");
    require(ConfigurationSchema::migrateLegacyValues(migrated) == migrated,
            "the save shortcut migration is idempotent");
}

void customBindingsStay() {
    using snow_shot::storage::ConfigurationSchema;
    const QMap<QString, QJsonValue> custom{{kSave, binding("F2")}, {kSaveAs, binding("F12")}};
    const auto migrated = ConfigurationSchema::migrateLegacyValues(custom);
    require(portable(migrated.value(kSave)) == QStringList{QStringLiteral("F2")} &&
                portable(migrated.value(kSaveAs)) == QStringList{QStringLiteral("F12")},
            "bindings the user chose without Ctrl+S on Save As are kept");
}
} // namespace

int main(int argc, char** argv) {
    QCoreApplication application(argc, argv);
    defaultsSeparateSaveFromSaveAs();
    upstreamBindingsMoveOnce();
    customBindingsStay();
    return EXIT_SUCCESS;
}

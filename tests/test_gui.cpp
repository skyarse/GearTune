#include "gui/app_controller.hpp"

#include <QFile>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QUrl>
#include <cassert>

int main(int argc, char** argv) {
    QTemporaryDir dir;
    assert(dir.isValid());
    qputenv("XDG_CONFIG_HOME", dir.path().toUtf8());
    QGuiApplication app(argc, argv);
    geartune::gui::AppController controller;
    controller.setLanguagePreference("en");
    assert(!controller.backupComplete());
    assert(controller.batteryChargingState() == -1);
    assert(controller.peakTimeoutState() == -1);
    const auto path = dir.filePath("report with spaces.json");
    assert(!controller.exportDiagnosticJson(path));
    assert(!QFile::exists(path));
    assert(!controller.exportDiagnosticJson("/dev/full", true));
    assert(controller.statusError());
    const auto englishError = controller.statusMessage();
    controller.setLanguagePreference("ru");
    assert(!controller.statusMessage().isEmpty() && controller.statusMessage() != englishError);
    QFile file(path);
    assert(file.open(QIODevice::WriteOnly));
    file.close();
    assert(controller.exportDiagnosticJson(QUrl::fromLocalFile(path).toString(), true));
    assert(!controller.statusError());
    assert(!controller.exportDiagnosticJson(path, true));
    assert(controller.statusError());
    assert(file.open(QIODevice::ReadOnly));
    const auto doc = QJsonDocument::fromJson(file.readAll());
    assert(doc.isObject() && !doc.object().value("backup_complete").toBool(true));
    assert(doc.object().value("schema_version").toInt() == 2);
    const auto command = controller.udevInstallCommand();
    assert(command.contains("70-geartune.rules") && !command.contains("'/app/share/"));
    for (const auto* key : {"scroll_left", "scroll_right", "scroll_up", "scroll_down"}) {
        const auto action = QStringLiteral("btn.act.") + QString::fromLatin1(key);
        assert(controller.trKey(action) != action);
    }
}

#include "gui/app_controller.hpp"

#include <QFile>
#include <QSaveFile>
#include <sys/file.h>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QUrl>
#include <cassert>

static void test_preferences() {
    using geartune::gui::AppController;
    AppController controller;
    controller.setLanguagePreference("en");
    controller.setThemePreference("light");
    int languageChanges = 0;
    int themeChanges = 0;
    QObject::connect(&controller, &AppController::localeChanged, [&] { ++languageChanges; });
    QObject::connect(&controller, &AppController::themeChanged, [&] { ++themeChanges; });

    const auto revision = controller.localeRevision();
    const auto englishSettings = controller.trKey("nav.settings");
    assert(controller.setProperty("languagePreference", QStringLiteral("ru")));
    assert(controller.setProperty("themePreference", QStringLiteral("dark")));
    assert(languageChanges == 1 && controller.localeRevision() > revision);
    assert(themeChanges == 1 && controller.themePreference() == "dark");
    assert(controller.trKey("nav.settings") != englishSettings);

    AppController restored;
    assert(restored.languagePreference() == "ru" && restored.themePreference() == "dark");
    for (const auto* language : {"ru", "en"}) {
        restored.setLanguagePreference(language);
        QFile catalog(QStringLiteral(":/geartune/locales/%1.json").arg(language));
        assert(catalog.open(QIODevice::ReadOnly));
        const auto entries = QJsonDocument::fromJson(catalog.readAll()).object();
        for (const auto* key : {"nav.overview", "nav.performance", "nav.power", "nav.buttons", "nav.settings",
                                "theme.system", "theme.light", "theme.dark", "warning.exact_model_unconfirmed",
                                "warning.profile_unstable", "warning.profile_unavailable", "warning.profiles_unsupported",
                                "dpi.unavailable", "dpi.title", "dpi.edit", "dpi.invalid", "dpi.saved", "dpi.write",
                                "btn.act.scroll_left", "btn.act.scroll_right", "btn.act.scroll_up", "btn.act.scroll_down"}) {
            const auto label = entries.value(key).toString();
            assert(!label.trimmed().isEmpty() && label != key && restored.trKey(key) == label);
        }
    }
    restored.setThemePreference("system");
    restored.setLanguagePreference("system");
    assert(restored.themePreference() == "system" && restored.languagePreference() == "system");
}

int main(int argc, char** argv) {
    QTemporaryDir dir;
    assert(dir.isValid());
    qputenv("XDG_CONFIG_HOME", dir.path().toUtf8());
    qputenv("XDG_DATA_HOME", dir.path().toUtf8());
    QGuiApplication app(argc, argv);
    test_preferences();
    geartune::gui::AppController controller;
    controller.setLanguagePreference("en");
    assert(!controller.backupComplete());
    assert(controller.readOnlyMode() && controller.dpiSlots().isEmpty());
    controller.applyDpi(0, {QVariantMap{{"x", 400}, {"y", 400}}});
    assert(!controller.busy());
    assert(controller.statusError() && controller.statusMessage() == controller.trKey("dpi.unavailable"));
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
    const auto fresh = dir.filePath("new-report.json");
    assert(controller.exportDiagnosticJson(fresh, true));
    assert(!controller.exportDiagnosticJson(fresh, true));

    // Another writer owns the empty portal file and commits a full report.
    QFile file(path);
    assert(file.open(QIODevice::WriteOnly));
    assert(::flock(file.handle(), LOCK_EX | LOCK_NB) == 0);
    assert(!controller.exportDiagnosticJson(path, true));
    QSaveFile full(path);
    assert(full.open(QIODevice::WriteOnly));
    assert(full.write("full") == 4 && full.commit());
    file.close();
    assert(!controller.exportDiagnosticJson(path, true));
    assert(file.open(QIODevice::ReadOnly));
    assert(file.readAll() == "full");
    file.close();
    assert(file.remove());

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
}

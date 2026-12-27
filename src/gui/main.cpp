#include "cli/probe.hpp"
#include "gui/app_controller.hpp"

#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QTimer>
#include <QUrl>
#include <QVariant>
#include <iostream>
#include <string>

#ifndef GEARTUNE_VERSION
#define GEARTUNE_VERSION "0.1.0"
#endif

int main(int argc, char** argv) {
    const bool check_ui = argc == 2 && std::string(argv[1]) == "--check-ui";
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--version") {
            std::cout << GEARTUNE_VERSION << "\n";
            return 0;
        }
        if (arg == "--probe") {
            return geartune::run_probe(argc, argv, true);
        }
    }

    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("skyarse"));
    app.setOrganizationDomain(QStringLiteral("io.github.skyarse"));
    app.setApplicationName(QStringLiteral("GearTune"));
    app.setApplicationVersion(QStringLiteral(GEARTUNE_VERSION));
    app.setDesktopFileName(QStringLiteral("io.github.skyarse.GearTune"));
    app.setWindowIcon(QIcon::fromTheme(QStringLiteral("io.github.skyarse.GearTune")));

    // Prefer native KDE Plasma Breeze styling when running on Plasma / org.kde.Platform.
    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE")) {
        QQuickStyle::setStyle(QStringLiteral("org.kde.desktop"));
    }

    geartune::gui::AppController controller;

    QQmlApplicationEngine engine;
    engine.setInitialProperties({{QStringLiteral("controller"), QVariant::fromValue(&controller)}});
    engine.load(QUrl(QStringLiteral("qrc:/geartune/qml/Main.qml")));
    if (engine.rootObjects().isEmpty()) {
        return 1;
    }

    if (check_ui) {
        // Allow Kirigami to finish creating deferred items without probing hardware.
        QTimer::singleShot(500, &app, &QCoreApplication::quit);
    } else {
        controller.refreshDevices();
    }
    return app.exec();
}

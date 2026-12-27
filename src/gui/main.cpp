#include "core/device.hpp"
#include "core/hid_transport.hpp"
#include "core/json_export.hpp"
#include "drivers/compx/compx_driver.hpp"
#include "gui/app_controller.hpp"

#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QUrl>
#include <fstream>
#include <iostream>
#include <string>

#ifndef GEARTUNE_VERSION
#define GEARTUNE_VERSION "0.1.0"
#endif

namespace {

int run_cli_probe(int argc, char** argv) {
    bool json_only = false;
    std::string out_file;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--json") {
            json_only = true;
        } else if (arg == "--out" && i + 1 < argc) {
            out_file = argv[++i];
        }
    }

    geartune::DeviceManager manager;
    manager.register_driver(std::make_unique<geartune::compx::CompxDriver>(
        geartune::create_linux_hidraw_transport()));

    const auto snapshots = manager.probe_all_readonly();
    const std::string json = geartune::snapshots_to_diagnostic_json(snapshots);

    if (!out_file.empty()) {
        std::ofstream f(out_file);
        if (!f.is_open()) {
            std::cerr << "Error: cannot write to " << out_file << "\n";
            return 1;
        }
        f << json;
    }

    if (json_only || out_file.empty()) {
        std::cout << json;
    }
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--version") {
            std::cout << GEARTUNE_VERSION << "\n";
            return 0;
        }
        if (arg == "--probe") {
            return run_cli_probe(argc, argv);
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
    engine.rootContext()->setContextProperty(QStringLiteral("appController"), &controller);
    engine.load(QUrl(QStringLiteral("qrc:/geartune/qml/Main.qml")));
    if (engine.rootObjects().isEmpty()) {
        return 1;
    }

    controller.refreshDevices();
    return app.exec();
}

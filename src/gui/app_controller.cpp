#include "gui/app_controller.hpp"

#include "core/hid_transport.hpp"
#include "core/json_export.hpp"
#include "drivers/compx/compx_driver.hpp"

#include <QClipboard>
#include <QColor>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QStyleHints>
#include <QUrl>
#include <QVariantMap>
#include <algorithm>
#include <thread>

namespace geartune::gui {

namespace {

int tri_bool(const std::optional<bool>& opt) {
    if (!opt.has_value()) {
        return -1;
    }
    return *opt ? 1 : 0;
}

bool save_dpi_history(const DeviceSnapshot& device) {
    const auto data = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    const QDir folder(data + QStringLiteral("/dpi-history"));
    if (data.isEmpty() || !folder.mkpath(QStringLiteral("."))) {
        return false;
    }

    QJsonArray levels;
    for (const auto& value : compx::valid_dpi_slots(device)) {
        levels.append(QJsonObject{{"x", value.x}, {"y", value.y}});
    }
    const QJsonObject original{
        {"model", QString::fromStdString(device.identity.model_name)},
        {"profile", device.settings.active_profile.value()},
        {"level_count", device.settings.dpi_stage_count.value()},
        {"active_level", device.settings.active_dpi_stage.value() + 1},
        {"stored_dpi", levels}
    };
    const auto name = QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMdd-HHmmss-zzz'.json'"));
    const auto path = folder.filePath(name);
    const auto json = QJsonDocument(original).toJson();
    QSaveFile file(path);
    return !QFileInfo::exists(path) && file.open(QIODevice::WriteOnly) &&
           file.setPermissions(QFile::ReadOwner | QFile::WriteOwner) &&
           file.write(json) == json.size() && file.commit();
}

} // namespace

AppController::AppController(QObject* parent) : QObject(parent) {
    QSettings settings(QStringLiteral("io.github.skyarse"), QStringLiteral("GearTune"));
    const QString saved_lang = settings.value(QStringLiteral("ui/language"), QStringLiteral("system")).toString();
    const QString saved_theme = settings.value(QStringLiteral("ui/theme"), QStringLiteral("system")).toString();

    catalog_.set_language_preference(saved_lang);
    theme_preference_ = saved_theme;
    applyTheme(theme_preference_);
}

const DeviceSnapshot* AppController::primary() const {
    if (snapshots_.empty()) {
        return nullptr;
    }
    const DeviceSnapshot* best = &snapshots_.front();
    for (const auto& device : snapshots_) {
        if (device.complete()) {
            return &device;
        }
        if (best->link_state != LinkState::Online && device.link_state == LinkState::Online) {
            best = &device;
        }
    }
    return best;
}

bool AppController::permissionDenied() const {
    return primary() && primary()->link_state == LinkState::PermissionDenied;
}

bool AppController::mouseSleeping() const {
    return primary() && primary()->link_state == LinkState::Sleeping;
}

bool AppController::deviceOnline() const {
    return primary() && primary()->link_state == LinkState::Online;
}

bool AppController::readOnlyMode() const {
    return snapshots_.size() != 1 || !compx::editable_dpi(snapshots_.front());
}

QString AppController::warningKey() const {
    for (const char* warning : {"driver_deactivation_unconfirmed", "driver_activation_unconfirmed",
                                "flash_read_unavailable", "paw3311_dpi_unavailable",
                                "exact_model_unconfirmed"}) {
        for (const auto& device : snapshots_) {
            if (std::ranges::find(device.warnings, warning) != device.warnings.end()) {
                return QStringLiteral("warning.") + QString::fromLatin1(warning);
            }
        }
    }
    return deviceOnline() && !backupComplete() ? QStringLiteral("warning.incomplete") : QString();
}

QString AppController::modelName() const {
    return primary() ? QString::fromStdString(primary()->identity.model_name) : QString();
}

QString AppController::sensorName() const {
    return primary() ? QString::fromStdString(primary()->identity.sensor_name) : QString();
}

QString AppController::usbIds() const {
    if (!primary()) {
        return {};
    }
    return QStringLiteral("%1:%2")
        .arg(primary()->identity.vendor_id, 4, 16, QLatin1Char('0'))
        .arg(primary()->identity.product_id, 4, 16, QLatin1Char('0'))
        .toUpper();
}

QString AppController::connectionCode() const {
    if (!primary()) {
        return QStringLiteral("unknown");
    }
    return QString::fromStdString(connection_mode_code(primary()->identity.connection_mode));
}

QString AppController::linkStateCode() const {
    if (!primary()) {
        return probe_failed_ ? QStringLiteral("error") : QStringLiteral("disconnected");
    }
    return QString::fromStdString(link_state_code(primary()->link_state));
}

QString AppController::mouseFirmware() const {
    if (!primary() || primary()->identity.mouse_firmware.empty()) {
        return {};
    }
    return QString::fromStdString(primary()->identity.mouse_firmware);
}

QString AppController::receiverFirmware() const {
    if (!primary() || primary()->identity.receiver_firmware.empty()) {
        return {};
    }
    return QString::fromStdString(primary()->identity.receiver_firmware);
}

QString AppController::checksumSummary() const {
    if (!primary()) {
        return {};
    }
    const auto& s = primary()->settings;
    if (s.valid_field_checksums == 0 && s.invalid_field_checksums == 0) {
        return {};
    }
    return trKey(QStringLiteral("value.checksums"))
        .arg(s.valid_field_checksums)
        .arg(s.valid_field_checksums + s.invalid_field_checksums);
}

int AppController::batteryPercent() const {
    return (primary() && primary()->battery.percent) ? *primary()->battery.percent : -1;
}

bool AppController::batteryKnown() const {
    return primary() && primary()->battery.percent.has_value();
}

int AppController::batteryChargingState() const {
    return primary() ? tri_bool(primary()->battery.charging) : -1;
}

int AppController::batteryVoltageMv() const {
    return (primary() && primary()->battery.voltage_mv) ? *primary()->battery.voltage_mv : -1;
}

int AppController::pollingRateHz() const {
    return (primary() && primary()->settings.polling_rate_hz) ? *primary()->settings.polling_rate_hz : -1;
}

QString AppController::lodText() const {
    if (!primary() || !primary()->settings.lod_code) {
        return {};
    }
    return QString::fromStdString(lod_label_mm(*primary()->settings.lod_code));
}

int AppController::debounceMs() const {
    return (primary() && primary()->settings.debounce_ms) ? *primary()->settings.debounce_ms : -1;
}

int AppController::motionSyncState() const {
    return primary() ? tri_bool(primary()->settings.motion_sync) : -1;
}

int AppController::rippleControlState() const {
    return primary() ? tri_bool(primary()->settings.ripple_control) : -1;
}

int AppController::angleSnappingState() const {
    return primary() ? tri_bool(primary()->settings.angle_snapping) : -1;
}

QString AppController::sensorModeCode() const {
    if (!primary() || !primary()->settings.sensor_mode_code) {
        return {};
    }
    return QString::fromStdString(sensor_mode_code_name(*primary()->settings.sensor_mode_code));
}

int AppController::sleepTimerSec() const {
    return (primary() && primary()->settings.sleep_timer_sec) ? *primary()->settings.sleep_timer_sec : -1;
}

int AppController::peakTimeoutState() const {
    return primary() ? tri_bool(primary()->settings.peak_timeout_enabled) : -1;
}

int AppController::peakTimeoutSec() const {
    return (primary() && primary()->settings.peak_timeout_sec) ? *primary()->settings.peak_timeout_sec : -1;
}

int AppController::longRangeState() const {
    return primary() ? tri_bool(primary()->settings.long_range_mode) : -1;
}

int AppController::dpiLedEnabledState() const {
    return primary() ? tri_bool(primary()->settings.led.dpi_led_enabled) : -1;
}

int AppController::ledOffDelaySec() const {
    return (primary() && primary()->settings.led.led_off_delay_sec)
               ? *primary()->settings.led.led_off_delay_sec
               : -1;
}

int AppController::ledsOffMovingState() const {
    return primary() ? tri_bool(primary()->settings.led.leds_off_while_moving) : -1;
}

int AppController::activeDpiStage() const {
    return (primary() && primary()->settings.active_dpi_stage)
               ? *primary()->settings.active_dpi_stage
               : -1;
}

QVariantList AppController::dpiStages() const {
    QVariantList list;
    if (!primary()) {
        return list;
    }
    const int active = activeDpiStage();
    for (const auto& st : primary()->settings.dpi_stages) {
        QVariantMap item;
        item.insert(QStringLiteral("index"), st.index);
        item.insert(QStringLiteral("xDpi"), st.x_dpi);
        item.insert(QStringLiteral("yDpi"), st.y_dpi);
        item.insert(QStringLiteral("color"), QColor(st.r, st.g, st.b).name());
        item.insert(QStringLiteral("active"), st.index == active);
        item.insert(QStringLiteral("valid"), st.has_dpi());
        item.insert(QStringLiteral("colorValid"), st.color_checksum_ok);
        list.push_back(item);
    }
    return list;
}

QVariantList AppController::dpiSlots() const {
    QVariantList list;
    if (busy_ || readOnlyMode()) {
        return list;
    }
    for (const auto& value : compx::valid_dpi_slots(snapshots_.front())) {
        list.append(QVariantMap{{"x", value.x}, {"y", value.y}});
    }
    return list;
}

QVariantList AppController::buttons() const {
    QVariantList list;
    if (!primary()) {
        return list;
    }
    for (const auto& b : primary()->settings.buttons) {
        QVariantMap item;
        item.insert(QStringLiteral("index"), b.index);
        item.insert(QStringLiteral("actionCode"), QString::fromStdString(b.action_code));
        item.insert(QStringLiteral("valid"), b.checksum_ok);
        list.push_back(item);
    }
    return list;
}

void AppController::setLanguagePreference(const QString& pref) {
    if (pref == catalog_.language_preference()) {
        return;
    }
    catalog_.set_language_preference(pref);
    QSettings settings(QStringLiteral("io.github.skyarse"), QStringLiteral("GearTune"));
    settings.setValue(QStringLiteral("ui/language"), catalog_.language_preference());
    ++locale_revision_;
    emit localeChanged();
    emit stateChanged();
    emit statusMessageChanged();
}

void AppController::setThemePreference(const QString& pref) {
    const QString normalized =
        (pref == QLatin1String("light") || pref == QLatin1String("dark"))
            ? pref
            : QStringLiteral("system");
    if (normalized == theme_preference_) {
        return;
    }
    theme_preference_ = normalized;
    QSettings settings(QStringLiteral("io.github.skyarse"), QStringLiteral("GearTune"));
    settings.setValue(QStringLiteral("ui/theme"), theme_preference_);
    applyTheme(theme_preference_);
    emit themeChanged();
}

void AppController::applyTheme(const QString& pref) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    if (auto* hints = QGuiApplication::styleHints()) {
        if (pref == QLatin1String("light")) {
            hints->setColorScheme(Qt::ColorScheme::Light);
        } else if (pref == QLatin1String("dark")) {
            hints->setColorScheme(Qt::ColorScheme::Dark);
        } else {
            hints->unsetColorScheme();
        }
    }
#else
    Q_UNUSED(pref);
#endif
}

QString AppController::udevInstallCommand() const {
    QString path = QStringLiteral(GEARTUNE_RULES_PATH);
    if (QFileInfo::exists(QStringLiteral("/.flatpak-info"))) {
        QSettings info(QStringLiteral("/.flatpak-info"), QSettings::IniFormat);
        // Flatpak supplies the host path for the exact running installation and branch.
        const QString app = info.value(QStringLiteral("Instance/app-path")).toString();
        if (!app.startsWith(QLatin1Char('/'))) {
            return {};
        }
        path = app + QStringLiteral("/share/geartune/70-geartune.rules");
    }
    path.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
    return QStringLiteral(
        "test -r '%1' && sudo install -Dm644 -- '%1' /etc/udev/rules.d/70-geartune.rules && "
        "sudo udevadm control --reload-rules && sudo udevadm trigger --subsystem-match=hidraw").arg(path);
}

QString AppController::trKey(const QString& key) const {
    return catalog_.translate(key);
}

void AppController::refreshDevices() {
    if (!busy_) {
        runDeviceTask(std::nullopt);
    }
}

void AppController::applyDpi(int active, const QVariantList& stages) {
    if (busy_) {
        return;
    }
    if (readOnlyMode() || active < 0 || active >= stages.size() ||
        stages.size() > static_cast<qsizetype>(compx::valid_dpi_slots(snapshots_.front()).size())) {
        setStatusMessage(QStringLiteral("dpi.invalid"), true);
        return;
    }
    compx::DpiConfig edit{active, {}};
    for (const auto& stage : stages) {
        const auto fields = stage.toMap();
        const int x = fields.value("x").toString().toInt();
        const int y = fields.value("y").toString().toInt();
        if (x < 50 || x > 30000 || x % 50 || y < 50 || y > 30000 || y % 50) {
            setStatusMessage(QStringLiteral("dpi.invalid"), true);
            return;
        }
        edit.stages.push_back({x, y});
    }
    if (edit == compx::editable_dpi(snapshots_.front())) {
        return;
    }
    if (!save_dpi_history(snapshots_.front())) {
        setStatusMessage(QStringLiteral("dpi.history_failed"), true);
        return;
    }
    runDeviceTask(std::move(edit));
}

void AppController::runDeviceTask(std::optional<compx::DpiConfig> edit) {
    busy_ = true;
    applying_dpi_ = edit.has_value();
    const auto expected = edit ? std::optional(snapshots_.front()) : std::nullopt;
    setStatusMessage({});
    emit stateChanged();

    probe_thread_ = std::jthread([this, expected, edit = std::move(edit)](std::stop_token stop) {
        using Result = compx::DpiWriteResult;
        Result result = Result::Failed;
        std::vector<DeviceSnapshot> results;
        bool failed = false;
        try {
            DeviceManager manager;
            compx::DriverOptions options;
            options.stop_token = stop;
            auto driver = std::make_unique<compx::CompxDriver>(create_linux_hidraw_transport(), options);
            if (edit) {
                result = driver->apply_dpi(*expected, *edit);
            }
            // Even a lost echo can mean that one or more levels changed.
            manager.register_driver(std::move(driver));
            results = manager.probe_all_readonly();
            if (edit && result == Result::Success &&
                (results.size() != 1 || results.front().identity.hidraw_path != expected->identity.hidraw_path ||
                 results.front().identity.mid != expected->identity.mid ||
                 results.front().settings.active_profile != expected->settings.active_profile ||
                 compx::editable_dpi(results.front()) != edit)) {
                result = Result::Failed;
            }
        } catch (...) {
            failed = true;
        }
        if (stop.stop_requested()) {
            return;
        }

        QMetaObject::invokeMethod(
            this,
            [this, failed, result, results = std::move(results)]() mutable {
                probe_failed_ = failed;
                snapshots_ = std::move(results);
                busy_ = false;
                if (applying_dpi_) {
                    applying_dpi_ = false;
                    switch (failed ? Result::Failed : result) {
                    case Result::Success: setStatusMessage(QStringLiteral("dpi.saved")); break;
                    case Result::Changed: setStatusMessage(QStringLiteral("dpi.changed"), true); break;
                    case Result::Invalid: setStatusMessage(QStringLiteral("dpi.invalid"), true); break;
                    case Result::Failed: setStatusMessage(QStringLiteral("dpi.failed"), true); break;
                    }
                }
                emit stateChanged();
            },
            Qt::QueuedConnection);
    });
}

bool AppController::exportDiagnosticJson(const QString& fileUrlOrPath, bool allowIncomplete) {
    const bool complete = backupComplete();
    if (busy_ || (!complete && !allowIncomplete)) {
        setStatusMessage(QStringLiteral("status.backup_unavailable"), true);
        return false;
    }
    const QUrl url(fileUrlOrPath);
    const QString path = url.isLocalFile() ? url.toLocalFile() : fileUrlOrPath;
    const QFileInfo target(path);
    if (path.isEmpty() || (!url.isLocalFile() && !url.scheme().isEmpty()) ||
        target.isSymbolicLink() || (target.exists() && !target.isFile())) {
        setStatusMessage(QStringLiteral("status.export_failed"), true);
        return false;
    }
    // The file portal can pre-create an empty destination for a new report.
    if (!complete && target.size() > 0) {
        setStatusMessage(QStringLiteral("status.report_exists"), true);
        return false;
    }

    const std::string json = snapshots_to_diagnostic_json(snapshots_);
    const auto size = static_cast<qint64>(json.size());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(json.data(), size) != size || !file.commit()) {
        setStatusMessage(QStringLiteral("status.export_failed"), true);
        return false;
    }
    setStatusMessage(complete ? QStringLiteral("status.exported") : QStringLiteral("status.report_saved"));
    return true;
}

void AppController::copyUdevCommand() {
    const QString command = udevInstallCommand();
    if (command.isEmpty()) {
        setStatusMessage(QStringLiteral("status.rule_unavailable"), true);
        return;
    }
    if (auto* clipboard = QGuiApplication::clipboard()) {
        clipboard->setText(command);
        setStatusMessage(QStringLiteral("status.copied"));
    }
}

void AppController::setStatusMessage(const QString& key, bool error) {
    status_key_ = key;
    status_error_ = error;
    emit statusMessageChanged();
}

} // namespace geartune::gui

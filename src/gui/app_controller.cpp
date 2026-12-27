#include "gui/app_controller.hpp"

#include "core/hid_transport.hpp"
#include "core/json_export.hpp"
#include "drivers/compx/compx_driver.hpp"

#include <QClipboard>
#include <QColor>
#include <QFile>
#include <QGuiApplication>
#include <QMetaObject>
#include <QSettings>
#include <QStyleHints>
#include <QUrl>
#include <QVariantMap>
#include <thread>

namespace geartune::gui {

namespace {

int tri_bool(const std::optional<bool>& opt) {
    if (!opt.has_value()) {
        return -1;
    }
    return *opt ? 1 : 0;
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

AppController::~AppController() {
    shutting_down_.store(true);
    if (probe_thread_.joinable()) {
        probe_thread_.join();
    }
}

const DeviceSnapshot* AppController::primary() const {
    return snapshots_.empty() ? nullptr : &snapshots_.front();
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
        return QStringLiteral("disconnected");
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
    return QStringLiteral("%1 OK / %2 ERR")
        .arg(s.valid_field_checksums)
        .arg(s.invalid_field_checksums);
}

int AppController::batteryPercent() const {
    return (primary() && primary()->battery.percent) ? *primary()->battery.percent : -1;
}

bool AppController::batteryKnown() const {
    return primary() && primary()->battery.percent.has_value();
}

bool AppController::batteryCharging() const {
    return primary() && primary()->battery.charging.value_or(false);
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
        item.insert(QStringLiteral("valid"), st.dpi_checksum_ok);
        list.push_back(item);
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
    return QStringLiteral(
        "sudo install -Dm644 /app/share/geartune/70-geartune.rules /etc/udev/rules.d/70-geartune.rules && "
        "sudo udevadm control --reload-rules && sudo udevadm trigger --subsystem-match=hidraw");
}

QString AppController::trKey(const QString& key) const {
    return catalog_.translate(key);
}

void AppController::refreshDevices() {
    if (probe_running_.exchange(true)) {
        return;
    }
    if (probe_thread_.joinable()) {
        probe_thread_.join();
    }
    busy_ = true;
    emit stateChanged();

    probe_thread_ = std::thread([this]() {
        DeviceManager manager;
        manager.register_driver(std::make_unique<compx::CompxDriver>(create_linux_hidraw_transport()));
        auto results = manager.probe_all_readonly();

        if (shutting_down_.load()) {
            probe_running_.store(false);
            return;
        }

        QMetaObject::invokeMethod(
            this,
            [this, results = std::move(results)]() mutable {
                if (shutting_down_.load()) {
                    probe_running_.store(false);
                    return;
                }
                snapshots_ = std::move(results);
                busy_ = false;
                probe_running_.store(false);
                emit stateChanged();
            },
            Qt::QueuedConnection);
    });
}

bool AppController::exportDiagnosticJson(const QString& fileUrlOrPath) {
    QString path = fileUrlOrPath;
    const QUrl url(fileUrlOrPath);
    if (url.isLocalFile()) {
        path = url.toLocalFile();
    }
    if (path.isEmpty()) {
        return false;
    }

    const std::string json = snapshots_to_diagnostic_json(snapshots_);
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        setStatusMessage(trKey(QStringLiteral("status.export_failed")));
        return false;
    }
    file.write(json.data(), static_cast<qint64>(json.size()));
    file.close();
    setStatusMessage(trKey(QStringLiteral("status.exported")));
    return true;
}

void AppController::copyUdevCommand() {
    if (auto* clipboard = QGuiApplication::clipboard()) {
        clipboard->setText(udevInstallCommand());
        setStatusMessage(trKey(QStringLiteral("status.copied")));
    }
}

void AppController::setStatusMessage(const QString& msg) {
    status_message_ = msg;
    emit statusMessageChanged();
}

} // namespace geartune::gui

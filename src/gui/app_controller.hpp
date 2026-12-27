#pragma once

#include "core/device.hpp"
#include "drivers/compx/compx_driver.hpp"
#include "gui/i18n.hpp"

#include <QObject>
#include <QString>
#include <QVariantList>
#include <thread>
#include <vector>

namespace geartune::gui {

class AppController final : public QObject {
    Q_OBJECT

    Q_PROPERTY(bool busy READ busy NOTIFY stateChanged)
    Q_PROPERTY(bool hasDevice READ hasDevice NOTIFY stateChanged)
    Q_PROPERTY(bool permissionDenied READ permissionDenied NOTIFY stateChanged)
    Q_PROPERTY(bool mouseSleeping READ mouseSleeping NOTIFY stateChanged)
    Q_PROPERTY(bool deviceOnline READ deviceOnline NOTIFY stateChanged)
    Q_PROPERTY(bool backupComplete READ backupComplete NOTIFY stateChanged)
    Q_PROPERTY(QString warningKey READ warningKey NOTIFY stateChanged)
    Q_PROPERTY(bool readOnlyMode READ readOnlyMode NOTIFY stateChanged)
    Q_PROPERTY(bool applyingDpi READ applyingDpi NOTIFY stateChanged)

    Q_PROPERTY(QString modelName READ modelName NOTIFY stateChanged)
    Q_PROPERTY(QString sensorName READ sensorName NOTIFY stateChanged)
    Q_PROPERTY(QString usbIds READ usbIds NOTIFY stateChanged)
    Q_PROPERTY(QString connectionCode READ connectionCode NOTIFY stateChanged)
    Q_PROPERTY(QString linkStateCode READ linkStateCode NOTIFY stateChanged)
    Q_PROPERTY(QString mouseFirmware READ mouseFirmware NOTIFY stateChanged)
    Q_PROPERTY(QString receiverFirmware READ receiverFirmware NOTIFY stateChanged)
    Q_PROPERTY(QString checksumSummary READ checksumSummary NOTIFY stateChanged)

    Q_PROPERTY(int batteryPercent READ batteryPercent NOTIFY stateChanged)
    Q_PROPERTY(bool batteryKnown READ batteryKnown NOTIFY stateChanged)
    Q_PROPERTY(int batteryChargingState READ batteryChargingState NOTIFY stateChanged)
    Q_PROPERTY(int batteryVoltageMv READ batteryVoltageMv NOTIFY stateChanged)

    Q_PROPERTY(int pollingRateHz READ pollingRateHz NOTIFY stateChanged)
    Q_PROPERTY(QString lodText READ lodText NOTIFY stateChanged)
    Q_PROPERTY(int debounceMs READ debounceMs NOTIFY stateChanged)
    Q_PROPERTY(int motionSyncState READ motionSyncState NOTIFY stateChanged)
    Q_PROPERTY(int rippleControlState READ rippleControlState NOTIFY stateChanged)
    Q_PROPERTY(int angleSnappingState READ angleSnappingState NOTIFY stateChanged)
    Q_PROPERTY(QString sensorModeCode READ sensorModeCode NOTIFY stateChanged)

    Q_PROPERTY(int sleepTimerSec READ sleepTimerSec NOTIFY stateChanged)
    Q_PROPERTY(int peakTimeoutState READ peakTimeoutState NOTIFY stateChanged)
    Q_PROPERTY(int peakTimeoutSec READ peakTimeoutSec NOTIFY stateChanged)
    Q_PROPERTY(int longRangeState READ longRangeState NOTIFY stateChanged)
    Q_PROPERTY(int dpiLedEnabledState READ dpiLedEnabledState NOTIFY stateChanged)
    Q_PROPERTY(int ledOffDelaySec READ ledOffDelaySec NOTIFY stateChanged)
    Q_PROPERTY(int ledsOffMovingState READ ledsOffMovingState NOTIFY stateChanged)

    Q_PROPERTY(int activeDpiStage READ activeDpiStage NOTIFY stateChanged)
    Q_PROPERTY(QVariantList dpiStages READ dpiStages NOTIFY stateChanged)
    Q_PROPERTY(QVariantList buttons READ buttons NOTIFY stateChanged)

    Q_PROPERTY(QString languagePreference READ languagePreference WRITE setLanguagePreference NOTIFY localeChanged)
    Q_PROPERTY(int localeRevision READ localeRevision NOTIFY localeChanged)
    Q_PROPERTY(bool themeSupported READ themeSupported CONSTANT)
    Q_PROPERTY(QString themePreference READ themePreference WRITE setThemePreference NOTIFY themeChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged)
    Q_PROPERTY(bool statusError READ statusError NOTIFY statusMessageChanged)
    Q_PROPERTY(QString udevInstallCommand READ udevInstallCommand CONSTANT)

public:
    explicit AppController(QObject* parent = nullptr);

    bool busy() const { return busy_; }
    bool hasDevice() const { return !snapshots_.empty(); }
    bool permissionDenied() const;
    bool mouseSleeping() const;
    bool deviceOnline() const;
    bool backupComplete() const { return has_complete_backup(snapshots_); }
    QString warningKey() const;
    bool readOnlyMode() const;
    bool applyingDpi() const { return applying_dpi_; }

    QString modelName() const;
    QString sensorName() const;
    QString usbIds() const;
    QString connectionCode() const;
    QString linkStateCode() const;
    QString mouseFirmware() const;
    QString receiverFirmware() const;
    QString checksumSummary() const;

    int batteryPercent() const;
    bool batteryKnown() const;
    int batteryChargingState() const;
    int batteryVoltageMv() const;

    int pollingRateHz() const;
    QString lodText() const;
    int debounceMs() const;
    int motionSyncState() const;
    int rippleControlState() const;
    int angleSnappingState() const;
    QString sensorModeCode() const;

    int sleepTimerSec() const;
    int peakTimeoutState() const;
    int peakTimeoutSec() const;
    int longRangeState() const;
    int dpiLedEnabledState() const;
    int ledOffDelaySec() const;
    int ledsOffMovingState() const;

    int activeDpiStage() const;
    QVariantList dpiStages() const;
    QVariantList buttons() const;

    QString languagePreference() const { return catalog_.language_preference(); }
    void setLanguagePreference(const QString& pref);
    int localeRevision() const { return locale_revision_; }

    bool themeSupported() const { return QT_VERSION >= QT_VERSION_CHECK(6, 8, 0); }
    QString themePreference() const { return theme_preference_; }
    void setThemePreference(const QString& pref);

    QString statusMessage() const { return trKey(status_key_); }
    bool statusError() const { return status_error_; }
    QString udevInstallCommand() const;

    Q_INVOKABLE QString trKey(const QString& key) const;
    Q_INVOKABLE void refreshDevices();
    Q_INVOKABLE QVariantList dpiSlots() const;
    Q_INVOKABLE void applyDpi(int active, const QVariantList& stages);
    Q_INVOKABLE bool exportDiagnosticJson(const QString& fileUrlOrPath, bool allowIncomplete = false);
    Q_INVOKABLE void copyUdevCommand();

signals:
    void stateChanged();
    void localeChanged();
    void themeChanged();
    void statusMessageChanged();

private:
    const DeviceSnapshot* primary() const;
    void runDeviceTask(std::optional<compx::DpiConfig> edit);
    void applyTheme(const QString& pref);
    void setStatusMessage(const QString& key, bool error = false);

    LocaleCatalog catalog_;
    int locale_revision_ = 0;
    QString theme_preference_ = QStringLiteral("system");
    QString status_key_;
    bool status_error_ = false;
    bool busy_ = false;
    bool applying_dpi_ = false;
    bool probe_failed_ = false;
    std::vector<DeviceSnapshot> snapshots_;
    std::jthread probe_thread_;
};

} // namespace geartune::gui

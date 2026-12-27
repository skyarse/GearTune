#include "gui/i18n.hpp"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>

namespace geartune::gui {

LocaleCatalog::LocaleCatalog() {
    fallback_en_ = load_catalog_resource(QStringLiteral("en"));
    set_language_preference(QStringLiteral("system"));
}

QHash<QString, QString> LocaleCatalog::load_catalog_resource(const QString& code) {
    QHash<QString, QString> map;
    // Allowlist strictly prevents directory traversal or arbitrary path reads.
    if (code != QLatin1String("en") && code != QLatin1String("ru")) {
        return map;
    }

    QFile file(QStringLiteral(":/geartune/locales/%1.json").arg(code));
    if (!file.open(QIODevice::ReadOnly)) {
        return map;
    }

    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject()) {
        return map;
    }

    const QJsonObject obj = doc.object();
    for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
        if (it.value().isString()) {
            map.insert(it.key(), it.value().toString());
        }
    }
    return map;
}

QString LocaleCatalog::resolve_system_locale() {
    const QString sys = QLocale::system().name().toLower();
    if (sys.startsWith(QLatin1String("ru"))) {
        return QStringLiteral("ru");
    }
    return QStringLiteral("en");
}

void LocaleCatalog::set_language_preference(const QString& pref) {
    if (pref == QLatin1String("en") || pref == QLatin1String("ru")) {
        preference_ = pref;
        active_locale_ = pref;
    } else {
        preference_ = QStringLiteral("system");
        active_locale_ = resolve_system_locale();
    }

    if (active_locale_ == QLatin1String("en")) {
        active_map_ = fallback_en_;
    } else {
        active_map_ = load_catalog_resource(active_locale_);
    }
}

QString LocaleCatalog::translate(const QString& key) const {
    const auto it = active_map_.constFind(key);
    if (it != active_map_.constEnd() && !it.value().isEmpty()) {
        return it.value();
    }
    const auto fb = fallback_en_.constFind(key);
    if (fb != fallback_en_.constEnd()) {
        return fb.value();
    }
    return key;
}

} // namespace geartune::gui

#pragma once

#include <QHash>
#include <QString>

namespace geartune::gui {

class LocaleCatalog {
public:
    LocaleCatalog();

    void set_language_preference(const QString& pref);
    QString language_preference() const { return preference_; }
    QString active_locale() const { return active_locale_; }

    QString translate(const QString& key) const;

private:
    static QHash<QString, QString> load_catalog_resource(const QString& code);
    static QString resolve_system_locale();

    QHash<QString, QString> fallback_en_;
    QHash<QString, QString> active_map_;
    QString preference_ = QStringLiteral("system");
    QString active_locale_ = QStringLiteral("en");
};

} // namespace geartune::gui

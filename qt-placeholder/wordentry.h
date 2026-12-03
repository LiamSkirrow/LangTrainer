#pragma once

#include <QHash>
#include <QJsonObject>
#include <QStringList>
#include <QVector>

struct EntryFormSlot {
    QString id;
    QString label;
    QHash<QString, QString> dimensions;
};

namespace WordEntry {
QJsonObject definition(const QJsonObject &pack, const QString &part);
bool validateFeatures(const QJsonObject &entry, const QJsonObject &features, QString &error);
QVector<EntryFormSlot> requiredSlots(const QJsonObject &pack, const QString &part,
                             const QJsonObject &features, QString &error);
QString suggestion(const QJsonObject &pack, const QJsonObject &entry,
                   const QJsonObject &features, const QString &lemma,
                   const EntryFormSlot &slot);
}

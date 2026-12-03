#pragma once

#include <QHash>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

struct VocabEntry {
    QString id;
    QString part;
    QString key;
    QString lemma;
    QString english;
    QJsonObject features;
    QHash<QString, QStringList> forms;
};

namespace VocabularyStore {
QString packId(const QString &legacyLanguage);
QString legacyLanguage(const QString &packId);
QString legacyAttemptId(const QString &language, const QString &part, const QString &key);
QString slotForLegacyForm(const QString &language, const QString &part, const QString &key);
QString userDatabasePath();
bool definition(const QString &language, QJsonObject &result, QString &error);
bool load(const QString &language, const QString &part,
          QVector<VocabEntry> &entries, QString &error);
bool saveUser(const QString &language, const QString &part, const QString &key,
              const QString &lemma, const QString &english, const QJsonObject &features,
              const QHash<QString, QStringList> &forms, QString &error);
bool exportLanguageCsv(const QString &language, bool includePackWords,
                       const QString &destination, QString &error);
bool importLanguageCsv(const QString &language, const QString &source,
                       int &added, int &skipped, QString &error);
}

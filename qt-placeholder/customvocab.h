#pragma once

#include <QHash>
#include <QString>
#include <QVector>

struct VerbCatalog;
struct NounCatalog;
struct PronounCatalog;
struct AdjectiveCatalog;
struct PolishAdjectiveCatalog;

struct CustomWord {
    QString language;
    QString part;
    QString lemma;
    QString english;
    QString detail; // noun gender/class, pronoun family, or German adjective stem
    QHash<QString, QString> forms;
};

namespace CustomVocabulary {
bool save(const CustomWord &word, QString &error);
bool load(const QString &language, const QString &part,
          QVector<CustomWord> &words, QString &error);
bool append(VerbCatalog &catalog, QString &error);
bool append(NounCatalog &catalog, QString &error);
bool append(PronounCatalog &catalog, QString &error);
bool append(AdjectiveCatalog &catalog, QString &error);
bool append(PolishAdjectiveCatalog &catalog, QString &error);
}

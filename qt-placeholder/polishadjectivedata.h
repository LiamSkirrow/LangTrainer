#pragma once

#include "noundata.h"

struct PolishAdjectiveCatalog {
    NounCatalog nouns;
    QStringList adjectives;
    QHash<QString, QString> english;
    QHash<QString, QHash<QString, QString>> forms;

    QString form(const QString &adjective, const QString &noun,
                 const QString &caseKey, const QString &number) const;
};

bool loadPolishAdjectiveCatalog(PolishAdjectiveCatalog &catalog, QString &error);
QString polishNounClassName(const QString &nounClass);

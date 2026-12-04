#pragma once

#include "paradigmdrill.h"

struct PhraseSpec {
    ParadigmSpec exercise;
    QHash<QString, QVector<VocabEntry>> vocabulary;
    QJsonObject rules;
};

bool loadPhraseSpec(const QString &languageId, const QString &modeId,
                    PhraseSpec &spec, QString &error);
QVector<ParadigmCard> buildPhraseDeck(const PhraseSpec &spec,
    const QHash<QString, QStringList> &selected, const QStringList &numbers,
    const QStringList &articleTypes, int requestedCards);

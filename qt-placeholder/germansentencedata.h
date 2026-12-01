#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

struct GermanSentenceCard {
    QString focus;
    QString detail;
    QString english;
    QStringList answers;
    QString relativePronoun;
};

struct GermanSentenceCatalog {
    QVector<GermanSentenceCard> cards;
    QVector<GermanSentenceCard> matching(const QString &focus, const QString &detail = {}) const;
};

bool loadGermanSentenceCatalog(GermanSentenceCatalog &catalog, QString &error);

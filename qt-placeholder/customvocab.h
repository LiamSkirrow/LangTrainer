#pragma once

#include <QHash>
#include <QJsonObject>
#include <QString>
#include <QStringList>

struct CustomWord {
    QString language;
    QString part;
    QString lemma;
    QString english;
    QJsonObject features;
    QHash<QString, QStringList> forms;
};

namespace CustomVocabulary {
bool save(const CustomWord &word, QString &error);
}

#pragma once

#include <QHash>
#include <QString>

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
}

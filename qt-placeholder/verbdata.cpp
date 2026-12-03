#include "verbdata.h"
#include "vocabstore.h"
#include "packdata.h"

#include <QJsonArray>

QStringList VerbCatalog::subjectsForTense(const QString &tense) const
{
    return tenseSubjects.value(tense, subjects);
}

bool loadVerbCatalog(const QString &language, VerbCatalog &catalog, QString &error)
{
    QJsonObject pack;
    if (!VocabularyStore::definition(language, pack, error)) return false;
    const QJsonObject formSet = pack.value(QStringLiteral("form_sets")).toObject()
                                   .value(QStringLiteral("verb")).toObject();
    VerbCatalog loaded;
    loaded.language = language;
    for (const QJsonValue &groupValue : formSet.value(QStringLiteral("groups")).toArray()) {
        const QJsonObject group = groupValue.toObject();
        for (const QJsonValue &tenseValue : group.value(QStringLiteral("tense")).toArray()) {
            const QString tense = tenseValue.toString();
            if (!loaded.tenses.contains(tense)) loaded.tenses.append(tense);
            for (const QJsonValue &subjectValue : group.value(QStringLiteral("subject")).toArray()) {
                const QString subject = subjectValue.toString();
                if (!loaded.tenseSubjects[tense].contains(subject))
                    loaded.tenseSubjects[tense].append(subject);
                if (!loaded.subjects.contains(subject)) loaded.subjects.append(subject);
            }
        }
    }
    QVector<VocabEntry> words;
    if (!VocabularyStore::load(language, QStringLiteral("verb"), words, error)) return false;
    if (words.isEmpty() || loaded.tenses.isEmpty()) {
        error = QStringLiteral("The %1 verb catalog or form slots are empty.").arg(language);
        return false;
    }
    for (const VocabEntry &word : words) {
        if (word.english.isEmpty()) {
            error = QStringLiteral("Missing English meaning for %1.").arg(word.key);
            return false;
        }
        loaded.verbs.append(word.key);
        loaded.english.insert(word.key, word.english);
        loaded.forms[QStringLiteral("Verbs-en-inf")].insert(word.key, word.english);
        const QString englishPast = word.features.value(QStringLiteral("english_simple_past")).toString();
        if (!englishPast.isEmpty())
            loaded.forms[QStringLiteral("Verbs-en-simple-past")].insert(word.key, englishPast);
        for (const QString &tense : loaded.tenses)
            for (const QString &subject : loaded.subjectsForTense(tense)) {
                const QString slot = QStringLiteral("verb.%1.%2").arg(tense, subject);
                const QStringList answers = word.forms.value(slot);
                if (answers.isEmpty() || answers.first().isEmpty()) {
                    error = QStringLiteral("Missing %1 for %2 in the vocabulary database.")
                                .arg(slot, word.key);
                    return false;
                }
                loaded.forms[QStringLiteral("Verbs-%1-%2").arg(tense, subject)]
                    .insert(word.key, answers.first());
            }
    }
    catalog = loaded;
    error.clear();
    return true;
}

QString tenseName(const QString &language, const QString &tense)
{
    return packFeatureLabel(language, QStringLiteral("tense"), tense);
}

QString subjectName(const QString &language, const QString &subject)
{
    return packFeatureLabel(language, QStringLiteral("subject"), subject);
}

#include "noundata.h"
#include "vocabstore.h"

#include <QJsonArray>

QString NounCatalog::form(const QString &noun, const QString &caseKey,
                          const QString &number) const
{
    return forms.value(number + QLatin1Char('-') + caseKey).value(noun);
}

bool loadNounCatalog(const QString &language, NounCatalog &catalog, QString &error)
{
    QJsonObject pack;
    if (!VocabularyStore::definition(language, pack, error)) return false;
    const QJsonObject formSet = pack.value(QStringLiteral("form_sets")).toObject()
                                   .value(QStringLiteral("noun")).toObject();
    NounCatalog loaded;
    loaded.language = language;
    for (const QJsonValue &groupValue : formSet.value(QStringLiteral("groups")).toArray()) {
        const QJsonObject group = groupValue.toObject();
        for (const QJsonValue &number : group.value(QStringLiteral("number")).toArray()) {
            const QString value = number.toString();
            if (!loaded.numbers.contains(value)) loaded.numbers.append(value);
        }
        for (const QJsonValue &caseValue : group.value(QStringLiteral("case")).toArray()) {
            const QString value = caseValue.toString();
            if (!loaded.cases.contains(value)) loaded.cases.append(value);
        }
    }
    QVector<VocabEntry> nouns, prepositions;
    if (!VocabularyStore::load(language, QStringLiteral("noun"), nouns, error) ||
        !VocabularyStore::load(language, QStringLiteral("preposition"), prepositions, error))
        return false;
    if (nouns.isEmpty() || prepositions.isEmpty() ||
        loaded.cases.isEmpty() || loaded.numbers.isEmpty()) {
        error = QStringLiteral("The %1 noun, case, or preposition catalog is empty.").arg(language);
        return false;
    }
    for (const VocabEntry &noun : nouns) {
        const QString gender = noun.features.value(QStringLiteral("gender")).toString();
        if (noun.english.isEmpty() || gender.isEmpty()) {
            error = QStringLiteral("Missing meaning or gender for %1 noun %2.")
                        .arg(language, noun.key);
            return false;
        }
        const QString nounClass = noun.features.value(QStringLiteral("noun_class")).toString();
        if (language == QLatin1String("Polish") &&
            !QStringList{QStringLiteral("m_personal"), QStringLiteral("m_animate"),
                         QStringLiteral("m_inanimate"), QStringLiteral("f"),
                         QStringLiteral("n")}.contains(nounClass)) {
            error = QStringLiteral("Invalid Polish noun class for %1.").arg(noun.key);
            return false;
        }
        loaded.nouns.append(noun.key);
        loaded.english.insert(noun.key, noun.english);
        loaded.gender.insert(noun.key, gender);
        if (!nounClass.isEmpty()) loaded.nounClass.insert(noun.key, nounClass);
        for (const QString &number : loaded.numbers)
            for (const QString &caseKey : loaded.cases) {
                const QString slot = QStringLiteral("noun.%1.%2").arg(number, caseKey);
                const QStringList answers = noun.forms.value(slot);
                if (answers.isEmpty() || answers.first().isEmpty()) {
                    error = QStringLiteral("Missing %1 for %2.").arg(slot, noun.key);
                    return false;
                }
                loaded.forms[number + QLatin1Char('-') + caseKey]
                    .insert(noun.key, answers.first());
            }
    }
    for (const VocabEntry &preposition : prepositions) {
        const QString spelling = preposition.features.value(QStringLiteral("spelling")).toString();
        const QString caseKey = preposition.features.value(QStringLiteral("case")).toString();
        if (spelling.isEmpty() || preposition.english.isEmpty() ||
            !loaded.cases.contains(caseKey) || caseKey == QLatin1String("nominative")) {
            error = QStringLiteral("Missing spelling, meaning, or governed case for %1.")
                        .arg(preposition.key);
            return false;
        }
        loaded.prepositions.append(preposition.key);
        loaded.prepositionSpelling.insert(preposition.key, spelling);
        loaded.prepositionEnglish.insert(preposition.key, preposition.english);
        loaded.prepositionCase.insert(preposition.key, caseKey);
    }
    catalog = loaded;
    error.clear();
    return true;
}

bool loadRussianNounCatalog(NounCatalog &catalog, QString &error)
{
    return loadNounCatalog(QStringLiteral("Russian"), catalog, error);
}

QString caseName(const QString &caseKey)
{
    if (caseKey.isEmpty()) return {};
    return caseKey.left(1).toUpper() + caseKey.mid(1);
}

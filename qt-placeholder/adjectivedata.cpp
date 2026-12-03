#include "adjectivedata.h"
#include "vocabstore.h"
#include "packdata.h"

QStringList adjectivePatterns()
{
    return packFormValues(QStringLiteral("de-DE"), QStringLiteral("adjective"),
                          QStringLiteral("article_pattern"));
}

QStringList adjectiveReferents()
{
    return packFormValues(QStringLiteral("de-DE"), QStringLiteral("adjective"),
                          QStringLiteral("referent"));
}

QStringList adjectiveCases()
{
    return packFormValues(QStringLiteral("de-DE"), QStringLiteral("adjective"),
                          QStringLiteral("case"));
}

QString adjectivePatternName(const QString &pattern)
{
    return packFeatureLabel(QStringLiteral("de-DE"), QStringLiteral("article_pattern"), pattern);
}

QString adjectiveReferentName(const QString &referent)
{
    return packFeatureLabel(QStringLiteral("de-DE"), QStringLiteral("referent"), referent);
}

QString AdjectiveCatalog::form(const QString &adjective, const QString &pattern,
                               const QString &caseKey, const QString &referent) const
{
    const QString key = pattern + QLatin1Char('-') + caseKey + QLatin1Char('-') + referent;
    if (customForms.value(key).contains(adjective))
        return customForms.value(key).value(adjective);
    if (!adjectives.contains(adjective)) return {};
    return regularGermanAdjectiveForm(stems.value(adjective, adjective), pattern,
                                     caseKey, referent);
}

QString regularGermanAdjectiveForm(const QString &stem, const QString &pattern,
                                  const QString &caseKey, const QString &referent)
{
    if (stem.isEmpty() || !adjectivePatterns().contains(pattern) ||
        !adjectiveCases().contains(caseKey) || !adjectiveReferents().contains(referent)) return {};
    return stem + packMorphologyValue(QStringLiteral("de-DE"),
        {QStringLiteral("adjective_endings"), pattern, caseKey, referent});
}

QString adjectiveDeterminer(const QString &pattern, const QString &caseKey,
                            const QString &referent, int variant)
{
    if (!adjectiveCases().contains(caseKey) || !adjectiveReferents().contains(referent))
        return {};
    if (pattern == QLatin1String("definite"))
        return packMorphologyValue(QStringLiteral("de-DE"),
            {QStringLiteral("definite_articles"), caseKey, referent});
    if (pattern != QLatin1String("mixed")) return {};
    const QStringList stems = packMorphologyList(QStringLiteral("de-DE"),
        {QStringLiteral("mixed_determiner_stems"), referent});
    if (stems.isEmpty()) return {};
    const QString stem = stems.at(variant % stems.size());
    return stem + packMorphologyValue(QStringLiteral("de-DE"),
        {QStringLiteral("mixed_determiner_endings"), caseKey, referent});
}

bool loadGermanAdjectiveCatalog(AdjectiveCatalog &catalog, QString &error)
{
    AdjectiveCatalog loaded;
    if (!loadNounCatalog(QStringLiteral("de-DE"), loaded.nouns, error)) return false;
    QVector<VocabEntry> words;
    if (!VocabularyStore::load(QStringLiteral("de-DE"), QStringLiteral("adjective"), words, error))
        return false;
    if (words.isEmpty() || loaded.nouns.cases != adjectiveCases()) {
        error = QStringLiteral("The German adjective list or cases are invalid.");
        return false;
    }
    for (const VocabEntry &word : words) {
        if (word.english.isEmpty()) {
            error = QStringLiteral("Missing meaning for German adjective %1.").arg(word.key);
            return false;
        }
        loaded.adjectives.append(word.key);
        loaded.english.insert(word.key, word.english);
        const QString stem = word.features.value(QStringLiteral("stem")).toString();
        loaded.stems.insert(word.key, stem.isEmpty() ? word.key : stem);
        for (const QString &pattern : adjectivePatterns())
            for (const QString &caseKey : adjectiveCases())
                for (const QString &referent : adjectiveReferents()) {
                    const QString slot = QStringLiteral("adjective.%1.%2.%3")
                                             .arg(pattern, caseKey, referent);
                    const QStringList answers = word.forms.value(slot);
                    if (answers.isEmpty() || answers.first().isEmpty()) {
                        error = QStringLiteral("Missing %1 for %2.").arg(slot, word.key);
                        return false;
                    }
                    loaded.customForms[QStringLiteral("%1-%2-%3").arg(pattern, caseKey, referent)]
                        .insert(word.key, answers.first());
                }
    }
    for (const QString &gender : {QStringLiteral("m"), QStringLiteral("f"), QStringLiteral("n")}) {
        bool found = false;
        for (const QString &noun : loaded.nouns.nouns)
            found |= loaded.nouns.gender.value(noun) == gender;
        if (!found) {
            error = QStringLiteral("No %1 noun for German adjective cards.").arg(gender);
            return false;
        }
    }
    catalog = loaded;
    error.clear();
    return true;
}

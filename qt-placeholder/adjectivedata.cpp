#include "adjectivedata.h"
#include "vocabstore.h"

namespace {

const QStringList cases = {QStringLiteral("nominative"), QStringLiteral("accusative"),
                           QStringLiteral("dative"), QStringLiteral("genitive")};
const QStringList referents = {QStringLiteral("m"), QStringLiteral("f"),
                               QStringLiteral("n"), QStringLiteral("pl")};
const QStringList patterns = {QStringLiteral("definite"), QStringLiteral("mixed"),
                              QStringLiteral("none")};

// Indices: definite/mixed/no article, then case, then masculine/feminine/neuter/plural.
const char *const endings[3][4][4] = {
    {{"e", "e", "e", "en"}, {"en", "e", "e", "en"},
     {"en", "en", "en", "en"}, {"en", "en", "en", "en"}},
    {{"er", "e", "es", "en"}, {"en", "e", "es", "en"},
     {"en", "en", "en", "en"}, {"en", "en", "en", "en"}},
    {{"er", "e", "es", "e"}, {"en", "e", "es", "e"},
     {"em", "er", "em", "en"}, {"en", "er", "en", "er"}}
};

const char *const definiteArticles[4][4] = {
    {"der", "die", "das", "die"}, {"den", "die", "das", "die"},
    {"dem", "der", "dem", "den"}, {"des", "der", "des", "der"}
};
const char *const mixedEndings[4][4] = {
    {"", "e", "", "e"}, {"en", "e", "", "e"},
    {"em", "er", "em", "en"}, {"es", "er", "es", "er"}
};

} // namespace

QStringList adjectivePatterns() { return patterns; }
QStringList adjectiveReferents() { return referents; }

QString adjectivePatternName(const QString &pattern)
{
    if (pattern == QLatin1String("definite")) return QStringLiteral("Definite article (weak)");
    if (pattern == QLatin1String("mixed")) return QStringLiteral("Ein / kein / possessive (mixed)");
    if (pattern == QLatin1String("none")) return QStringLiteral("No article (strong)");
    return pattern;
}

QString adjectiveReferentName(const QString &referent)
{
    if (referent == QLatin1String("m")) return QStringLiteral("Masculine singular");
    if (referent == QLatin1String("f")) return QStringLiteral("Feminine singular");
    if (referent == QLatin1String("n")) return QStringLiteral("Neuter singular");
    if (referent == QLatin1String("pl")) return QStringLiteral("Plural");
    return referent;
}

QString AdjectiveCatalog::form(const QString &adjective, const QString &pattern,
                               const QString &caseKey, const QString &referent) const
{
    const QString key = pattern + QLatin1Char('-') + caseKey + QLatin1Char('-') + referent;
    if (customForms.value(key).contains(adjective))
        return customForms.value(key).value(adjective);
    const int p = patterns.indexOf(pattern);
    const int c = cases.indexOf(caseKey);
    const int r = referents.indexOf(referent);
    if (!adjectives.contains(adjective) || p < 0 || c < 0 || r < 0) return {};
    return stems.value(adjective, adjective) + QString::fromLatin1(endings[p][c][r]);
}

QString regularGermanAdjectiveForm(const QString &stem, const QString &pattern,
                                  const QString &caseKey, const QString &referent)
{
    const int p = patterns.indexOf(pattern);
    const int c = cases.indexOf(caseKey);
    const int r = referents.indexOf(referent);
    if (stem.isEmpty() || p < 0 || c < 0 || r < 0) return {};
    return stem + QString::fromLatin1(endings[p][c][r]);
}

QString adjectiveDeterminer(const QString &pattern, const QString &caseKey,
                            const QString &referent, int variant)
{
    const int c = cases.indexOf(caseKey);
    const int r = referents.indexOf(referent);
    if (c < 0 || r < 0) return {};
    if (pattern == QLatin1String("definite"))
        return QString::fromLatin1(definiteArticles[c][r]);
    if (pattern != QLatin1String("mixed")) return {};
    // Ein has no plural; use kein or mein for those cards.
    const int choice = variant % 3;
    const QString stem = choice == 2 ? QStringLiteral("mein")
        : choice == 1 || r == 3 ? QStringLiteral("kein") : QStringLiteral("ein");
    return stem + QString::fromLatin1(mixedEndings[c][r]);
}

bool loadGermanAdjectiveCatalog(AdjectiveCatalog &catalog, QString &error)
{
    AdjectiveCatalog loaded;
    if (!loadNounCatalog(QStringLiteral("German"), loaded.nouns, error)) return false;
    QVector<VocabEntry> words;
    if (!VocabularyStore::load(QStringLiteral("German"), QStringLiteral("adjective"), words, error))
        return false;
    if (words.isEmpty() || loaded.nouns.cases != cases) {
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
        for (const QString &pattern : patterns)
            for (const QString &caseKey : cases)
                for (const QString &referent : referents) {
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

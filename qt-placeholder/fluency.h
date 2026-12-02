#pragma once

#include <QSettings>
#include <QString>
#include <memory>

struct VerbCatalog;
struct NounCatalog;
struct PronounCatalog;
struct AdjectiveCatalog;
struct PolishAdjectiveCatalog;

struct FluencyScore {
    int correct = 0;
    int attempts = 0;
    bool strong() const { return attempts >= 8 && correct * 5 >= attempts * 4; }
};

struct FluencySummary {
    int strong = 0;
    int tried = 0;
    int total = 0;
    QString strongText() const;
    QString triedText() const;
    QString description() const;
};

// Each form and its base word keep independent rolling windows of ten results.
class FluencyStore {
public:
    FluencyStore();
    explicit FluencyStore(const QString &iniFilePath);

    void record(const QString &language, const QString &partOfSpeech,
                const QString &lemma, const QString &formKey, bool correct);
    QString formRating(const QString &language, const QString &partOfSpeech,
                       const QString &lemma, const QString &formKey) const;
    QString wordRating(const QString &language, const QString &partOfSpeech,
                       const QString &lemma) const;
    FluencyScore formScore(const QString &language, const QString &partOfSpeech,
                           const QString &lemma, const QString &formKey) const;

private:
    QString rating(const QString &scope, const QString &language,
                   const QString &partOfSpeech, const QString &lemma,
                   const QString &formKey) const;
    QString key(const QString &scope, const QString &language,
                const QString &partOfSpeech, const QString &lemma,
                const QString &formKey) const;
    std::unique_ptr<QSettings> settings_;
};

FluencySummary summarizeVerb(const FluencyStore &store, const VerbCatalog &catalog,
                             const QString &verb);
FluencySummary summarizeNoun(const FluencyStore &store, const NounCatalog &catalog,
                             const QString &noun);
FluencySummary summarizePronoun(const FluencyStore &store, const PronounCatalog &catalog,
                                const QString &pronoun);
FluencySummary summarizeGermanAdjective(const FluencyStore &store,
                                        const AdjectiveCatalog &catalog,
                                        const QString &adjective);
FluencySummary summarizePolishAdjective(const FluencyStore &store,
                                        const PolishAdjectiveCatalog &catalog,
                                        const QString &adjective);

namespace FluencyKey {
QString verb(const QString &tense, const QString &subject);
QString noun(const QString &number, const QString &caseKey);
QString pronoun(const QString &caseKey, const QString &use, const QString &referent);
QString germanAdjective(const QString &pattern, const QString &caseKey,
                        const QString &referent);
QString polishAdjective(const QString &number, const QString &caseKey,
                        const QString &nounClass);
}

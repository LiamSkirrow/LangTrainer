#pragma once

#include <QSqlDatabase>
#include <QString>
#include <QStringList>

struct VerbCatalog;
struct NounCatalog;
struct PronounCatalog;
struct AdjectiveCatalog;
struct PolishAdjectiveCatalog;

struct FluencyScore {
    int correct = 0;
    int attempts = 0;
    bool strong() const { return attempts == 5 && correct >= 4; }
};

struct FluencySummary {
    int strong = 0;
    int tried = 0;
    int total = 0;
    QString strongText() const;
    QString triedText() const;
    QString description() const;
};

enum class AttemptOutcome { Correct, Incorrect, Revealed };

// Keeps every scored direct-drill attempt; fluency reads its most recent five.
class FluencyStore {
public:
    FluencyStore();
    explicit FluencyStore(const QString &databasePath);
    ~FluencyStore();
    FluencyStore(const FluencyStore &) = delete;
    FluencyStore &operator=(const FluencyStore &) = delete;

    static void setDatabasePathForTesting(const QString &databasePath);
    static QString databasePath();
    bool ready() const { return error_.isEmpty(); }
    QString error() const { return error_; }

    bool record(const QString &language, const QString &partOfSpeech,
                const QString &lemma, const QString &formKey, AttemptOutcome outcome,
                const QString &drillMode = {});
    bool record(const QString &language, const QString &partOfSpeech,
                const QString &lemma, const QString &formKey, bool correct,
                const QString &drillMode = {});
    QString formRating(const QString &language, const QString &partOfSpeech,
                       const QString &lemma, const QString &formKey) const;
    QString wordRating(const QString &language, const QString &partOfSpeech,
                       const QString &lemma) const;
    FluencyScore formScore(const QString &language, const QString &partOfSpeech,
                           const QString &lemma, const QString &formKey) const;

private:
    QString rating(bool byForm, const QString &language,
                   const QString &partOfSpeech, const QString &lemma,
                   const QString &formKey) const;
    FluencyScore score(bool byForm, const QString &language,
                       const QString &partOfSpeech, const QString &lemma,
                       const QString &formKey) const;
    QSqlDatabase database_;
    QString connectionName_;
    QString error_;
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
QString dimensions(const QStringList &values);
QString verb(const QString &tense, const QString &subject);
QString noun(const QString &number, const QString &caseKey);
QString pronoun(const QString &caseKey, const QString &use, const QString &referent);
QString germanAdjective(const QString &pattern, const QString &caseKey,
                        const QString &referent);
QString polishAdjective(const QString &number, const QString &caseKey,
                        const QString &nounClass);
}

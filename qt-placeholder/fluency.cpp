#include "fluency.h"
#include "verbdata.h"
#include "noundata.h"
#include "pronoundata.h"
#include "adjectivedata.h"
#include "polishadjectivedata.h"
#include "vocabstore.h"
#include "packdata.h"

#include <QByteArray>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QDebug>
#include <QSettings>
#include <QSet>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QStringList>
#include <QUuid>

namespace {
QString packed(const QStringList &parts)
{
    QByteArray bytes;
    for (const QString &part : parts) {
        const QByteArray value = part.toUtf8();
        bytes += QByteArray::number(value.size()) + ':' + value;
    }
    return QString::fromLatin1(bytes.toBase64(
        QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}

QString formParts(const QStringList &parts)
{
    return packed(parts);
}

QString &testDatabasePath()
{
    static QString path;
    return path;
}

QString vocabularyId(const QString &language, const QString &partOfSpeech,
                     const QString &lemma)
{
    return VocabularyStore::legacyAttemptId(language, partOfSpeech, lemma);
}

QString drillName(const QString &partOfSpeech)
{
    if (partOfSpeech == QLatin1String("verb")) return QStringLiteral("verb_conjugation");
    if (partOfSpeech == QLatin1String("noun")) return QStringLiteral("noun_declension");
    if (partOfSpeech == QLatin1String("pronoun")) return QStringLiteral("pronoun_declension");
    return QStringLiteral("adjective_declension");
}

FluencySummary summarizeForms(const FluencyStore &store, const QString &language,
                              const QString &partOfSpeech, const QString &lemma,
                              const QSet<QString> &formKeys)
{
    FluencySummary summary;
    summary.total = formKeys.size();
    for (const QString &formKey : formKeys) {
        const FluencyScore score = store.formScore(language, partOfSpeech, lemma, formKey);
        if (score.attempts > 0) ++summary.tried;
        if (score.strong()) ++summary.strong;
    }
    return summary;
}
}

QString FluencySummary::strongText() const
{
    return tried == 0 ? QStringLiteral("N/A")
                      : QStringLiteral("%1 / %2").arg(strong).arg(total);
}

QString FluencySummary::triedText() const
{
    return QStringLiteral("%1 / %2").arg(tried).arg(total);
}

QString FluencySummary::description() const
{
    if (tried == 0) return QStringLiteral("No forms tried (0 / %1)").arg(total);
    return QStringLiteral("%1 strong · %2 tried").arg(strongText(), triedText());
}

void FluencyStore::setDatabasePathForTesting(const QString &databasePath)
{
    testDatabasePath() = databasePath;
}

QString FluencyStore::databasePath()
{
    if (!testDatabasePath().isEmpty()) return testDatabasePath();
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
        .filePath(QStringLiteral("attempts.sqlite"));
}

FluencyStore::FluencyStore() : FluencyStore(databasePath()) {}

FluencyStore::FluencyStore(const QString &databasePath)
{
    QString path = databasePath;
    if (path.isEmpty()) {
        const QString folder = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        if (folder.isEmpty()) {
            error_ = QStringLiteral("No writable application-data folder was found.");
            return;
        }
        path = QDir(folder).filePath(QStringLiteral("attempts.sqlite"));
    }
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
        error_ = QStringLiteral("Could not create the attempt-log folder: %1").arg(path);
        return;
    }
    connectionName_ = QUuid::createUuid().toString(QUuid::WithoutBraces);
    database_ = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connectionName_);
    database_.setDatabaseName(path);
    if (!database_.open()) {
        error_ = QStringLiteral("Could not open the attempt log: %1")
                     .arg(database_.lastError().text());
        return;
    }
    QSqlQuery query(database_);
    if (!query.exec(QStringLiteral(
            "CREATE TABLE IF NOT EXISTS attempts ("
            "id INTEGER PRIMARY KEY AUTOINCREMENT, "
            "attempted_at_utc TEXT NOT NULL, "
            "vocab_id TEXT NOT NULL, language TEXT NOT NULL, "
            "part_of_speech TEXT NOT NULL, lemma TEXT NOT NULL, "
            "form_key TEXT NOT NULL, drill_mode TEXT NOT NULL, "
            "selection_mode TEXT NOT NULL, "
            "outcome TEXT NOT NULL CHECK(outcome IN ('correct','incorrect','revealed')))")) ||
        !query.exec(QStringLiteral(
            "CREATE INDEX IF NOT EXISTS attempts_form_recent "
            "ON attempts(vocab_id, form_key, id DESC)")) ||
        !query.exec(QStringLiteral(
            "CREATE INDEX IF NOT EXISTS attempts_word_recent "
            "ON attempts(vocab_id, id DESC)"))) {
        error_ = QStringLiteral("Could not initialize the attempt log: %1")
                     .arg(query.lastError().text());
    }
}

FluencyStore::~FluencyStore()
{
    if (connectionName_.isEmpty()) return;
    database_.close();
    database_ = QSqlDatabase();
    QSqlDatabase::removeDatabase(connectionName_);
}

bool FluencyStore::record(const QString &language, const QString &partOfSpeech,
                          const QString &lemma, const QString &formKey, bool correct,
                          const QString &drillMode)
{
    return record(language, partOfSpeech, lemma, formKey,
                  correct ? AttemptOutcome::Correct : AttemptOutcome::Incorrect, drillMode);
}

bool FluencyStore::record(const QString &language, const QString &partOfSpeech,
                          const QString &lemma, const QString &formKey, AttemptOutcome outcome,
                          const QString &drillMode)
{
    if (!ready() || language.isEmpty() || partOfSpeech.isEmpty() ||
        lemma.isEmpty() || formKey.isEmpty()) return false;
    const QString result = outcome == AttemptOutcome::Correct ? QStringLiteral("correct")
        : outcome == AttemptOutcome::Incorrect ? QStringLiteral("incorrect")
                                               : QStringLiteral("revealed");
    QString selectionMode = QSettings().value(QStringLiteral("practiceMode"),
                                              QStringLiteral("free")).toString();
    if (selectionMode == QLatin1String("langtrainer")) selectionMode = QStringLiteral("scheduled");
    QSqlQuery query(database_);
    query.prepare(QStringLiteral(
        "INSERT INTO attempts (attempted_at_utc, vocab_id, language, part_of_speech, "
        "lemma, form_key, drill_mode, selection_mode, outcome) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)"));
    query.addBindValue(QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));
    query.addBindValue(vocabularyId(language, partOfSpeech, lemma));
    query.addBindValue(VocabularyStore::packId(language));
    query.addBindValue(partOfSpeech);
    query.addBindValue(lemma);
    query.addBindValue(formKey);
    query.addBindValue(drillMode.isEmpty() ? drillName(partOfSpeech) : drillMode);
    query.addBindValue(selectionMode);
    query.addBindValue(result);
    if (query.exec()) return true;
    qWarning().noquote() << "Could not save a vocabulary attempt:" << query.lastError().text();
    return false;
}

FluencyScore FluencyStore::score(bool byForm, const QString &language,
                                 const QString &partOfSpeech, const QString &lemma,
                                 const QString &formKey) const
{
    FluencyScore result;
    if (!ready()) return result;
    QSqlQuery query(database_);
    query.prepare(byForm
        ? QStringLiteral("SELECT outcome FROM attempts WHERE vocab_id = ? AND form_key = ? "
                         "ORDER BY id DESC LIMIT 5")
        : QStringLiteral("SELECT outcome FROM attempts WHERE vocab_id = ? "
                         "ORDER BY id DESC LIMIT 5"));
    query.addBindValue(vocabularyId(language, partOfSpeech, lemma));
    if (byForm) query.addBindValue(formKey);
    if (!query.exec()) {
        qWarning().noquote() << "Could not read vocabulary attempts:" << query.lastError().text();
        return result;
    }
    while (query.next()) {
        ++result.attempts;
        if (query.value(0).toString() == QLatin1String("correct")) ++result.correct;
    }
    return result;
}

QString FluencyStore::rating(bool byForm, const QString &language,
                             const QString &partOfSpeech, const QString &lemma,
                             const QString &formKey) const
{
    const FluencyScore result = score(byForm, language, partOfSpeech, lemma, formKey);
    if (result.attempts == 0) return QStringLiteral("N/A");
    const int percent = (100 * result.correct + result.attempts / 2) / result.attempts;
    return QStringLiteral("%1% (%2/%3)").arg(percent).arg(result.correct).arg(result.attempts);
}

QString FluencyStore::formRating(const QString &language, const QString &partOfSpeech,
                                 const QString &lemma, const QString &formKey) const
{
    return rating(true, language, partOfSpeech, lemma, formKey);
}

FluencyScore FluencyStore::formScore(const QString &language,
                                     const QString &partOfSpeech,
                                     const QString &lemma, const QString &formKey) const
{
    return score(true, language, partOfSpeech, lemma, formKey);
}

QString FluencyStore::wordRating(const QString &language, const QString &partOfSpeech,
                                 const QString &lemma) const
{
    return rating(false, language, partOfSpeech, lemma, {});
}

namespace FluencyKey {
QString dimensions(const QStringList &values)
{ return formParts(values); }

QString verb(const QString &tense, const QString &subject)
{ return formParts({tense, subject}); }

QString noun(const QString &number, const QString &caseKey)
{ return formParts({number, caseKey}); }

QString pronoun(const QString &caseKey, const QString &use, const QString &referent)
{ return formParts({caseKey, use, referent}); }

QString germanAdjective(const QString &pattern, const QString &caseKey,
                        const QString &referent)
{ return formParts({pattern, caseKey, referent}); }

QString polishAdjective(const QString &number, const QString &caseKey,
                        const QString &nounClass)
{
    const QString type = packMorphologyValue(QStringLiteral("pl-PL"),
        {QStringLiteral("adjective_noun_class"), number, nounClass});
    return formParts({number, caseKey, type});
}
} // namespace FluencyKey

FluencySummary summarizeVerb(const FluencyStore &store, const VerbCatalog &catalog,
                             const QString &verb)
{
    QSet<QString> keys;
    for (const QString &tense : catalog.tenses)
        for (const QString &subject : catalog.subjectsForTense(tense))
            if (!catalog.forms.value(QStringLiteral("Verbs-%1-%2").arg(tense, subject))
                     .value(verb).isEmpty())
                keys.insert(FluencyKey::verb(tense, subject));
    return summarizeForms(store, catalog.language, QStringLiteral("verb"), verb, keys);
}

FluencySummary summarizeNoun(const FluencyStore &store, const NounCatalog &catalog,
                             const QString &noun)
{
    QSet<QString> keys;
    for (const QString &number : catalog.numbers)
        for (const QString &caseKey : catalog.cases)
            if (!catalog.form(noun, caseKey, number).isEmpty())
                keys.insert(FluencyKey::noun(number, caseKey));
    return summarizeForms(store, catalog.language, QStringLiteral("noun"), noun, keys);
}

FluencySummary summarizePronoun(const FluencyStore &store, const PronounCatalog &catalog,
                                const QString &pronoun)
{
    QSet<QString> keys;
    const bool personal = catalog.kind.value(pronoun) == QLatin1String("personal");
    for (const QString &caseKey : catalog.cases) {
        if (personal) {
            if (!catalog.answers(pronoun, caseKey).isEmpty())
                keys.insert(FluencyKey::pronoun(caseKey, {}, {}));
        } else {
            for (const QString &use : {QStringLiteral("before"), QStringLiteral("alone")})
                for (const QString &referent : {QStringLiteral("m"), QStringLiteral("f"),
                                                QStringLiteral("n"), QStringLiteral("pl")})
                    if (!catalog.answers(pronoun, caseKey, use, referent).isEmpty())
                        keys.insert(FluencyKey::pronoun(caseKey, use, referent));
        }
    }
    return summarizeForms(store, QStringLiteral("de-DE"), QStringLiteral("pronoun"), pronoun, keys);
}

FluencySummary summarizeGermanAdjective(const FluencyStore &store,
                                        const AdjectiveCatalog &catalog,
                                        const QString &adjective)
{
    QSet<QString> keys;
    for (const QString &pattern : adjectivePatterns())
        for (const QString &caseKey : catalog.nouns.cases)
            for (const QString &referent : adjectiveReferents())
                if (!catalog.form(adjective, pattern, caseKey, referent).isEmpty())
                    keys.insert(FluencyKey::germanAdjective(pattern, caseKey, referent));
    return summarizeForms(store, QStringLiteral("de-DE"), QStringLiteral("adjective"),
                          adjective, keys);
}

FluencySummary summarizePolishAdjective(const FluencyStore &store,
                                        const PolishAdjectiveCatalog &catalog,
                                        const QString &adjective)
{
    QSet<QString> keys;
    for (auto it = catalog.forms.cbegin(); it != catalog.forms.cend(); ++it) {
        if (it.value().value(adjective).isEmpty()) continue;
        const QStringList parts = it.key().split(QLatin1Char('-'));
        if (parts.size() == 3)
            keys.insert(FluencyKey::polishAdjective(parts.at(0), parts.at(1), parts.at(2)));
    }
    return summarizeForms(store, QStringLiteral("pl-PL"), QStringLiteral("adjective"),
                          adjective, keys);
}

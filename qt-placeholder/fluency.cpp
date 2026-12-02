#include "fluency.h"
#include "verbdata.h"
#include "noundata.h"
#include "pronoundata.h"
#include "adjectivedata.h"
#include "polishadjectivedata.h"

#include <QByteArray>
#include <QSet>
#include <QStringList>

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

FluencyStore::FluencyStore() : settings_(std::make_unique<QSettings>()) {}

FluencyStore::FluencyStore(const QString &iniFilePath)
    : settings_(std::make_unique<QSettings>(iniFilePath, QSettings::IniFormat)) {}

QString FluencyStore::key(const QString &scope, const QString &language,
                          const QString &partOfSpeech, const QString &lemma,
                          const QString &formKey) const
{
    return QStringLiteral("fluency/v1/%1/%2")
        .arg(scope, packed({language, partOfSpeech, lemma, formKey}));
}

void FluencyStore::record(const QString &language, const QString &partOfSpeech,
                          const QString &lemma, const QString &formKey, bool correct)
{
    if (language.isEmpty() || partOfSpeech.isEmpty() || lemma.isEmpty() || formKey.isEmpty())
        return;
    for (const QString &scope : {QStringLiteral("word"), QStringLiteral("form")}) {
        const QString path = key(scope, language, partOfSpeech, lemma,
                                 scope == QLatin1String("form") ? formKey : QString());
        QString results = settings_->value(path).toString();
        results.append(correct ? QLatin1Char('1') : QLatin1Char('0'));
        settings_->setValue(path, results.right(10));
    }
    settings_->sync();
}

QString FluencyStore::rating(const QString &scope, const QString &language,
                             const QString &partOfSpeech, const QString &lemma,
                             const QString &formKey) const
{
    const QString results = settings_->value(
        key(scope, language, partOfSpeech, lemma, formKey)).toString();
    if (results.isEmpty()) return QStringLiteral("N/A");
    const int correct = results.count(QLatin1Char('1'));
    const int percent = (100 * correct + results.size() / 2) / results.size();
    return QStringLiteral("%1% (%2/%3)").arg(percent).arg(correct).arg(results.size());
}

QString FluencyStore::formRating(const QString &language, const QString &partOfSpeech,
                                 const QString &lemma, const QString &formKey) const
{
    return rating(QStringLiteral("form"), language, partOfSpeech, lemma, formKey);
}

FluencyScore FluencyStore::formScore(const QString &language,
                                     const QString &partOfSpeech,
                                     const QString &lemma, const QString &formKey) const
{
    const QString results = settings_->value(
        key(QStringLiteral("form"), language, partOfSpeech, lemma, formKey)).toString();
    return {static_cast<int>(results.count(QLatin1Char('1'))),
            static_cast<int>(results.size())};
}

QString FluencyStore::wordRating(const QString &language, const QString &partOfSpeech,
                                 const QString &lemma) const
{
    return rating(QStringLiteral("word"), language, partOfSpeech, lemma, {});
}

namespace FluencyKey {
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
    QString type = nounClass;
    if (number == QLatin1String("plural"))
        type = nounClass == QLatin1String("m_personal") ? QStringLiteral("m_personal")
                                                       : QStringLiteral("other");
    else if (nounClass == QLatin1String("m_personal"))
        type = QStringLiteral("m_animate");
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
    return summarizeForms(store, QStringLiteral("German"), QStringLiteral("pronoun"), pronoun, keys);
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
    return summarizeForms(store, QStringLiteral("German"), QStringLiteral("adjective"),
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
    return summarizeForms(store, QStringLiteral("Polish"), QStringLiteral("adjective"),
                          adjective, keys);
}

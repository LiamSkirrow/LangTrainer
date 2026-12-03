#include "pronoundata.h"
#include "vocabstore.h"

#include <QJsonArray>

namespace {

QString formKey(const QString &kind, const QString &caseKey,
                const QString &use, const QString &referent)
{
    if (kind == QLatin1String("personal"))
        return QStringLiteral("personal-%1").arg(caseKey);
    return QStringLiteral("%1-%2-%3").arg(use, referent, caseKey);
}

} // namespace

QStringList PronounCatalog::answers(const QString &pronoun, const QString &caseKey,
                                    const QString &use, const QString &referent) const
{
    return forms.value(formKey(kind.value(pronoun), caseKey, use, referent)).value(pronoun);
}

QString PronounCatalog::displayName(const QString &pronoun) const
{
    return QStringLiteral("%1 — %2").arg(lemma.value(pronoun), english.value(pronoun));
}

bool loadGermanPronounCatalog(PronounCatalog &catalog, QString &error)
{
    QJsonObject pack;
    if (!VocabularyStore::definition(QStringLiteral("German"), pack, error)) return false;
    const QJsonObject formSet = pack.value(QStringLiteral("form_sets")).toObject()
                                   .value(QStringLiteral("personal_pronoun")).toObject();
    PronounCatalog loaded;
    for (const QJsonValue &groupValue : formSet.value(QStringLiteral("groups")).toArray())
        for (const QJsonValue &caseValue : groupValue.toObject().value(QStringLiteral("case")).toArray()) {
            const QString caseKey = caseValue.toString();
            if (!loaded.cases.contains(caseKey)) loaded.cases.append(caseKey);
        }
    QVector<VocabEntry> words;
    if (!VocabularyStore::load(QStringLiteral("German"), QStringLiteral("pronoun"), words, error))
        return false;
    if (words.isEmpty() || loaded.cases.isEmpty()) {
        error = QStringLiteral("The German pronoun list or cases are empty.");
        return false;
    }
    for (const VocabEntry &word : words) {
        const QString kind = word.features.value(QStringLiteral("kind")).toString();
        if (word.lemma.isEmpty() || word.english.isEmpty() ||
            (kind != QLatin1String("personal") && kind != QLatin1String("possessive"))) {
            error = QStringLiteral("Invalid German pronoun: %1.").arg(word.key);
            return false;
        }
        loaded.pronouns.append(word.key);
        loaded.kind.insert(word.key, kind);
        loaded.lemma.insert(word.key, word.lemma);
        loaded.english.insert(word.key, word.english);
        for (const QString &caseKey : loaded.cases) {
            if (kind == QLatin1String("personal")) {
                const QString slot = QStringLiteral("personal_pronoun.%1").arg(caseKey);
                const QStringList answers = word.forms.value(slot);
                if (answers.isEmpty()) {
                    error = QStringLiteral("Missing %1 for %2.").arg(slot, word.key);
                    return false;
                }
                loaded.forms[QStringLiteral("personal-%1").arg(caseKey)]
                    .insert(word.key, answers);
            } else {
                for (const QString &use : {QStringLiteral("before"), QStringLiteral("alone")})
                    for (const QString &referent : {QStringLiteral("m"), QStringLiteral("f"),
                                                    QStringLiteral("n"), QStringLiteral("pl")}) {
                        const QString slot = QStringLiteral("possessive_pronoun.%1.%2.%3")
                                                 .arg(use, referent, caseKey);
                        const QStringList answers = word.forms.value(slot);
                        if (answers.isEmpty()) {
                            error = QStringLiteral("Missing %1 for %2.").arg(slot, word.key);
                            return false;
                        }
                        loaded.forms[QStringLiteral("%1-%2-%3").arg(use, referent, caseKey)]
                            .insert(word.key, answers);
                    }
            }
        }
    }
    catalog = loaded;
    error.clear();
    return true;
}

QString pronounUseName(const QString &use)
{
    return use == QLatin1String("before")
        ? QStringLiteral("Before a noun") : QStringLiteral("Standalone (replaces the noun)");
}

QString pronounReferentName(const QString &referent)
{
    if (referent == QLatin1String("m")) return QStringLiteral("Masculine singular (der Mann)");
    if (referent == QLatin1String("f")) return QStringLiteral("Feminine singular (die Frau)");
    if (referent == QLatin1String("n")) return QStringLiteral("Neuter singular (das Kind)");
    if (referent == QLatin1String("pl")) return QStringLiteral("Plural (die Kinder)");
    return referent;
}

#include "germansentencedata.h"

#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>

QVector<GermanSentenceCard> GermanSentenceCatalog::matching(const QString &focus,
                                                               const QString &detail) const
{
    QVector<GermanSentenceCard> result;
    for (const auto &card : cards)
        if (card.focus == focus && card.detail == detail) result.append(card);
    return result;
}

bool loadGermanSentenceCatalog(GermanSentenceCatalog &catalog, QString &error)
{
    QFile file(QStringLiteral(":/data/german_sentences.json"));
    if (!file.open(QIODevice::ReadOnly)) {
        error = QStringLiteral("Could not open bundled German sentence cards. Rebuild the project.");
        return false;
    }
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isArray()) {
        error = QStringLiteral("Invalid German sentence bank: %1").arg(parseError.errorString());
        return false;
    }
    const QSet<QString> simple = {QStringLiteral("pronouns"), QStringLiteral("adjectives")};
    const QSet<QString> conjunctions = {QStringLiteral("weil"), QStringLiteral("dass"),
        QStringLiteral("wenn"), QStringLiteral("obwohl"), QStringLiteral("bevor"),
        QStringLiteral("als")};
    const QSet<QString> relativeCases = {QStringLiteral("nominative"),
        QStringLiteral("accusative"), QStringLiteral("dative"), QStringLiteral("genitive")};
    const QHash<QString, QSet<QString>> relativePronouns = {
        {QStringLiteral("nominative"), {QStringLiteral("der"), QStringLiteral("die"), QStringLiteral("das")}},
        {QStringLiteral("accusative"), {QStringLiteral("den"), QStringLiteral("die"), QStringLiteral("das")}},
        {QStringLiteral("dative"), {QStringLiteral("dem"), QStringLiteral("der")}},
        {QStringLiteral("genitive"), {QStringLiteral("dessen"), QStringLiteral("deren")}}
    };
    GermanSentenceCatalog loaded;
    QSet<QString> seen;
    for (const QJsonValue &value : document.array()) {
        if (!value.isObject()) { error = QStringLiteral("A sentence card is not an object."); return false; }
        const QJsonObject object = value.toObject();
        GermanSentenceCard card;
        card.focus = object.value(QStringLiteral("focus")).toString();
        card.detail = object.value(QStringLiteral("detail")).toString();
        card.english = object.value(QStringLiteral("english")).toString();
        card.relativePronoun = object.value(QStringLiteral("relative_pronoun")).toString();
        for (const QJsonValue &answer : object.value(QStringLiteral("answers")).toArray())
            if (answer.isString()) card.answers.append(answer.toString());
        const bool validTopic = (simple.contains(card.focus) && card.detail.isEmpty()) ||
            (card.focus == QLatin1String("subordinate") && conjunctions.contains(card.detail)) ||
            (card.focus == QLatin1String("relative") && relativeCases.contains(card.detail) &&
             relativePronouns.value(card.detail).contains(card.relativePronoun));
        const QString id = card.focus + QLatin1Char('|') + card.detail + QLatin1Char('|') + card.english;
        if (!validTopic || (card.focus != QLatin1String("relative") && !card.relativePronoun.isEmpty()) ||
            card.english.isEmpty() ||
            card.answers.isEmpty() || seen.contains(id)) {
            error = QStringLiteral("Incomplete or duplicate German sentence card: %1").arg(id);
            return false;
        }
        seen.insert(id);
        for (const QString &answer : card.answers)
            if (answer.trimmed().isEmpty()) {
                error = QStringLiteral("Empty German answer for: %1").arg(id);
                return false;
            }
        loaded.cards.append(card);
    }
    const auto topics = simple.values();
    for (const QString &conjunction : conjunctions)
        if (loaded.matching(QStringLiteral("subordinate"), conjunction).size() < 3) {
            error = QStringLiteral("Too few cards for %1 subordinate clauses.").arg(conjunction);
            return false;
        }
    for (const QString &caseKey : relativeCases)
        if (loaded.matching(QStringLiteral("relative"), caseKey).size() < 3) {
            error = QStringLiteral("Too few cards for %1 relative clauses.").arg(caseKey);
            return false;
        }
    for (const QString &topic : topics)
        if (loaded.matching(topic).size() < 3) {
            error = QStringLiteral("Too few German sentence cards for %1.").arg(topic);
            return false;
        }
    catalog = loaded;
    error.clear();
    return true;
}

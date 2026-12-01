#include "germansentencegenerator.h"
#include <QRandomGenerator>
#include <utility>

namespace {
struct Frame {
    const char *verb;
    const char *englishBase;
    const char *englishThird;
    const char *englishPast;
    const char *englishParticiple;
    QStringList objects;
};
struct Subject {
    const char *german;
    const char *english;
    const char *formKey;
    bool thirdSingular;
};

const QVector<Frame> frames = {
    {"sehen", "see", "sees", "saw", "seen", {"Mann", "Frau", "Kind", "Hund", "Buch", "Auto", "Haus", "Zug", "Schlüssel", "Apfel", "Tasche", "Telefon", "Bild", "Tisch"}},
    {"finden", "find", "finds", "found", "found", {"Hund", "Buch", "Auto", "Schlüssel", "Apfel", "Tasche", "Telefon", "Bild"}},
    {"kaufen", "buy", "buys", "bought", "bought", {"Buch", "Auto", "Haus", "Tisch", "Stuhl", "Apfel", "Tasche", "Telefon", "Bild"}},
    {"brauchen", "need", "needs", "needed", "needed", {"Buch", "Auto", "Schlüssel", "Tasche", "Telefon", "Tisch", "Stuhl"}},
    {"nehmen", "take", "takes", "took", "taken", {"Buch", "Schlüssel", "Tasche", "Apfel", "Telefon", "Bild"}},
    {"hören", "hear", "hears", "heard", "heard", {"Mann", "Frau", "Kind", "Hund", "Zug"}},
    {"bringen", "bring", "brings", "brought", "brought", {"Buch", "Schlüssel", "Tasche", "Apfel", "Telefon", "Bild"}}
};
const QVector<Subject> subjects = {
    {"ich", "I", "1psing", false}, {"wir", "we", "1ppl", false},
    {"er", "he", "3psing", true}, {"sie", "she", "3psing", true}
};
const QStringList adjectivesToUse = {QString(), QStringLiteral("klein"),
    QStringLiteral("alt"), QStringLiteral("neu")};
const QStringList tenses = {QStringLiteral("present"), QStringLiteral("simple-past"),
    QStringLiteral("perfect"), QStringLiteral("future")};

QString storedTense(const QString &focus)
{
    if (focus == QLatin1String("simple-past")) return QStringLiteral("simple_past");
    if (focus == QLatin1String("perfect")) return QStringLiteral("pres_perf");
    return focus;
}

QString englishVerb(const Frame &frame, const Subject &subject, const QString &focus)
{
    if (focus == QLatin1String("present"))
        return QString::fromUtf8(subject.thirdSingular ? frame.englishThird : frame.englishBase);
    if (focus == QLatin1String("simple-past")) return QString::fromUtf8(frame.englishPast);
    if (focus == QLatin1String("perfect"))
        return QStringLiteral("%1 %2").arg(subject.thirdSingular ? QStringLiteral("has")
            : QStringLiteral("have"), QString::fromUtf8(frame.englishParticiple));
    return QStringLiteral("will %1").arg(QString::fromUtf8(frame.englishBase));
}

QString timeWord(const QString &focus, bool german)
{
    if (focus == QLatin1String("simple-past")) return german ? QStringLiteral("gestern") : QStringLiteral("yesterday");
    if (focus == QLatin1String("future")) return german ? QStringLiteral("morgen") : QStringLiteral("tomorrow");
    return german ? QStringLiteral("heute") : QStringLiteral("today");
}

template <typename T> void shuffle(QVector<T> &items)
{
    for (int i = items.size() - 1; i > 0; --i)
        items.swapItemsAt(i, QRandomGenerator::global()->bounded(i + 1));
}

QVector<GermanSentenceCard> poolForTense(const VerbCatalog &verbs,
    const AdjectiveCatalog &adjectives, const QString &focus)
{
    QVector<GermanSentenceCard> pool;
    const QString stored = storedTense(focus);
    for (const Frame &frame : frames) {
        const QString verb = QString::fromUtf8(frame.verb);
        for (const Subject &subject : subjects) {
            const QString germanSubject = QString::fromUtf8(subject.german);
            const QString englishSubject = QString::fromUtf8(subject.english);
            const QString form = verbs.forms.value(QStringLiteral("Verbs-%1-%2")
                .arg(stored, QString::fromUtf8(subject.formKey))).value(verb);
            const QString finite = form.section(QLatin1Char(' '), 0, 0);
            const QString tail = form.section(QLatin1Char(' '), 1);
            const QString englishPredicate = englishVerb(frame, subject, focus);
            for (const QString &noun : frame.objects) {
                const QString declined = adjectives.nouns.form(noun, QStringLiteral("accusative"));
                const QString article = declined.section(QLatin1Char(' '), 0, 0);
                const QString nounForm = declined.section(QLatin1Char(' '), 1);
                for (const QString &adjective : adjectivesToUse) {
                    QString germanObject = declined;
                    QString englishObject = QStringLiteral("the %1").arg(adjectives.nouns.english.value(noun));
                    if (!adjective.isEmpty()) {
                        const QString ending = adjectives.form(adjective, QStringLiteral("definite"),
                            QStringLiteral("accusative"), adjectives.nouns.gender.value(noun));
                        germanObject = QStringLiteral("%1 %2 %3").arg(article, ending, nounForm);
                        englishObject = QStringLiteral("the %1 %2")
                            .arg(adjectives.english.value(adjective), adjectives.nouns.english.value(noun));
                    }
                    for (int pattern = 0; pattern < 3; ++pattern) {
                        const bool timeFirst = pattern == 1;
                        const bool timeLast = pattern == 2;
                        const QString englishTime = timeWord(focus, false);
                        const QString germanTime = timeWord(focus, true);
                        const QString englishCore = QStringLiteral("%1 %2 %3")
                            .arg(timeFirst && englishSubject != QLatin1String("I")
                                     ? englishSubject.toLower() : englishSubject,
                                 englishPredicate, englishObject);
                        const QString germanCore = QStringLiteral("%1 %2 %3")
                            .arg(germanSubject, finite, germanObject);
                        QString english = timeFirst
                            ? QStringLiteral("%1 %2").arg(englishTime.left(1).toUpper() + englishTime.mid(1), englishCore)
                            : englishCore;
                        if (!timeFirst)
                            english = english.left(1).toUpper() + english.mid(1);
                        QString german = timeFirst
                            ? QStringLiteral("%1 %2 %3 %4").arg(germanTime.left(1).toUpper() + germanTime.mid(1),
                                                               finite, germanSubject, germanObject)
                            : germanCore.left(1).toUpper() + germanCore.mid(1);
                        if (timeLast) {
                            english += QLatin1Char(' ') + englishTime;
                            german += QLatin1Char(' ') + germanTime;
                        }
                        if (!tail.isEmpty()) german += QLatin1Char(' ') + tail;
                        english += QLatin1Char('.');
                        german += QLatin1Char('.');
                        pool.append({focus, {}, english, {german}});
                    }
                }
            }
        }
    }
    shuffle(pool);
    return pool;
}
} // namespace

bool generateGermanMainClauseDecks(const VerbCatalog &verbs, const AdjectiveCatalog &adjectives,
                                  QHash<QString, QVector<GermanSentenceCard>> &decks,
                                  QString &error)
{
    for (const Frame &frame : frames) {
        const QString verb = QString::fromUtf8(frame.verb);
        if (!verbs.verbs.contains(verb)) {
            error = QStringLiteral("Missing German sentence verb: %1").arg(verb); return false;
        }
        for (const QString &noun : frame.objects)
            if (!adjectives.nouns.nouns.contains(noun) ||
                adjectives.nouns.form(noun, QStringLiteral("accusative")).isEmpty() ||
                adjectives.nouns.english.value(noun).isEmpty()) {
                error = QStringLiteral("Missing German sentence noun: %1").arg(noun); return false;
            }
        for (const QString &tense : tenses)
            for (const Subject &subject : subjects)
                if (verbs.forms.value(QStringLiteral("Verbs-%1-%2")
                    .arg(storedTense(tense), QString::fromUtf8(subject.formKey))).value(verb).isEmpty()) {
                    error = QStringLiteral("Missing German sentence verb form: %1, %2")
                                .arg(verb, tense); return false;
                }
    }
    for (const QString &adjective : adjectivesToUse)
        if (!adjective.isEmpty() && (!adjectives.adjectives.contains(adjective) ||
            adjectives.english.value(adjective).isEmpty())) {
            error = QStringLiteral("Missing German sentence adjective: %1").arg(adjective);
            return false;
        }
    QHash<QString, QVector<GermanSentenceCard>> result;
    QVector<QVector<GermanSentenceCard>> pools;
    for (const QString &tense : tenses) {
        auto pool = poolForTense(verbs, adjectives, tense);
        if (pool.size() < 100) {
            error = QStringLiteral("Too few main-clause combinations for %1.").arg(tense);
            return false;
        }
        result.insert(tense, pool.mid(0, 100));
        pools.append(std::move(pool));
    }
    QVector<GermanSentenceCard> mixed;
    for (int i = 0; i < pools.size(); ++i)
        mixed += pools.at(i).mid(0, 25);
    shuffle(mixed);
    result.insert(QStringLiteral("main"), mixed);
    decks = result;
    error.clear();
    return true;
}

#include "verbdata.h"
#include "vocabstore.h"

#include <QJsonArray>

QStringList VerbCatalog::subjectsForTense(const QString &tense) const
{
    return tenseSubjects.value(tense, subjects);
}

bool loadVerbCatalog(const QString &language, VerbCatalog &catalog, QString &error)
{
    QJsonObject pack;
    if (!VocabularyStore::definition(language, pack, error)) return false;
    const QJsonObject formSet = pack.value(QStringLiteral("form_sets")).toObject()
                                   .value(QStringLiteral("verb")).toObject();
    VerbCatalog loaded;
    loaded.language = language;
    for (const QJsonValue &groupValue : formSet.value(QStringLiteral("groups")).toArray()) {
        const QJsonObject group = groupValue.toObject();
        for (const QJsonValue &tenseValue : group.value(QStringLiteral("tense")).toArray()) {
            const QString tense = tenseValue.toString();
            if (!loaded.tenses.contains(tense)) loaded.tenses.append(tense);
            for (const QJsonValue &subjectValue : group.value(QStringLiteral("subject")).toArray()) {
                const QString subject = subjectValue.toString();
                if (!loaded.tenseSubjects[tense].contains(subject))
                    loaded.tenseSubjects[tense].append(subject);
                if (!loaded.subjects.contains(subject)) loaded.subjects.append(subject);
            }
        }
    }
    QVector<VocabEntry> words;
    if (!VocabularyStore::load(language, QStringLiteral("verb"), words, error)) return false;
    if (words.isEmpty() || loaded.tenses.isEmpty()) {
        error = QStringLiteral("The %1 verb catalog or form slots are empty.").arg(language);
        return false;
    }
    for (const VocabEntry &word : words) {
        if (word.english.isEmpty()) {
            error = QStringLiteral("Missing English meaning for %1.").arg(word.key);
            return false;
        }
        loaded.verbs.append(word.key);
        loaded.english.insert(word.key, word.english);
        loaded.forms[QStringLiteral("Verbs-en-inf")].insert(word.key, word.english);
        const QString englishPast = word.features.value(QStringLiteral("english_simple_past")).toString();
        if (!englishPast.isEmpty())
            loaded.forms[QStringLiteral("Verbs-en-simple-past")].insert(word.key, englishPast);
        for (const QString &tense : loaded.tenses)
            for (const QString &subject : loaded.subjectsForTense(tense)) {
                const QString slot = QStringLiteral("verb.%1.%2").arg(tense, subject);
                const QStringList answers = word.forms.value(slot);
                if (answers.isEmpty() || answers.first().isEmpty()) {
                    error = QStringLiteral("Missing %1 for %2 in the vocabulary database.")
                                .arg(slot, word.key);
                    return false;
                }
                loaded.forms[QStringLiteral("Verbs-%1-%2").arg(tense, subject)]
                    .insert(word.key, answers.first());
            }
    }
    catalog = loaded;
    error.clear();
    return true;
}

QString tenseName(const QString &language, const QString &tense)
{
    if (language == QLatin1String("German")) {
        if (tense == QLatin1String("present")) return QStringLiteral("Present (Präsens)");
        if (tense == QLatin1String("simple_past")) return QStringLiteral("Simple past (Präteritum)");
        if (tense == QLatin1String("pres_perf")) return QStringLiteral("Perfect (Perfekt)");
        if (tense == QLatin1String("future")) return QStringLiteral("Future I (Futur I)");
    }
    if (language == QLatin1String("Russian")) {
        if (tense == QLatin1String("present")) return QStringLiteral("Present");
        if (tense == QLatin1String("past")) return QStringLiteral("Past");
        if (tense == QLatin1String("future")) return QStringLiteral("Future (imperfective)");
    }
    if (language == QLatin1String("Polish")) {
        if (tense == QLatin1String("present")) return QStringLiteral("Present (teraźniejszy)");
        if (tense == QLatin1String("past")) return QStringLiteral("Past (przeszły)");
        if (tense == QLatin1String("future")) return QStringLiteral("Future (przyszły)");
    }
    if (tense == QLatin1String("present")) return QStringLiteral("Present");
    if (tense == QLatin1String("present_cont")) return QStringLiteral("Present progressive");
    if (tense == QLatin1String("simple_past")) return QStringLiteral("Preterite");
    if (tense == QLatin1String("imperfect_past")) return QStringLiteral("Imperfect");
    if (tense == QLatin1String("present_perf")) return QStringLiteral("Present perfect");
    if (tense == QLatin1String("pluperfect")) return QStringLiteral("Past perfect");
    if (tense == QLatin1String("future")) return QStringLiteral("Future");
    if (tense == QLatin1String("future_perf")) return QStringLiteral("Future perfect");
    if (tense == QLatin1String("conditional")) return QStringLiteral("Conditional");
    if (tense == QLatin1String("conditional_perf")) return QStringLiteral("Conditional perfect");
    QString label = tense;
    return label.replace(QLatin1Char('_'), QLatin1Char(' '));
}

QString subjectName(const QString &language, const QString &subject)
{
    if (language == QLatin1String("German")) {
        if (subject == QLatin1String("1psing")) return QStringLiteral("ich");
        if (subject == QLatin1String("1ppl")) return QStringLiteral("wir");
        if (subject == QLatin1String("2pfam")) return QStringLiteral("du");
        if (subject == QLatin1String("2pfampl")) return QStringLiteral("ihr");
        if (subject == QLatin1String("2ppol")) return QStringLiteral("Sie (formal singular)");
        if (subject == QLatin1String("2ppolpl")) return QStringLiteral("Sie (formal plural)");
        if (subject == QLatin1String("3psing")) return QStringLiteral("er / sie / es");
        if (subject == QLatin1String("3ppl")) return QStringLiteral("sie (plural)");
        return subject;
    }
    if (language == QLatin1String("Russian")) {
        if (subject == QLatin1String("1psing")) return QStringLiteral("я");
        if (subject == QLatin1String("2psing")) return QStringLiteral("ты");
        if (subject == QLatin1String("3psing")) return QStringLiteral("он / она / оно");
        if (subject == QLatin1String("1psing_m")) return QStringLiteral("я (male speaker)");
        if (subject == QLatin1String("1psing_f")) return QStringLiteral("я (female speaker)");
        if (subject == QLatin1String("2psing_m")) return QStringLiteral("ты (male listener)");
        if (subject == QLatin1String("2psing_f")) return QStringLiteral("ты (female listener)");
        if (subject == QLatin1String("3psing_m")) return QStringLiteral("он");
        if (subject == QLatin1String("3psing_f")) return QStringLiteral("она");
        if (subject == QLatin1String("3psing_n")) return QStringLiteral("оно");
        if (subject == QLatin1String("1ppl")) return QStringLiteral("мы");
        if (subject == QLatin1String("2ppl")) return QStringLiteral("вы");
        if (subject == QLatin1String("3ppl")) return QStringLiteral("они");
        return subject;
    }
    if (language == QLatin1String("Polish")) {
        if (subject == QLatin1String("1psing")) return QStringLiteral("ja");
        if (subject == QLatin1String("2psing")) return QStringLiteral("ty");
        if (subject == QLatin1String("3psing")) return QStringLiteral("on / ona / ono");
        if (subject == QLatin1String("1ppl")) return QStringLiteral("my");
        if (subject == QLatin1String("2ppl")) return QStringLiteral("wy");
        if (subject == QLatin1String("3ppl")) return QStringLiteral("oni / one");
        if (subject == QLatin1String("1psing_m")) return QStringLiteral("ja (male speaker)");
        if (subject == QLatin1String("1psing_f")) return QStringLiteral("ja (female speaker)");
        if (subject == QLatin1String("2psing_m")) return QStringLiteral("ty (male listener)");
        if (subject == QLatin1String("2psing_f")) return QStringLiteral("ty (female listener)");
        if (subject == QLatin1String("3psing_m")) return QStringLiteral("on");
        if (subject == QLatin1String("3psing_f")) return QStringLiteral("ona");
        if (subject == QLatin1String("3psing_n")) return QStringLiteral("ono");
        if (subject == QLatin1String("1ppl_mp")) return QStringLiteral("my (masculine-personal)");
        if (subject == QLatin1String("1ppl_np")) return QStringLiteral("my (non-masculine-personal)");
        if (subject == QLatin1String("2ppl_mp")) return QStringLiteral("wy (masculine-personal)");
        if (subject == QLatin1String("2ppl_np")) return QStringLiteral("wy (non-masculine-personal)");
        if (subject == QLatin1String("3ppl_mp")) return QStringLiteral("oni");
        if (subject == QLatin1String("3ppl_np")) return QStringLiteral("one");
        return subject;
    }
    if (subject == QLatin1String("1psing")) return QStringLiteral("yo");
    if (subject == QLatin1String("1ppl")) return QStringLiteral("nosotros / nosotras");
    if (subject == QLatin1String("2pfam")) return QStringLiteral("tú");
    if (subject == QLatin1String("2ppol")) return QStringLiteral("usted");
    if (subject == QLatin1String("2ppl")) return QStringLiteral("ustedes");
    if (subject == QLatin1String("3psing")) return QStringLiteral("él / ella");
    if (subject == QLatin1String("3ppl")) return QStringLiteral("ellos / ellas");
    return subject;
}

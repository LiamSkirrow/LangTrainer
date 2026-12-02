#include "verbdata.h"
#include "customvocab.h"

#include <QFile>
#include <QSet>

namespace {

int indentation(const QString &line)
{
    int spaces = 0;
    while (spaces < line.size() && line.at(spaces) == QLatin1Char(' '))
        ++spaces;
    return spaces;
}

QString unquote(QString value)
{
    value = value.trimmed();
    if (value.size() >= 2 &&
        ((value.startsWith(QLatin1Char('"')) && value.endsWith(QLatin1Char('"'))) ||
         (value.startsWith(QLatin1Char('\'')) && value.endsWith(QLatin1Char('\''))))) {
        value = value.mid(1, value.size() - 2);
    }
    return value;
}

QStringList inlineList(const QString &value)
{
    const int first = value.indexOf(QLatin1Char('['));
    const int last = value.indexOf(QLatin1Char(']'));
    if (first < 0 || last <= first)
        return {};

    QStringList result;
    const QStringList parts = value.mid(first + 1, last - first - 1)
                                  .split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (const QString &part : parts)
        result.append(unquote(part));
    return result;
}

bool readResource(const QString &path, QStringList &lines, QString &error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        error = QStringLiteral("Could not open %1. Rebuild the project to include the YAML files.").arg(path);
        return false;
    }
    lines = QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'));
    return true;
}

} // namespace

QStringList VerbCatalog::subjectsForTense(const QString &tense) const
{
    return tenseSubjects.value(tense, subjects);
}

bool loadVerbCatalog(const QString &language, VerbCatalog &catalog, QString &error)
{
    QStringList lines;
    if (!readResource(QStringLiteral(":/data/language.yaml"), lines, error))
        return false;

    VerbCatalog loaded;
    loaded.language = language;
    bool inLanguage = false;
    QString field;
    for (const QString &line : lines) {
        const QString content = line.trimmed();
        if (content.isEmpty() || content.startsWith(QLatin1Char('#')))
            continue;

        const int depth = indentation(line);
        if (depth == 2 && content.endsWith(QLatin1Char(':'))) {
            inLanguage = content == language + QLatin1Char(':');
            field.clear();
            continue;
        }
        if (!inLanguage)
            continue;
        if (depth == 4 && content.endsWith(QLatin1Char(':'))) {
            field = content.left(content.size() - 1);
            continue;
        }
        if (depth != 6)
            continue;

        if (field == QLatin1String("Verbs") && content.startsWith(QLatin1String("- "))) {
            loaded.verbs.append(unquote(content.mid(2)));
            continue;
        }
        if (!field.startsWith(QLatin1String("Verbs-")))
            continue;
        const int separator = content.indexOf(QLatin1Char(':'));
        if (separator <= 0)
            continue;
        const QString verb = content.left(separator).trimmed();
        loaded.forms[field].insert(verb, unquote(content.mid(separator + 1)));
    }

    if (!readResource(QStringLiteral(":/data/spec.yaml"), lines, error))
        return false;
    inLanguage = false;
    for (const QString &line : lines) {
        const QString content = line.trimmed();
        if (content.isEmpty() || content.startsWith(QLatin1Char('#')))
            continue;
        const int depth = indentation(line);
        if (depth == 2 && content.endsWith(QLatin1Char(':'))) {
            inLanguage = content == language + QLatin1Char(':');
            continue;
        }
        if (!inLanguage || depth != 4)
            continue;
        const int separator = content.indexOf(QLatin1Char(':'));
        if (separator <= 0)
            continue;
        const QString key = content.left(separator);
        if (key == QLatin1String("tenses"))
            loaded.tenses = inlineList(content.mid(separator + 1));
        else if (key == QLatin1String("verbConjugations"))
            loaded.subjects = inlineList(content.mid(separator + 1));
        else if (key.startsWith(QLatin1String("tenseSubjects-")))
            loaded.tenseSubjects.insert(key.mid(14), inlineList(content.mid(separator + 1)));
    }

    if (loaded.verbs.isEmpty() || loaded.tenses.isEmpty() || loaded.subjects.isEmpty()) {
        error = QStringLiteral("The %1 verb list or practice spec is empty.").arg(language);
        return false;
    }

    QSet<QString> seen;
    for (const QString &verb : loaded.verbs) {
        if (seen.contains(verb)) {
            error = QStringLiteral("Duplicate verb in language.yaml: %1").arg(verb);
            return false;
        }
        seen.insert(verb);
        const QString english = loaded.forms.value(QStringLiteral("Verbs-en-inf")).value(verb);
        if (english.isEmpty()) {
            error = QStringLiteral("Missing English meaning for %1.").arg(verb);
            return false;
        }
        loaded.english.insert(verb, english);
        for (const QString &tense : loaded.tenses) {
            for (const QString &subject : loaded.subjectsForTense(tense)) {
                const QString key = QStringLiteral("Verbs-%1-%2").arg(tense, subject);
                if (loaded.forms.value(key).value(verb).isEmpty()) {
                    error = QStringLiteral("Missing %1 for %2 in language.yaml.").arg(key, verb);
                    return false;
                }
            }
        }
    }

    catalog = loaded;
    error.clear();
    return CustomVocabulary::append(catalog, error);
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

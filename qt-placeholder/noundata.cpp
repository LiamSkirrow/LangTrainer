#include "noundata.h"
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
    for (const QString &part : value.mid(first + 1, last - first - 1)
                                   .split(QLatin1Char(','), Qt::SkipEmptyParts)) {
        result.append(unquote(part));
    }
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

QString NounCatalog::form(const QString &noun, const QString &caseKey,
                          const QString &number) const
{
    return forms.value(number + QLatin1Char('-') + caseKey).value(noun);
}

bool loadNounCatalog(const QString &language, NounCatalog &catalog, QString &error)
{
    QStringList lines;
    if (!readResource(QStringLiteral(":/data/language.yaml"), lines, error))
        return false;

    NounCatalog loaded;
    loaded.language = language;
    loaded.numbers = language == QLatin1String("German") || language == QLatin1String("Polish")
                         ? QStringList{QStringLiteral("singular"), QStringLiteral("plural")}
                         : QStringList{QStringLiteral("singular")};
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

        if (content.startsWith(QLatin1String("- "))) {
            if (field == QLatin1String("Nouns"))
                loaded.nouns.append(unquote(content.mid(2)));
            else if (field == QLatin1String("Prepositions"))
                loaded.prepositions.append(unquote(content.mid(2)));
            continue;
        }
        const int separator = content.indexOf(QLatin1Char(':'));
        if (separator <= 0)
            continue;
        const QString key = content.left(separator).trimmed();
        const QString value = unquote(content.mid(separator + 1));
        if (field == QLatin1String("Nouns-en"))
            loaded.english.insert(key, value);
        else if (field == QLatin1String("Nouns-gender"))
            loaded.gender.insert(key, value);
        else if (field == QLatin1String("Nouns-class"))
            loaded.nounClass.insert(key, value);
        else if (field.startsWith(QLatin1String("Nouns-singular-")) ||
                 field.startsWith(QLatin1String("Nouns-plural-")))
            loaded.forms[field.mid(6)].insert(key, value);
        else if (field == (language == QLatin1String("German")
                              ? QLatin1String("Prepositions-de")
                              : language == QLatin1String("Polish")
                                    ? QLatin1String("Prepositions-pl")
                                    : QLatin1String("Prepositions-ru")))
            loaded.prepositionSpelling.insert(key, value);
        else if (field == QLatin1String("Prepositions-en"))
            loaded.prepositionEnglish.insert(key, value);
        else if (field == QLatin1String("Prepositions-case"))
            loaded.prepositionCase.insert(key, value);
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
        if (separator > 0 && content.left(separator) == QLatin1String("cases"))
            loaded.cases = inlineList(content.mid(separator + 1));
    }

    if (loaded.nouns.isEmpty() || loaded.cases.isEmpty() || loaded.prepositions.isEmpty()) {
        error = QStringLiteral("The %1 noun, case, or required preposition list is empty.").arg(language);
        return false;
    }
    QSet<QString> seen;
    for (const QString &noun : loaded.nouns) {
        if (seen.contains(noun)) {
            error = QStringLiteral("Duplicate %1 noun: %2.").arg(language, noun);
            return false;
        }
        seen.insert(noun);
        if (loaded.english.value(noun).isEmpty() || loaded.gender.value(noun).isEmpty()) {
            error = QStringLiteral("Missing English meaning or gender for %1 noun %2.")
                        .arg(language, noun);
            return false;
        }
        if (language == QLatin1String("Polish") &&
            !QStringList{QStringLiteral("m_personal"), QStringLiteral("m_animate"),
                         QStringLiteral("m_inanimate"), QStringLiteral("f"),
                         QStringLiteral("n")}.contains(loaded.nounClass.value(noun))) {
            error = QStringLiteral("Missing or invalid Polish noun class for %1.").arg(noun);
            return false;
        }
        for (const QString &number : loaded.numbers) {
            for (const QString &caseKey : loaded.cases) {
                if (loaded.form(noun, caseKey, number).isEmpty()) {
                    error = QStringLiteral("Missing Nouns-%1-%2 for %3.")
                                .arg(number, caseKey, noun);
                    return false;
                }
            }
        }
    }
    seen.clear();
    for (const QString &preposition : loaded.prepositions) {
        if (seen.contains(preposition)) {
            error = QStringLiteral("Duplicate %1 preposition: %2.").arg(language, preposition);
            return false;
        }
        seen.insert(preposition);
        const QString caseKey = loaded.prepositionCase.value(preposition);
        if (loaded.prepositionSpelling.value(preposition).isEmpty() ||
            loaded.prepositionEnglish.value(preposition).isEmpty() ||
            !loaded.cases.contains(caseKey) || caseKey == QLatin1String("nominative")) {
            error = QStringLiteral("Missing spelling, meaning, or valid governed case for %1.").arg(preposition);
            return false;
        }
    }
    catalog = loaded;
    error.clear();
    return CustomVocabulary::append(catalog, error);
}

bool loadRussianNounCatalog(NounCatalog &catalog, QString &error)
{
    return loadNounCatalog(QStringLiteral("Russian"), catalog, error);
}

QString caseName(const QString &caseKey)
{
    if (caseKey.isEmpty()) return {};
    return caseKey.left(1).toUpper() + caseKey.mid(1);
}

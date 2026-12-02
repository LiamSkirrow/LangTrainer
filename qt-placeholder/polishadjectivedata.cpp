#include "polishadjectivedata.h"
#include "customvocab.h"

#include <QFile>
#include <QSet>

namespace {
QString unquote(QString value)
{
    value = value.trimmed();
    if (value.size() >= 2 && value.startsWith(QLatin1Char('"')) &&
        value.endsWith(QLatin1Char('"')))
        value = value.mid(1, value.size() - 2);
    return value;
}

QString formKey(const QString &number, const QString &caseKey, const QString &nounClass)
{
    QString type = nounClass;
    if (number == QLatin1String("plural"))
        type = nounClass == QLatin1String("m_personal") ? QStringLiteral("m_personal")
                                                       : QStringLiteral("other");
    else if (nounClass == QLatin1String("m_personal"))
        type = QStringLiteral("m_animate");
    return number + QLatin1Char('-') + caseKey + QLatin1Char('-') + type;
}
}

QString PolishAdjectiveCatalog::form(const QString &adjective, const QString &noun,
                                     const QString &caseKey, const QString &number) const
{
    return forms.value(formKey(number, caseKey, nouns.nounClass.value(noun))).value(adjective);
}

bool loadPolishAdjectiveCatalog(PolishAdjectiveCatalog &catalog, QString &error)
{
    PolishAdjectiveCatalog loaded;
    if (!loadNounCatalog(QStringLiteral("Polish"), loaded.nouns, error))
        return false;
    QFile file(QStringLiteral(":/data/language.yaml"));
    if (!file.open(QIODevice::ReadOnly)) {
        error = QStringLiteral("Could not open bundled language.yaml.");
        return false;
    }
    bool inPolish = false;
    QString field;
    for (const QString &line : QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'))) {
        const QString content = line.trimmed();
        if (content.isEmpty() || content.startsWith(QLatin1Char('#')))
            continue;
        int depth = 0;
        while (depth < line.size() && line.at(depth) == QLatin1Char(' ')) ++depth;
        if (depth == 2 && content.endsWith(QLatin1Char(':'))) {
            inPolish = content == QLatin1String("Polish:");
            field.clear();
            continue;
        }
        if (!inPolish) continue;
        if (depth == 4 && content.endsWith(QLatin1Char(':'))) {
            field = content.chopped(1);
            continue;
        }
        if (depth != 6) continue;
        if (field == QLatin1String("Adjectives") && content.startsWith(QLatin1String("- "))) {
            loaded.adjectives.append(unquote(content.mid(2)));
            continue;
        }
        const int separator = content.indexOf(QLatin1Char(':'));
        if (separator <= 0) continue;
        const QString key = content.left(separator).trimmed();
        const QString value = unquote(content.mid(separator + 1));
        if (field == QLatin1String("Adjectives-en"))
            loaded.english.insert(key, value);
        else if (field.startsWith(QLatin1String("Adjectives-")))
            loaded.forms[field.mid(11)].insert(key, value);
    }
    if (loaded.adjectives.isEmpty()) {
        error = QStringLiteral("The Polish adjective list is empty.");
        return false;
    }
    QSet<QString> seen;
    for (const QString &adjective : loaded.adjectives) {
        if (seen.contains(adjective) || loaded.english.value(adjective).isEmpty()) {
            error = QStringLiteral("Duplicate or incomplete Polish adjective: %1.").arg(adjective);
            return false;
        }
        seen.insert(adjective);
        for (const QString &noun : loaded.nouns.nouns)
            for (const QString &number : loaded.nouns.numbers)
                for (const QString &caseKey : loaded.nouns.cases)
                    if (loaded.form(adjective, noun, caseKey, number).isEmpty()) {
                        error = QStringLiteral("Missing Polish adjective form: %1, %2, %3, %4.")
                                    .arg(adjective, noun, number, caseKey);
                        return false;
                    }
    }
    catalog = loaded;
    error.clear();
    return CustomVocabulary::append(catalog, error);
}

QString polishNounClassName(const QString &nounClass)
{
    if (nounClass == QLatin1String("m_personal")) return QStringLiteral("Masculine personal");
    if (nounClass == QLatin1String("m_animate")) return QStringLiteral("Masculine animate");
    if (nounClass == QLatin1String("m_inanimate")) return QStringLiteral("Masculine inanimate");
    if (nounClass == QLatin1String("f")) return QStringLiteral("Feminine");
    if (nounClass == QLatin1String("n")) return QStringLiteral("Neuter");
    return nounClass;
}

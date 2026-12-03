#include "polishadjectivedata.h"
#include "vocabstore.h"

namespace {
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
    QVector<VocabEntry> words;
    if (!VocabularyStore::load(QStringLiteral("Polish"), QStringLiteral("adjective"), words, error))
        return false;
    if (words.isEmpty()) {
        error = QStringLiteral("The Polish adjective list is empty.");
        return false;
    }
    for (const VocabEntry &word : words) {
        if (word.english.isEmpty()) {
            error = QStringLiteral("Missing meaning for Polish adjective %1.").arg(word.key);
            return false;
        }
        loaded.adjectives.append(word.key);
        loaded.english.insert(word.key, word.english);
        for (auto it = word.forms.cbegin(); it != word.forms.cend(); ++it) {
            if (!it.key().startsWith(QLatin1String("adjective.")) || it.value().isEmpty())
                continue;
            const QString legacyKey = it.key().mid(10).replace(QLatin1Char('.'), QLatin1Char('-'));
            loaded.forms[legacyKey].insert(word.key, it.value().first());
        }
        for (const QString &noun : loaded.nouns.nouns)
            for (const QString &number : loaded.nouns.numbers)
                for (const QString &caseKey : loaded.nouns.cases)
                    if (loaded.form(word.key, noun, caseKey, number).isEmpty()) {
                        error = QStringLiteral("Missing Polish adjective form: %1, %2, %3, %4.")
                                    .arg(word.key, noun, number, caseKey);
                        return false;
                    }
    }
    catalog = loaded;
    error.clear();
    return true;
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

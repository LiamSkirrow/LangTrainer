#include "customvocab.h"

#include "adjectivedata.h"
#include "noundata.h"
#include "polishadjectivedata.h"
#include "pronoundata.h"
#include "verbdata.h"
#include "vocabstore.h"

#include <QJsonObject>
#include <QSet>

bool CustomVocabulary::save(const CustomWord &word, QString &error)
{
    error.clear();
    if (word.language.trimmed().isEmpty() || word.part.trimmed().isEmpty() ||
        word.lemma.trimmed().isEmpty() || word.english.trimmed().isEmpty() ||
        word.forms.isEmpty()) {
        error = QStringLiteral("The word, translation, and all required forms must be filled in.");
        return false;
    }
    for (auto it = word.forms.cbegin(); it != word.forms.cend(); ++it) {
        if (it.key().isEmpty() || it.value().trimmed().isEmpty()) {
            error = QStringLiteral("Every form needs an answer.");
            return false;
        }
    }
    QSet<QString> required;
    bool duplicate = false;
    if (word.part == QLatin1String("verb")) {
        VerbCatalog catalog;
        if (!loadVerbCatalog(word.language, catalog, error)) return false;
        duplicate = catalog.verbs.contains(word.lemma);
        for (const QString &tense : catalog.tenses)
            for (const QString &subject : catalog.subjectsForTense(tense))
                required.insert(QStringLiteral("Verbs-%1-%2").arg(tense, subject));
    } else if (word.part == QLatin1String("noun")) {
        NounCatalog catalog;
        if (!loadNounCatalog(word.language, catalog, error)) return false;
        duplicate = catalog.nouns.contains(word.lemma);
        for (const QString &number : catalog.numbers)
            for (const QString &caseKey : catalog.cases)
                required.insert(number + QLatin1Char('-') + caseKey);
        const QString gender = word.detail.section(QLatin1Char('|'), 0, 0);
        if (!QStringList{QStringLiteral("m"), QStringLiteral("f"), QStringLiteral("n")}.contains(gender) ||
            (word.language == QLatin1String("Polish") &&
             !QStringList{QStringLiteral("m_personal"), QStringLiteral("m_animate"),
                          QStringLiteral("m_inanimate"), QStringLiteral("f"),
                          QStringLiteral("n")}.contains(word.detail.section(QLatin1Char('|'), 1, 1)))) {
            error = QStringLiteral("Choose a valid noun gender and class.");
            return false;
        }
    } else if (word.part == QLatin1String("pronoun") &&
               word.language == QLatin1String("German")) {
        PronounCatalog catalog;
        if (!loadGermanPronounCatalog(catalog, error)) return false;
        duplicate = catalog.pronouns.contains(word.lemma) ||
                    catalog.lemma.values().contains(word.lemma);
        if (word.detail == QLatin1String("personal")) {
            for (const QString &caseKey : catalog.cases)
                required.insert(QStringLiteral("personal-%1").arg(caseKey));
        } else if (word.detail == QLatin1String("possessive")) {
            for (const QString &use : {QStringLiteral("before"), QStringLiteral("alone")})
                for (const QString &referent : {QStringLiteral("m"), QStringLiteral("f"),
                                                QStringLiteral("n"), QStringLiteral("pl")})
                    for (const QString &caseKey : catalog.cases)
                        required.insert(QStringLiteral("%1-%2-%3").arg(use, referent, caseKey));
        }
    } else if (word.part == QLatin1String("adjective") &&
               word.language == QLatin1String("German")) {
        AdjectiveCatalog catalog;
        if (!loadGermanAdjectiveCatalog(catalog, error)) return false;
        duplicate = catalog.adjectives.contains(word.lemma);
        if (word.detail.isEmpty()) {
            error = QStringLiteral("Enter the German adjective stem.");
            return false;
        }
        for (const QString &pattern : adjectivePatterns())
            for (const QString &caseKey : catalog.nouns.cases)
                for (const QString &referent : adjectiveReferents())
                    required.insert(pattern + QLatin1Char('-') + caseKey + QLatin1Char('-') + referent);
    } else if (word.part == QLatin1String("adjective") &&
               word.language == QLatin1String("Polish")) {
        PolishAdjectiveCatalog catalog;
        if (!loadPolishAdjectiveCatalog(catalog, error)) return false;
        duplicate = catalog.adjectives.contains(word.lemma);
        for (auto it = catalog.forms.cbegin(); it != catalog.forms.cend(); ++it)
            required.insert(it.key());
    } else {
        error = QStringLiteral("This language and word type is not supported.");
        return false;
    }
    if (duplicate) {
        error = QStringLiteral("This dictionary form is already in the vocabulary.");
        return false;
    }
    QSet<QString> supplied;
    for (auto it = word.forms.cbegin(); it != word.forms.cend(); ++it) supplied.insert(it.key());
    if (required.isEmpty() || supplied != required) {
        error = QStringLiteral("The word needs exactly the complete set of required forms.");
        return false;
    }
    QJsonObject features;
    if (word.part == QLatin1String("noun")) {
        features.insert(QStringLiteral("gender"), word.detail.section(QLatin1Char('|'), 0, 0));
        if (word.language == QLatin1String("Polish"))
            features.insert(QStringLiteral("noun_class"), word.detail.section(QLatin1Char('|'), 1, 1));
    } else if (word.part == QLatin1String("pronoun")) {
        features.insert(QStringLiteral("kind"), word.detail);
    } else if (word.part == QLatin1String("adjective") &&
               word.language == QLatin1String("German")) {
        features.insert(QStringLiteral("stem"), word.detail);
    }
    QHash<QString, QStringList> forms;
    for (auto it = word.forms.cbegin(); it != word.forms.cend(); ++it) {
        const QString slot = VocabularyStore::slotForLegacyForm(
            word.language, word.part, it.key());
        if (slot.isEmpty()) {
            error = QStringLiteral("Unsupported form key: %1").arg(it.key());
            return false;
        }
        forms[slot].append(it.value().trimmed());
    }
    return VocabularyStore::saveUser(word.language, word.part, word.lemma.trimmed(),
        word.lemma.trimmed(), word.english.trimmed(), features, forms, error);
}

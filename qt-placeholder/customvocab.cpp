#include "customvocab.h"

#include "vocabstore.h"
#include "wordentry.h"

#include <QSet>

bool CustomVocabulary::save(const CustomWord &word, QString &error)
{
    error.clear();
    if (word.language.trimmed().isEmpty() || word.part.trimmed().isEmpty() ||
        word.lemma.trimmed().isEmpty() || word.english.trimmed().isEmpty()) {
        error = QStringLiteral("Enter the dictionary form and English meaning.");
        return false;
    }
    QJsonObject pack;
    if (!VocabularyStore::definition(word.language, pack, error)) return false;
    const QVector<EntryFormSlot> required = WordEntry::requiredSlots(pack, word.part, word.features, error);
    if (!error.isEmpty()) return false;
    QSet<QString> expected, supplied;
    for (const EntryFormSlot &slot : required) expected.insert(slot.id);
    for (auto it = word.forms.cbegin(); it != word.forms.cend(); ++it) {
        supplied.insert(it.key());
        if (it.value().isEmpty()) {
            error = QStringLiteral("Every required form needs an answer."); return false;
        }
        for (const QString &answer : it.value())
            if (answer.trimmed().isEmpty()) {
                error = QStringLiteral("Every required form needs an answer."); return false;
            }
    }
    if (expected != supplied) {
        error = QStringLiteral("The word needs exactly the complete set of required forms.");
        return false;
    }
    QVector<VocabEntry> existing;
    if (!VocabularyStore::load(word.language, word.part, existing, error)) return false;
    for (const VocabEntry &entry : existing)
        if (entry.key == word.lemma || entry.lemma == word.lemma) {
            error = QStringLiteral("This dictionary form is already in the vocabulary.");
            return false;
        }
    return VocabularyStore::saveUser(word.language, word.part, word.lemma.trimmed(),
        word.lemma.trimmed(), word.english.trimmed(), word.features, word.forms, error);
}

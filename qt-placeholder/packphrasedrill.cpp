#include "packphrasedrill.h"

#include <QJsonArray>
#include <QRandomGenerator>
#include <QSet>

namespace {
QStringList strings(const QJsonArray &values)
{
    QStringList result;
    for (const QJsonValue &value : values) result.append(value.toString());
    return result;
}

QString lookup(const QJsonObject &root, const QStringList &path)
{
    QJsonValue value(root);
    for (const QString &key : path) value = value.toObject().value(key);
    return value.toString();
}

const VocabEntry *find(const QVector<VocabEntry> &entries, const QString &key)
{
    for (const VocabEntry &entry : entries) if (entry.key == key) return &entry;
    return nullptr;
}

QString surfacePreposition(const QJsonObject &morphology, const QJsonObject &rules,
                           const QString &spelling, const QString &nextWord)
{
    const QJsonObject variants = morphology.value(
        rules.value(QStringLiteral("preposition_variants_lookup")).toString()).toObject();
    const QJsonObject variant = variants.value(spelling).toObject();
    if (!variant.isEmpty()) {
        const QJsonObject trigger = morphology.value(
            rules.value(QStringLiteral("variant_trigger_lookup")).toString()).toObject();
        const QString first = trigger.value(QStringLiteral("first_chars")).toString();
        const QString second = trigger.value(QStringLiteral("second_chars")).toString();
        bool longForm = nextWord.size() > 1 && first.contains(nextWord.at(0)) &&
                        second.contains(nextWord.at(1));
        for (const QString &prefix : strings(trigger.value(QStringLiteral("initial_strings")).toArray()))
            longForm |= nextWord.startsWith(prefix);
        return variant.value(longForm ? QStringLiteral("long") : QStringLiteral("short")).toString();
    }
    const QJsonObject surface = rules.value(QStringLiteral("surface_variants"))
                                    .toObject().value(spelling).toObject();
    for (const QString &prefix : strings(surface.value(QStringLiteral("prefixes")).toArray()))
        if (nextWord.startsWith(prefix)) return surface.value(QStringLiteral("long")).toString(spelling);
    return spelling;
}
}

bool loadPhraseSpec(const QString &languageId, const QString &modeId,
                    PhraseSpec &spec, QString &error)
{
    PhraseSpec loaded;
    for (const LanguagePack &pack : discoverLanguagePacks().packs)
        if (pack.id == languageId) { loaded.exercise.pack = pack; break; }
    if (loaded.exercise.pack.id.isEmpty()) {
        error = QStringLiteral("No valid pack for %1.").arg(languageId); return false;
    }
    for (const PackMode &mode : loaded.exercise.pack.modes)
        if (mode.id == modeId) { loaded.exercise.mode = mode; break; }
    if (loaded.exercise.mode.engine != QLatin1String("governed_phrase")) {
        error = QStringLiteral("No governed phrase mode %1.").arg(modeId); return false;
    }
    for (const QJsonValue &value : loaded.exercise.pack.definition.value(QStringLiteral("modes")).toArray())
        if (value.toObject().value(QStringLiteral("id")).toString() == modeId) {
            loaded.exercise.modeData = value.toObject(); break;
        }
    loaded.rules = loaded.exercise.modeData.value(QStringLiteral("phrase")).toObject();
    if (loaded.rules.isEmpty()) {
        error = QStringLiteral("Phrase mode %1 has no phrase rules.").arg(modeId); return false;
    }
    loaded.exercise.prompt = loaded.exercise.modeData.value(QStringLiteral("prompt")).toObject();
    loaded.exercise.answerPolicy = loaded.exercise.pack.definition.value(QStringLiteral("answer")).toObject();
    const QJsonObject answer = loaded.exercise.modeData.value(QStringLiteral("answer")).toObject();
    for (auto it = answer.begin(); it != answer.end(); ++it)
        loaded.exercise.answerPolicy.insert(it.key(), it.value());
    for (const QJsonValue &part : loaded.exercise.modeData.value(QStringLiteral("vocabulary")).toArray()) {
        QVector<VocabEntry> entries;
        if (!VocabularyStore::load(languageId, part.toString(), entries, error)) return false;
        if (entries.isEmpty()) {
            error = QStringLiteral("No %1 words in %2.").arg(part.toString(), languageId);
            return false;
        }
        loaded.vocabulary.insert(part.toString(), entries);
    }
    loaded.exercise.part = QStringLiteral("preposition");
    spec = loaded;
    return true;
}

QVector<ParadigmCard> buildPhraseDeck(const PhraseSpec &spec,
    const QHash<QString, QStringList> &selected, const QStringList &numbers,
    const QStringList &articleTypes, int requestedCards)
{
    QVector<ParadigmCard> result;
    QStringList prepositions = selected.value(QStringLiteral("preposition"));
    const QStringList nouns = selected.value(QStringLiteral("noun"));
    const QStringList adjectives = selected.value(QStringLiteral("adjective"));
    if (prepositions.isEmpty() || nouns.isEmpty() || numbers.isEmpty() ||
        (spec.vocabulary.contains(QStringLiteral("adjective")) && adjectives.isEmpty())) return result;
    for (int i = prepositions.size() - 1; i > 0; --i)
        prepositions.swapItemsAt(i, QRandomGenerator::global()->bounded(i + 1));
    const QJsonObject rules = spec.rules;
    const QJsonObject morphology = spec.exercise.pack.definition.value(QStringLiteral("morphology")).toObject();
    QSet<QString> seen;
    const int attempts = qMax(2000, requestedCards * 100);
    for (int i = 0; i < attempts && result.size() < requestedCards; ++i) {
        const VocabEntry *prep = find(spec.vocabulary.value(QStringLiteral("preposition")),
            prepositions.at(i % prepositions.size()));
        const VocabEntry *noun = find(spec.vocabulary.value(QStringLiteral("noun")),
            nouns.at(QRandomGenerator::global()->bounded(nouns.size())));
        const VocabEntry *adjective = adjectives.isEmpty() ? nullptr : find(
            spec.vocabulary.value(QStringLiteral("adjective")),
            adjectives.at(QRandomGenerator::global()->bounded(adjectives.size())));
        if (!prep || !noun || (!adjectives.isEmpty() && !adjective)) continue;
        const QString number = numbers.at(QRandomGenerator::global()->bounded(numbers.size()));
        const QString articleType = articleTypes.isEmpty() ? QString() :
            articleTypes.at(QRandomGenerator::global()->bounded(articleTypes.size()));
        bool skip = false;
        for (const QJsonValue &entry : rules.value(QStringLiteral("skip")).toArray()) {
            const QJsonObject condition = entry.toObject();
            bool matches = true;
            for (auto it = condition.begin(); it != condition.end(); ++it) {
                const QString actual = it.key() == QLatin1String("preposition") ? prep->key
                    : it.key() == QLatin1String("number") ? number
                    : it.key() == QLatin1String("article_type") ? articleType : QString();
                matches &= it.value().toString() == actual;
            }
            skip |= matches;
        }
        if (skip) continue;
        const QJsonArray allowed = rules.value(QStringLiteral("allowed_nouns")).toObject()
            .value(prep->key).toArray();
        if (rules.value(QStringLiteral("allowed_nouns")).toObject().contains(prep->key) &&
            !strings(allowed).contains(noun->key)) continue;
        const QString caseKey = prep->features.value(QStringLiteral("case")).toString();
        const QString nounSlot = QStringLiteral("noun.%1.%2").arg(number, caseKey);
        const QStringList nounForms = noun->forms.value(nounSlot);
        if (nounForms.isEmpty()) continue;
        QString nounForm = nounForms.first();
        if (rules.value(QStringLiteral("noun_form_layout")).toString() == QLatin1String("drop_first_word"))
            nounForm = nounForm.section(QLatin1Char(' '), 1);
        if (nounForm.isEmpty()) continue;
        QString pattern, referent, adjectiveForm;
        if (adjective) {
            const QString classFeature = rules.value(QStringLiteral("adjective_class_feature")).toString();
            referent = noun->features.value(classFeature).toString();
            const QString mapName = rules.value(QStringLiteral("adjective_class_map")).toString();
            if (!mapName.isEmpty())
                referent = lookup(morphology, {mapName, number, referent});
            else if (number == QLatin1String("plural"))
                referent = rules.value(QStringLiteral("plural_class")).toString();
            pattern = rules.value(QStringLiteral("article_pattern_map"))
                          .toObject().value(articleType).toString();
            const QString adjectiveSlot = pattern.isEmpty()
                ? QStringLiteral("adjective.%1.%2.%3").arg(number, caseKey, referent)
                : QStringLiteral("adjective.%1.%2.%3").arg(pattern, caseKey, referent);
            adjectiveForm = adjective->forms.value(adjectiveSlot).value(0);
            if (adjectiveForm.isEmpty()) continue;
        }
        const QJsonObject articleRule = rules.value(QStringLiteral("article_rules"))
            .toObject().value(articleType).toObject();
        const QString article = packArticle(morphology, articleRule, caseKey, referent);
        if (!articleType.isEmpty() && articleRule.value(QStringLiteral("operation")).toString()
                != QLatin1String("omit") && article.isEmpty()) continue;
        const QString spelling = prep->features.value(QStringLiteral("spelling")).toString(prep->lemma);
        const QString surface = surfacePreposition(morphology, rules, spelling,
            adjective ? adjectiveForm : nounForm);
        QStringList pieces{surface};
        if (!article.isEmpty()) pieces.append(article);
        if (adjective) pieces.append(adjectiveForm);
        pieces.append(nounForm);
        const QString answer = pieces.join(QLatin1Char(' '));
        const QString signature = prep->key + QLatin1Char('|') + noun->key + QLatin1Char('|') +
            (adjective ? adjective->key : QString()) + QLatin1Char('|') + number + QLatin1Char('|') + articleType;
        if (seen.contains(signature)) continue;
        seen.insert(signature);
        ParadigmCard card;
        card.key = prep->key;
        card.lemma = prep->lemma;
        card.english = prep->english;
        card.answers.append(answer);
        const QJsonObject surfaceRule = rules.value(QStringLiteral("surface_variants"))
            .toObject().value(spelling).toObject();
        if (surfaceRule.value(QStringLiteral("accept_both")).toBool()) {
            const QString alternative = surface == spelling
                ? surfaceRule.value(QStringLiteral("long")).toString() : spelling;
            if (!alternative.isEmpty() && alternative != surface) {
                pieces[0] = alternative;
                card.answers.append(pieces.join(QLatin1Char(' ')));
            }
        }
        card.features.insert(QStringLiteral("number"), number);
        card.features.insert(QStringLiteral("case"), caseKey);
        card.promptValues.insert(QStringLiteral("preposition"),
            QStringLiteral("%1 — %2").arg(spelling, prep->english));
        card.promptValues.insert(QStringLiteral("noun"),
            QStringLiteral("%1 — %2").arg(packWordDisplay(spec.exercise.pack, *noun), noun->english));
        if (adjective) card.promptValues.insert(QStringLiteral("adjective"),
            QStringLiteral("%1 — %2").arg(adjective->lemma, adjective->english));
        if (!articleType.isEmpty()) card.promptValues.insert(QStringLiteral("article_pattern"),
            packFeatureLabel(spec.exercise.pack.id, QStringLiteral("preposition_article_type"), articleType));
        result.append(card);
    }
    for (int i = result.size() - 1; i > 0; --i)
        result.swapItemsAt(i, QRandomGenerator::global()->bounded(i + 1));
    return result;
}

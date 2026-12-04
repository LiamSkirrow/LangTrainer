#include "paradigmdrill.h"

#include "fluency.h"

#include <QDialogButtonBox>
#include <QFont>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRandomGenerator>
#include <QSet>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <utility>

namespace {
QString featureLabel(const ParadigmSpec &spec, const QString &axis, const QString &value)
{
    return packFeatureLabel(spec.pack.id, axis, value);
}

QString standardAnswer(const ParadigmCard &card)
{
    return card.answers.isEmpty() ? QString() : card.answers.first();
}

bool appliesToWord(const ParadigmSpec &spec, const VocabEntry &word,
                   const ParadigmSlot &slot)
{
    const QJsonObject entry = spec.pack.definition.value(QStringLiteral("word_entry"))
                                  .toObject().value(spec.part).toObject();
    const QJsonObject selector = entry.value(QStringLiteral("form_sets_by")).toObject();
    if (selector.isEmpty()) return true;
    const QString feature = selector.value(QStringLiteral("feature")).toString();
    return selector.value(QStringLiteral("values")).toObject()
               .value(word.features.value(feature).toString()).toString() == slot.formSetId;
}

FluencySummary wordSummary(const ParadigmSpec &spec, const VocabEntry &word,
                           const FluencyStore &fluency)
{
    FluencySummary result;
    for (const ParadigmSlot &slot : spec.formSlots) {
        if (!appliesToWord(spec, word, slot)) continue;
        ++result.total;
        if (word.forms.value(slot.id).isEmpty()) continue;
        const FluencyScore score = fluency.formScore(spec.pack.id, spec.part,
                                                    word.key, slot.fluencyKey);
        if (score.attempts > 0) ++result.tried;
        if (score.strong()) ++result.strong;
    }
    return result;
}

QString fieldTitle(const ParadigmSpec &spec, const QString &id)
{
    return spec.prompt.value(QStringLiteral("fields")).toObject().value(id).toString(id);
}

QString lookup(const QJsonObject &root, const QStringList &path)
{
    QJsonValue value(root);
    for (const QString &key : path) value = value.toObject().value(key);
    return value.toString();
}

void attachNounContext(const ParadigmSpec &spec, QVector<ParadigmCard> &cards)
{
    const QJsonObject context = spec.modeData.value(QStringLiteral("context")).toObject();
    if (context.value(QStringLiteral("type")).toString() != QLatin1String("noun_phrase")) return;
    QVector<VocabEntry> nouns;
    QString error;
    if (!VocabularyStore::load(spec.pack.id, QStringLiteral("noun"), nouns, error) || nouns.isEmpty())
        return;
    const QJsonObject morphology = spec.pack.definition.value(QStringLiteral("morphology")).toObject();
    const QString classFeature = context.value(QStringLiteral("noun_class_feature")).toString();
    const QString classAxis = context.value(QStringLiteral("noun_class_axis")).toString();
    const QString referentAxis = context.value(QStringLiteral("referent_axis")).toString();
    const QString patternAxis = context.value(QStringLiteral("article_pattern_axis")).toString();
    for (ParadigmCard &card : cards) {
        const QString number = !referentAxis.isEmpty()
            ? (card.features.value(referentAxis) == context.value(QStringLiteral("plural_class")).toString()
                ? QStringLiteral("plural") : QStringLiteral("singular"))
            : card.features.value(QStringLiteral("number"));
        const QString caseKey = card.features.value(QStringLiteral("case"));
        QVector<const VocabEntry *> choices;
        for (const VocabEntry &noun : nouns) {
            QString nounClass = noun.features.value(classFeature).toString();
            if (!classAxis.isEmpty()) {
                const QString map = context.value(QStringLiteral("noun_class_map")).toString();
                if (!map.isEmpty()) nounClass = lookup(morphology, {map, number, nounClass});
                if (nounClass != card.features.value(classAxis)) continue;
            } else if (number == QLatin1String("singular") &&
                       nounClass != card.features.value(referentAxis)) continue;
            if (!noun.forms.value(QStringLiteral("noun.%1.%2").arg(number, caseKey)).isEmpty())
                choices.append(&noun);
        }
        if (choices.isEmpty()) continue;
        const VocabEntry *noun = choices.at(QRandomGenerator::global()->bounded(choices.size()));
        const QString nounForm = noun->forms.value(
            QStringLiteral("noun.%1.%2").arg(number, caseKey)).first();
        const QString layout = context.value(QStringLiteral("noun_form_layout")).toString();
        if (layout == QLatin1String("bare_noun")) {
            card.promptValues.insert(QStringLiteral("context"), QStringLiteral("___ %1").arg(nounForm));
        } else if (layout == QLatin1String("article_and_noun")) {
            const QString referent = card.features.value(referentAxis);
            const QString pattern = card.features.value(patternAxis);
            const QString article = packArticle(morphology,
                context.value(QStringLiteral("article_rules")).toObject().value(pattern).toObject(),
                caseKey, referent);
            const QString bare = nounForm.section(QLatin1Char(' '), 1);
            card.promptValues.insert(QStringLiteral("context"), article.isEmpty()
                ? QStringLiteral("___ %1").arg(bare)
                : QStringLiteral("%1 ___ %2").arg(article, bare));
        }
    }
}
}

FluencySummary summarizeParadigmWord(const ParadigmSpec &spec, const VocabEntry &word,
                                     const FluencyStore &fluency)
{
    return wordSummary(spec, word, fluency);
}

QString packWordDisplay(const LanguagePack &pack, const VocabEntry &word)
{
    const QString slot = pack.definition.value(QStringLiteral("word_entry")).toObject()
        .value(word.part).toObject().value(QStringLiteral("display_form")).toString();
    return word.forms.value(slot).value(0, word.lemma);
}

QString packArticle(const QJsonObject &morphology, const QJsonObject &rule,
                    const QString &caseKey, const QString &referent)
{
    const QString operation = rule.value(QStringLiteral("operation")).toString();
    if (operation == QLatin1String("lookup"))
        return lookup(morphology,
            {rule.value(QStringLiteral("table")).toString(), caseKey, referent});
    if (operation == QLatin1String("stem_suffix")) {
        const QJsonArray stems = morphology.value(rule.value(QStringLiteral("stems")).toString())
            .toObject().value(referent).toArray();
        if (stems.isEmpty()) return {};
        const int choice = rule.value(QStringLiteral("stem_selection")).toString() == QLatin1String("random")
            ? QRandomGenerator::global()->bounded(stems.size()) : 0;
        return stems.at(choice).toString() + lookup(morphology,
            {rule.value(QStringLiteral("endings")).toString(), caseKey, referent});
    }
    return {};
}

bool loadParadigmSpec(const QString &languageId, const QString &modeId,
                      ParadigmSpec &spec, QString &error)
{
    error.clear();
    ParadigmSpec loaded;
    for (const LanguagePack &pack : discoverLanguagePacks().packs)
        if (pack.id == languageId) { loaded.pack = pack; break; }
    if (loaded.pack.id.isEmpty()) {
        error = QStringLiteral("No valid pack for %1.").arg(languageId); return false;
    }
    QJsonObject modeData;
    for (const QJsonValue &value : loaded.pack.definition.value(QStringLiteral("modes")).toArray())
        if (value.toObject().value(QStringLiteral("id")).toString() == modeId) {
            modeData = value.toObject(); break;
        }
    if (modeData.isEmpty() || modeData.value(QStringLiteral("engine")).toString()
                               != QLatin1String("paradigm")) {
        error = QStringLiteral("%1 has no paradigm mode %2.").arg(languageId, modeId);
        return false;
    }
    for (const PackMode &mode : loaded.pack.modes)
        if (mode.id == modeId) { loaded.mode = mode; break; }
    const QJsonArray vocabulary = modeData.value(QStringLiteral("vocabulary")).toArray();
    const QJsonArray formSets = modeData.value(QStringLiteral("form_sets")).toArray();
    if (vocabulary.isEmpty() || formSets.isEmpty()) {
        error = QStringLiteral("Paradigm mode %1 has no word type or forms.").arg(modeId);
        return false;
    }
    loaded.part = vocabulary.first().toString();
    loaded.formSetId = formSets.first().toString();
    const QJsonObject allSets = loaded.pack.definition.value(QStringLiteral("form_sets")).toObject();
    for (const QJsonValue &setValue : formSets) {
        const QString setId = setValue.toString();
        const QJsonObject formSet = allSets.value(setId).toObject();
        if (formSet.value(QStringLiteral("part_of_speech")).toString() != loaded.part) continue;
        loaded.formSetIds.append(setId);
        QStringList axes, ratingAxes;
        for (const QJsonValue &dimension : formSet.value(QStringLiteral("dimensions")).toArray()) {
            const QString axis = dimension.toString();
            axes.append(axis);
            if (!loaded.dimensions.contains(axis)) loaded.dimensions.append(axis);
        }
        const QJsonArray rating = formSet.value(QStringLiteral("fluency_dimensions")).toArray();
        if (rating.isEmpty()) ratingAxes = axes;
        else for (const QJsonValue &axis : rating) ratingAxes.append(axis.toString());
        for (const QJsonValue &groupValue : formSet.value(QStringLiteral("groups")).toArray()) {
            const QJsonObject group = groupValue.toObject();
            QVector<ParadigmSlot> combinations(1);
            combinations[0].id = setId;
            combinations[0].formSetId = setId;
            for (const QString &axis : axes) {
                QVector<ParadigmSlot> next;
                for (const ParadigmSlot &prefix : combinations)
                    for (const QJsonValue &value : group.value(axis).toArray()) {
                        ParadigmSlot slot = prefix;
                        const QString choice = value.toString();
                        slot.id += QLatin1Char('.') + choice;
                        slot.features.insert(axis, choice);
                        slot.values.append(choice);
                        next.append(slot);
                    }
                combinations = next;
            }
            for (ParadigmSlot &slot : combinations) {
                QStringList ratingValues;
                for (const QString &axis : ratingAxes) ratingValues.append(slot.features.value(axis));
                slot.fluencyKey = FluencyKey::dimensions(ratingValues);
                loaded.formSlots.append(slot);
            }
        }
    }
    if (loaded.formSetIds.isEmpty()) {
        error = QStringLiteral("Paradigm mode %1 has no forms for its primary word type.").arg(modeId);
        return false;
    }
    loaded.modeData = modeData;
    loaded.prompt = modeData.value(QStringLiteral("prompt")).toObject();
    loaded.answerPolicy = loaded.pack.definition.value(QStringLiteral("answer")).toObject();
    const QJsonObject answerOverride = modeData.value(QStringLiteral("answer")).toObject();
    for (auto it = answerOverride.begin(); it != answerOverride.end(); ++it)
        loaded.answerPolicy.insert(it.key(), it.value());
    if (!VocabularyStore::load(languageId, loaded.part, loaded.words, error)) return false;
    if (loaded.words.isEmpty() || loaded.formSlots.isEmpty()) {
        error = QStringLiteral("The %1 paradigm has no words or forms.").arg(modeId);
        return false;
    }
    for (const VocabEntry &word : loaded.words)
        for (const ParadigmSlot &slot : loaded.formSlots)
            if (appliesToWord(loaded, word, slot) && word.forms.value(slot.id).isEmpty()) {
                error = QStringLiteral("%1 is missing %2.").arg(word.key, slot.id);
                return false;
            }
    spec = loaded;
    return true;
}

QVector<ParadigmCard> buildParadigmDeck(const ParadigmSpec &spec,
                                      const QStringList &selectedWords,
                                      const QStringList &selectedPrimaryValues)
{
    return buildParadigmDeck(spec, selectedWords,
        {{spec.dimensions.value(0), selectedPrimaryValues}});
}

QVector<ParadigmCard> buildParadigmDeck(const ParadigmSpec &spec,
                                      const QStringList &selectedWords,
                                      const QHash<QString, QStringList> &targets)
{
    const QSet<QString> words(selectedWords.cbegin(), selectedWords.cend());
    QVector<ParadigmCard> cards;
    for (const ParadigmSlot &slot : spec.formSlots) {
        bool selected = true;
        for (auto it = targets.begin(); it != targets.end(); ++it)
            if (!it.value().isEmpty() && !it.value().contains(slot.features.value(it.key())))
                selected = false;
        if (!selected) continue;
        for (const VocabEntry &word : spec.words) {
            if (!words.contains(word.key) || !appliesToWord(spec, word, slot)) continue;
            cards.append({word.key, packWordDisplay(spec.pack, word), word.english, slot.id,
                          slot.fluencyKey, word.forms.value(slot.id), slot.features});
        }
    }
    for (int i = cards.size() - 1; i > 0; --i)
        cards.swapItemsAt(i, QRandomGenerator::global()->bounded(i + 1));
    attachNounContext(spec, cards);
    return cards;
}

void showParadigmForms(const ParadigmSpec &spec, const QString &wordKey, QWidget *parent)
{
    const VocabEntry *word = nullptr;
    for (const VocabEntry &candidate : spec.words)
        if (candidate.key == wordKey) { word = &candidate; break; }
    if (!word) return;
    QDialog dialog(parent);
    dialog.setWindowTitle(QStringLiteral("%1 — forms").arg(packWordDisplay(spec.pack, *word)));
    dialog.resize(720, 620);
    dialog.setMinimumSize(480, 380);
    auto *layout = new QVBoxLayout(&dialog);
    auto *heading = new QLabel(QStringLiteral("%1 — %2")
        .arg(packWordDisplay(spec.pack, *word), word->english));
    QFont headingFont = heading->font();
    headingFont.setBold(true);
    heading->setFont(headingFont);
    layout->addWidget(heading);
    FluencyStore fluency;
    layout->addWidget(new QLabel(QStringLiteral("Forms: %1")
        .arg(wordSummary(spec, *word, fluency).description())));
    auto *table = new QTreeWidget;
    table->setHeaderLabels({QStringLiteral("Form"), QStringLiteral("Correct answer"),
                            QStringLiteral("Fluency")});
    table->setAlternatingRowColors(true);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setColumnWidth(0, 190);
    table->setColumnWidth(1, 340);
    table->header()->setStretchLastSection(true);
    QHash<QString, QTreeWidgetItem *> groups;
    const QString primary = spec.dimensions.value(0);
    for (const ParadigmSlot &slot : spec.formSlots) {
        if (!appliesToWord(spec, *word, slot)) continue;
        const QString primaryValue = slot.features.value(primary);
        auto *group = groups.value(primaryValue, nullptr);
        if (!group) {
            group = new QTreeWidgetItem(table);
            group->setText(0, featureLabel(spec, primary, primaryValue));
            QFont font = group->font(0);
            font.setBold(true);
            group->setFont(0, font);
            groups.insert(primaryValue, group);
        }
        auto *item = new QTreeWidgetItem(group);
        QStringList details;
        for (const QString &axis : spec.dimensions.mid(1))
            if (slot.features.contains(axis))
                details.append(featureLabel(spec, axis, slot.features.value(axis)));
        item->setText(0, details.join(QStringLiteral(" · ")));
        item->setText(1, word->forms.value(slot.id).join(QStringLiteral(" / ")));
        item->setText(2, fluency.formRating(spec.pack.id, spec.part,
                                            word->key, slot.fluencyKey));
    }
    table->expandAll();
    layout->addWidget(table);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::accept);
    layout->addWidget(buttons);
    dialog.exec();
}

ParadigmExerciseDialog::ParadigmExerciseDialog(const ParadigmSpec &spec,
                                               QVector<ParadigmCard> cards, QWidget *parent)
    : QDialog(parent), spec_(spec), cards_(std::move(cards))
{
    setWindowTitle(QStringLiteral("%1 — %2").arg(spec.pack.displayName, spec.mode.title));
    const bool longPrompt = spec.mode.engine == QLatin1String("governed_phrase") ||
                            spec.part == QLatin1String("adjective");
    resize(longPrompt ? 700 : 580, longPrompt ? 500 : 390);
    setMinimumWidth(longPrompt ? 540 : 440);
    auto *layout = new QVBoxLayout(this);
    auto *progressRow = new QHBoxLayout;
    questionNumber_ = new QLabel;
    queueLabel_ = new QLabel;
    progressRow->addWidget(questionNumber_);
    progressRow->addStretch();
    progressRow->addWidget(queueLabel_);
    layout->addLayout(progressRow);
    auto *promptGroup = new QGroupBox(spec.prompt.value(QStringLiteral("title")).toString());
    auto *fields = new QFormLayout(promptGroup);
    fields->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
    QStringList fieldOrder{QStringLiteral("lemma"), spec.part};
    fieldOrder.append(spec.dimensions);
    const QJsonObject promptFields = spec.prompt.value(QStringLiteral("fields")).toObject();
    for (auto it = promptFields.begin(); it != promptFields.end(); ++it)
        if (!fieldOrder.contains(it.key())) fieldOrder.append(it.key());
    for (const QString &field : fieldOrder) {
        if (!spec.prompt.value(QStringLiteral("fields")).toObject().contains(field)) continue;
        auto *label = new QLabel;
        label->setTextFormat(Qt::PlainText);
        label->setWordWrap(true);
        fields->addRow(fieldTitle(spec, field) + QLatin1Char(':'), label);
        fieldLabels_.insert(field, label);
    }
    layout->addWidget(promptGroup);
    answerEdit_ = new QLineEdit;
    answerEdit_->setObjectName(QStringLiteral("answerEdit"));
    answerEdit_->setPlaceholderText(QStringLiteral("Type the complete form"));
    layout->addWidget(answerEdit_);
    keyboard_ = new QWidget;
    auto *keyboardLayout = new QVBoxLayout(keyboard_);
    keyboardLayout->setContentsMargins(0, 0, 0, 0);
    keyboardLayout->setSpacing(2);
    const QJsonArray keyboardRows = spec.pack.definition.value(QStringLiteral("keyboard"))
                                        .toObject().value(QStringLiteral("rows")).toArray();
    for (int row = 0; row < keyboardRows.size(); ++row) {
        auto *line = new QHBoxLayout;
        line->setSpacing(3);
        line->addWidget(new QLabel(row == 0 ? QStringLiteral("Insert:") : QStringLiteral("")));
        for (const QChar character : keyboardRows.at(row).toString()) {
            const QString letter(character);
            auto *button = new QToolButton(keyboard_);
            button->setText(letter);
            button->setToolTip(QStringLiteral("Insert %1").arg(letter));
            button->setFixedWidth(keyboardRows.size() > 1 ? 29 : 34);
            line->addWidget(button);
            connect(button, &QToolButton::clicked, this, [this, letter] {
                answerEdit_->insert(letter);
                answerEdit_->setFocus();
            });
        }
        if (row == keyboardRows.size() - 1 && keyboardRows.size() > 1) {
            auto *space = new QToolButton(keyboard_);
            space->setText(QStringLiteral("Space"));
            line->addWidget(space);
            connect(space, &QToolButton::clicked, this, [this] {
                answerEdit_->insert(QStringLiteral(" "));
                answerEdit_->setFocus();
            });
        }
        line->addStretch();
        keyboardLayout->addLayout(line);
    }
    layout->addWidget(keyboard_);
    feedbackLabel_ = new QLabel;
    feedbackLabel_->setTextFormat(Qt::PlainText);
    feedbackLabel_->setWordWrap(true);
    feedbackLabel_->setMinimumHeight(feedbackLabel_->fontMetrics().height() * 2);
    layout->addWidget(feedbackLabel_);
    scoreLabel_ = new QLabel;
    layout->addWidget(scoreLabel_);
    auto *buttons = new QHBoxLayout;
    checkButton_ = new QPushButton(QStringLiteral("Check answer"));
    showButton_ = new QPushButton(QStringLiteral("Show answer"));
    nextButton_ = new QPushButton(QStringLiteral("Next question"));
    auto *finish = new QPushButton(QStringLiteral("Finish"));
    buttons->addWidget(checkButton_);
    buttons->addWidget(showButton_);
    buttons->addWidget(nextButton_);
    buttons->addStretch();
    buttons->addWidget(finish);
    layout->addLayout(buttons);
    connect(answerEdit_, &QLineEdit::textChanged, this, [this](const QString &value) {
        checkButton_->setEnabled(answerEdit_->isEnabled() && !value.trimmed().isEmpty());
    });
    connect(answerEdit_, &QLineEdit::returnPressed, this, [this] {
        if (checkButton_->isEnabled()) checkAnswer();
    });
    connect(checkButton_, &QPushButton::clicked, this, [this] { checkAnswer(); });
    connect(showButton_, &QPushButton::clicked, this, [this] { revealAnswer(); });
    connect(nextButton_, &QPushButton::clicked, this, [this] {
        ++index_;
        if (index_ == cards_.size()) finishSession(); else showQuestion();
    });
    connect(finish, &QPushButton::clicked, this, [this] { finishSession(); });
    if (!cards_.isEmpty()) showQuestion();
}

QString ParadigmExerciseDialog::normalize(const QString &answer) const
{
    QString normalized = answer.normalized(QString::NormalizationForm_C);
    if (spec_.answerPolicy.value(QStringLiteral("trim_whitespace")).toBool())
        normalized = normalized.trimmed();
    if (spec_.answerPolicy.value(QStringLiteral("collapse_whitespace")).toBool())
        normalized = normalized.simplified();
    if (spec_.answerPolicy.value(QStringLiteral("final_period_optional")).toBool() &&
        normalized.endsWith(QLatin1Char('.')))
        normalized.chop(1);
    if (!spec_.answerPolicy.value(QStringLiteral("case_sensitive")).toBool())
        normalized = normalized.toCaseFolded();
    if (!spec_.answerPolicy.value(QStringLiteral("diacritics_required")).toBool()) {
        const QString decomposed = normalized.normalized(QString::NormalizationForm_D);
        normalized.clear();
        for (const QChar character : decomposed)
            if (character.category() != QChar::Mark_NonSpacing &&
                character.category() != QChar::Mark_SpacingCombining)
                normalized.append(character);
    }
    return normalized;
}

void ParadigmExerciseDialog::showQuestion()
{
    const ParadigmCard &card = cards_.at(index_);
    questionNumber_->setText(QStringLiteral("Card %1 of %2").arg(index_ + 1).arg(cards_.size()));
    queueLabel_->setText(QStringLiteral("Waiting in queue: %1").arg(cards_.size() - index_ - 1));
    for (auto it = fieldLabels_.begin(); it != fieldLabels_.end(); ++it) {
        const QString field = it.key();
        QString value = card.promptValues.value(field);
        if (value.isEmpty() && (field == QLatin1String("lemma") || field == spec_.part))
            value = QStringLiteral("%1 — %2").arg(card.lemma, card.english);
        if (value.isEmpty() && card.features.contains(field))
            value = featureLabel(spec_, field, card.features.value(field));
        it.value()->setText(value);
        const bool visible = !value.isEmpty();
        it.value()->setVisible(visible);
        if (auto *form = qobject_cast<QFormLayout *>(it.value()->parentWidget()->layout()))
            if (auto *caption = form->labelForField(it.value())) caption->setVisible(visible);
    }
    answerEdit_->clear();
    answerEdit_->setEnabled(true);
    keyboard_->setEnabled(true);
    feedbackLabel_->clear();
    checkButton_->setEnabled(false);
    showButton_->setEnabled(true);
    nextButton_->setEnabled(false);
    nextButton_->setText(index_ + 1 == cards_.size()
        ? QStringLiteral("View summary") : QStringLiteral("Next question"));
    checkButton_->setDefault(true);
    nextButton_->setDefault(false);
    updateScore();
    answerEdit_->setFocus();
}

void ParadigmExerciseDialog::checkAnswer()
{
    if (answerEdit_->text().trimmed().isEmpty()) return;
    const ParadigmCard &card = cards_.at(index_);
    const QString response = normalize(answerEdit_->text());
    bool correct = false;
    for (const QString &answer : card.answers) correct |= response == normalize(answer);
    ++attempted_;
    if (correct) ++correct_;
    else incorrect_.append({card, answerEdit_->text().trimmed()});
    if (spec_.mode.engine == QLatin1String("paradigm"))
        FluencyStore().record(spec_.pack.id, spec_.part, card.key, card.fluencyKey,
                             correct, spec_.mode.id);
    QString feedback = correct
        ? QStringLiteral("Correct! Standard spelling: %1").arg(standardAnswer(card))
        : QStringLiteral("Correct answer: %1").arg(card.answers.join(QStringLiteral(" / ")));
    if (spec_.mode.engine == QLatin1String("governed_phrase"))
        feedback += QStringLiteral(" (%1 case)").arg(
            featureLabel(spec_, QStringLiteral("case"), card.features.value(QStringLiteral("case"))));
    feedbackLabel_->setText(feedback);
    answerEdit_->setEnabled(false);
    keyboard_->setEnabled(false);
    checkButton_->setEnabled(false);
    showButton_->setEnabled(false);
    nextButton_->setEnabled(true);
    checkButton_->setDefault(false);
    nextButton_->setDefault(true);
    nextButton_->setFocus();
    updateScore();
}

void ParadigmExerciseDialog::revealAnswer()
{
    const ParadigmCard &card = cards_.at(index_);
    ++skipped_;
    if (spec_.mode.engine == QLatin1String("paradigm"))
        FluencyStore().record(spec_.pack.id, spec_.part, card.key, card.fluencyKey,
                              AttemptOutcome::Revealed, spec_.mode.id);
    QString feedback = QStringLiteral("Answer: %1").arg(card.answers.join(QStringLiteral(" / ")));
    if (spec_.mode.engine == QLatin1String("governed_phrase"))
        feedback += QStringLiteral(" (%1 case)").arg(
            featureLabel(spec_, QStringLiteral("case"), card.features.value(QStringLiteral("case"))));
    feedbackLabel_->setText(feedback);
    answerEdit_->setEnabled(false);
    keyboard_->setEnabled(false);
    checkButton_->setEnabled(false);
    showButton_->setEnabled(false);
    nextButton_->setEnabled(true);
    checkButton_->setDefault(false);
    nextButton_->setDefault(true);
    nextButton_->setFocus();
    updateScore();
}

void ParadigmExerciseDialog::updateScore()
{
    scoreLabel_->setText(QStringLiteral("Correct: %1 / %2 tried    Skipped: %3")
        .arg(correct_).arg(attempted_).arg(skipped_));
}

void ParadigmExerciseDialog::finishSession()
{
    QDialog summary(this);
    summary.setWindowTitle(QStringLiteral("Session summary"));
    summary.resize(700, 420);
    summary.setMinimumSize(520, 300);
    auto *layout = new QVBoxLayout(&summary);
    auto *heading = new QLabel(QStringLiteral("%1 — %2 session summary")
        .arg(spec_.pack.displayName, spec_.mode.title));
    QFont font = heading->font();
    font.setBold(true);
    heading->setFont(font);
    layout->addWidget(heading);
    const int unseen = cards_.size() - attempted_ - skipped_;
    auto *stats = new QLabel(QStringLiteral(
        "Correct: %1 of %2 attempted    Incorrect: %3    Skipped: %4    Unseen: %5")
        .arg(correct_).arg(attempted_).arg(incorrect_.size()).arg(skipped_).arg(unseen));
    stats->setWordWrap(true);
    layout->addWidget(stats);
    layout->addWidget(new QLabel(QStringLiteral("Incorrect cards (%1)").arg(incorrect_.size())));
    if (incorrect_.isEmpty()) {
        layout->addWidget(new QLabel(QStringLiteral("No incorrect answers this session.")));
        layout->addStretch();
    } else {
        auto *list = new QTreeWidget;
        list->setHeaderLabels({QStringLiteral("Word / form"), QStringLiteral("Your answer"),
                               QStringLiteral("Correct form")});
        list->setAlternatingRowColors(true);
        list->setEditTriggers(QAbstractItemView::NoEditTriggers);
        list->setColumnWidth(0, 260);
        list->setColumnWidth(1, 140);
        list->header()->setStretchLastSection(true);
        QHash<QString, QTreeWidgetItem *> groups;
        const bool phrases = spec_.mode.engine == QLatin1String("governed_phrase");
        const QString primary = phrases ? QStringLiteral("preposition") : spec_.dimensions.value(0);
        for (const IncorrectCard &wrong : incorrect_) {
            const QString primaryValue = phrases ? wrong.card.key : wrong.card.features.value(primary);
            auto *group = groups.value(primaryValue, nullptr);
            if (!group) {
                group = new QTreeWidgetItem(list);
                group->setText(0, phrases
                    ? wrong.card.promptValues.value(QStringLiteral("preposition"))
                    : featureLabel(spec_, primary, primaryValue));
                QFont groupFont = group->font(0);
                groupFont.setBold(true);
                group->setFont(0, groupFont);
                groups.insert(primaryValue, group);
            }
            auto *item = new QTreeWidgetItem(group);
            QStringList details;
            if (phrases) {
                details.append(wrong.card.promptValues.value(QStringLiteral("adjective")));
                details.append(wrong.card.promptValues.value(QStringLiteral("noun")));
                details.removeAll(QString());
                item->setText(0, details.join(QStringLiteral(" + ")));
            } else {
                for (const QString &axis : spec_.dimensions.mid(1))
                    if (wrong.card.features.contains(axis))
                        details.append(featureLabel(spec_, axis, wrong.card.features.value(axis)));
                item->setText(0, QStringLiteral("%1 — %2").arg(wrong.card.lemma,
                             details.join(QStringLiteral(" · "))));
            }
            item->setText(1, wrong.response);
            item->setText(2, wrong.card.answers.join(QStringLiteral(" / ")));
        }
        list->expandAll();
        layout->addWidget(list);
    }
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    connect(buttons, &QDialogButtonBox::rejected, &summary, &QDialog::accept);
    layout->addWidget(buttons);
    summary.exec();
    accept();
}

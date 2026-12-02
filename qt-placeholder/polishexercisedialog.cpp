#include "polishexercisedialog.h"
#include "polishkeyboard.h"
#include "fluency.h"

#include <QDialogButtonBox>
#include <QFont>
#include <QGroupBox>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRandomGenerator>
#include <QSizePolicy>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {
QString normalizedAnswer(const QString &answer)
{
    return answer.simplified().normalized(QString::NormalizationForm_C).toCaseFolded();
}

void addField(QVBoxLayout *layout, const QString &caption, QLabel *value)
{
    auto *heading = new QLabel(caption);
    QFont font = heading->font();
    font.setBold(true);
    heading->setFont(font);
    layout->addWidget(heading);
    value->setTextFormat(Qt::PlainText);
    value->setWordWrap(true);
    value->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    layout->addWidget(value);
    layout->addSpacing(5);
}

QString surfacePreposition(const QString &preposition, const QString &adjectiveForm)
{
    // Both short and expanded variants occur before consonant clusters.
    if (preposition == QLatin1String("z") &&
        (adjectiveForm.startsWith(QLatin1String("st")) ||
         adjectiveForm.startsWith(QLatin1String("zd"))))
        return QStringLiteral("ze");
    return preposition;
}
}

PolishExerciseDialog::PolishExerciseDialog(
    const PolishAdjectiveCatalog &catalog, Mode mode, const QStringList &adjectives,
    const QStringList &nouns, const QStringList &prepositions,
    const PolishExerciseOptions &options, QWidget *parent)
    : QDialog(parent), mode_(mode)
{
    const bool phrases = mode_ == Mode::PrepositionPhrases;
    setWindowTitle(phrases ? QStringLiteral("Polish preposition phrases")
                           : QStringLiteral("Polish adjective declension"));
    resize(680, 570);
    setMinimumSize(510, 490);

    if (phrases) {
        for (const QString &prepositionKey : prepositions) {
            const QString caseKey = catalog.nouns.prepositionCase.value(prepositionKey);
            for (const QString &number : options.numbers) {
                for (const QString &noun : nouns) {
                    if (prepositionKey == QLatin1String("między") &&
                        number == QLatin1String("singular")) continue;
                    if (prepositionKey == QLatin1String("u") &&
                        !QStringList{QStringLiteral("człowiek"), QStringLiteral("kobieta"),
                                     QStringLiteral("mama"), QStringLiteral("dziecko"),
                                     QStringLiteral("pies"), QStringLiteral("kot")}
                             .contains(noun)) continue;
                    for (const QString &adjective : adjectives) {
                        const QString adjectiveForm = catalog.form(adjective, noun, caseKey, number);
                        const QString preposition = surfacePreposition(
                            catalog.nouns.prepositionSpelling.value(prepositionKey), adjectiveForm);
                        prompts_.append({adjective, catalog.english.value(adjective), noun,
                            catalog.nouns.english.value(noun), catalog.nouns.nounClass.value(noun),
                            number, caseKey, preposition,
                            catalog.nouns.prepositionEnglish.value(prepositionKey),
                            catalog.nouns.form(noun, caseKey, number),
                            QStringLiteral("%1 %2 %3")
                                .arg(preposition, adjectiveForm,
                                     catalog.nouns.form(noun, caseKey, number))});
                    }
                }
            }
        }
    } else {
        for (const QString &adjective : adjectives)
            for (const QString &caseKey : options.cases)
                for (const QString &number : options.numbers)
                    for (const QString &nounClass : options.nounClasses) {
                        QStringList choices;
                        for (const QString &noun : catalog.nouns.nouns)
                            if (catalog.nouns.nounClass.value(noun) == nounClass)
                                choices.append(noun);
                        if (choices.isEmpty()) continue;
                        const QString noun = choices.at(prompts_.size() % choices.size());
                        prompts_.append({adjective, catalog.english.value(adjective), noun,
                            catalog.nouns.english.value(noun), nounClass, number, caseKey,
                            QString(), QString(), catalog.nouns.form(noun, caseKey, number),
                            catalog.form(adjective, noun, caseKey, number)});
                    }
    }
    for (int i = prompts_.size() - 1; i > 0; --i)
        prompts_.swapItemsAt(i, QRandomGenerator::global()->bounded(i + 1));
    if (options.sessionLimit > 0 && prompts_.size() > options.sessionLimit)
        prompts_.resize(options.sessionLimit);

    auto *layout = new QVBoxLayout(this);
    auto *progressRow = new QHBoxLayout;
    questionNumber_ = new QLabel;
    queueLabel_ = new QLabel;
    progressRow->addWidget(questionNumber_);
    progressRow->addStretch();
    progressRow->addWidget(queueLabel_);
    layout->addLayout(progressRow);

    auto *group = new QGroupBox(phrases ? QStringLiteral("Type the preposition and declined phrase")
                                       : QStringLiteral("Fill in the adjective"));
    auto *fields = new QVBoxLayout(group);
    fields->setContentsMargins(14, 16, 14, 14);
    fields->setSpacing(2);
    adjectiveLabel_ = new QLabel;
    nounLabel_ = new QLabel;
    targetLabel_ = new QLabel;
    numberLabel_ = new QLabel;
    phraseLabel_ = new QLabel;
    addField(fields, QStringLiteral("Base adjective"), adjectiveLabel_);
    addField(fields, QStringLiteral("Base noun"), nounLabel_);
    addField(fields, phrases ? QStringLiteral("Preposition and meaning")
                             : QStringLiteral("Case and noun type"), targetLabel_);
    addField(fields, QStringLiteral("Number"), numberLabel_);
    if (!phrases) addField(fields, QStringLiteral("Noun phrase"), phraseLabel_);
    layout->addWidget(group);

    answerEdit_ = new QLineEdit;
    answerEdit_->setPlaceholderText(phrases
        ? QStringLiteral("Type preposition + declined adjective + declined noun")
        : QStringLiteral("Type the declined adjective (include Polish diacritics)"));
    layout->addWidget(answerEdit_);
    keyboard_ = createPolishKeyboard(answerEdit_, this);
    layout->addWidget(keyboard_);

    feedbackLabel_ = new QLabel;
    feedbackLabel_->setTextFormat(Qt::PlainText);
    feedbackLabel_->setWordWrap(true);
    feedbackLabel_->setMinimumHeight(feedbackLabel_->fontMetrics().height() * 2);
    layout->addWidget(feedbackLabel_);
    scoreLabel_ = new QLabel;
    layout->addWidget(scoreLabel_);
    auto *buttonRow = new QHBoxLayout;
    checkButton_ = new QPushButton("Check answer");
    showButton_ = new QPushButton("Show answer");
    nextButton_ = new QPushButton("Next question");
    auto *finishButton = new QPushButton("Finish");
    buttonRow->addWidget(checkButton_);
    buttonRow->addWidget(showButton_);
    buttonRow->addWidget(nextButton_);
    buttonRow->addStretch();
    buttonRow->addWidget(finishButton);
    layout->addLayout(buttonRow);

    connect(answerEdit_, &QLineEdit::textChanged, this, [this](const QString &text) {
        checkButton_->setEnabled(answerEdit_->isEnabled() && !text.trimmed().isEmpty());
    });
    connect(answerEdit_, &QLineEdit::returnPressed, this, [this] {
        if (checkButton_->isEnabled()) resolve(false);
    });
    connect(checkButton_, &QPushButton::clicked, this, [this] { resolve(false); });
    connect(showButton_, &QPushButton::clicked, this, [this] { resolve(true); });
    connect(nextButton_, &QPushButton::clicked, this, [this] {
        ++questionIndex_;
        if (questionIndex_ == prompts_.size()) finishSession();
        else showQuestion();
    });
    connect(finishButton, &QPushButton::clicked, this, [this] { finishSession(); });
    if (!prompts_.isEmpty()) showQuestion();
}

void PolishExerciseDialog::showQuestion()
{
    const Prompt &prompt = prompts_.at(questionIndex_);
    questionNumber_->setText(QStringLiteral("Card %1 of %2")
                                 .arg(questionIndex_ + 1).arg(prompts_.size()));
    queueLabel_->setText(QStringLiteral("Waiting in queue: %1")
                             .arg(prompts_.size() - questionIndex_ - 1));
    adjectiveLabel_->setText(QStringLiteral("%1 — %2")
                                 .arg(prompt.adjective, prompt.adjectiveMeaning));
    nounLabel_->setText(QStringLiteral("%1 — %2 (%3)")
                            .arg(prompt.noun, prompt.nounMeaning,
                                 polishNounClassName(prompt.nounClass)));
    targetLabel_->setText(mode_ == Mode::PrepositionPhrases
        ? QStringLiteral("%1 — %2").arg(prompt.preposition, prompt.prepositionMeaning)
        : QStringLiteral("%1 · %2")
              .arg(caseName(prompt.caseKey), polishNounClassName(prompt.nounClass)));
    numberLabel_->setText(prompt.number == QLatin1String("plural")
                              ? QStringLiteral("Plural") : QStringLiteral("Singular"));
    if (mode_ == Mode::Adjectives)
        phraseLabel_->setText(QStringLiteral("___ %1").arg(prompt.nounForm));
    answerEdit_->clear();
    answerEdit_->setEnabled(true);
    keyboard_->setEnabled(true);
    feedbackLabel_->clear();
    checkButton_->setEnabled(false);
    showButton_->setEnabled(true);
    nextButton_->setEnabled(false);
    nextButton_->setText(questionIndex_ + 1 == prompts_.size()
                             ? QStringLiteral("View summary") : QStringLiteral("Next question"));
    checkButton_->setDefault(true);
    nextButton_->setDefault(false);
    updateScore();
    answerEdit_->setFocus();
}

void PolishExerciseDialog::resolve(bool reveal)
{
    if (!reveal && answerEdit_->text().trimmed().isEmpty()) return;
    const Prompt &prompt = prompts_.at(questionIndex_);
    bool correct = false;
    if (reveal) {
        ++skipped_;
    } else {
        ++attempted_;
        const QString response = normalizedAnswer(answerEdit_->text());
        correct = response == normalizedAnswer(prompt.answer);
        if (mode_ == Mode::PrepositionPhrases && !correct &&
            (prompt.preposition == QLatin1String("z") ||
             prompt.preposition == QLatin1String("ze") ||
             prompt.preposition == QLatin1String("w"))) {
            const QString alternative = prompt.preposition == QLatin1String("z")
                ? QStringLiteral("ze") : prompt.preposition == QLatin1String("ze")
                    ? QStringLiteral("z") : QStringLiteral("we");
            correct = response == normalizedAnswer(
                alternative + prompt.answer.mid(prompt.preposition.size()));
        }
        if (correct) ++correct_;
        else incorrectCards_.append({prompt, answerEdit_->text().trimmed()});
    }
    if (mode_ == Mode::Adjectives)
        FluencyStore().record(QStringLiteral("Polish"), QStringLiteral("adjective"), prompt.adjective,
            FluencyKey::polishAdjective(prompt.number, prompt.caseKey, prompt.nounClass),
            reveal ? AttemptOutcome::Revealed
                   : correct ? AttemptOutcome::Correct : AttemptOutcome::Incorrect);
    feedbackLabel_->setText(QStringLiteral("%1 %2 (%3 case).")
        .arg(reveal ? QStringLiteral("Answer:")
                    : correct ? QStringLiteral("Correct! Form:")
                              : QStringLiteral("Correct form:"),
             prompt.answer, caseName(prompt.caseKey)));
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

void PolishExerciseDialog::updateScore()
{
    scoreLabel_->setText(QStringLiteral("Correct: %1 / %2 tried    Skipped: %3")
                             .arg(correct_).arg(attempted_).arg(skipped_));
}

QString PolishExerciseDialog::promptDescription(const Prompt &prompt) const
{
    const QString core = QStringLiteral("%1 + %2 · %3 · %4")
        .arg(prompt.adjective, prompt.noun, prompt.number, caseName(prompt.caseKey));
    return mode_ == Mode::PrepositionPhrases
        ? QStringLiteral("%1 — %2").arg(prompt.preposition, core) : core;
}

void PolishExerciseDialog::finishSession()
{
    QDialog summary(this);
    summary.setWindowTitle("Session summary");
    summary.resize(780, 430);
    auto *layout = new QVBoxLayout(&summary);
    auto *heading = new QLabel(mode_ == Mode::PrepositionPhrases
        ? QStringLiteral("Polish preposition phrases — session summary")
        : QStringLiteral("Polish adjectives — session summary"));
    QFont font = heading->font();
    font.setBold(true);
    heading->setFont(font);
    layout->addWidget(heading);
    auto *stats = new QLabel(QStringLiteral(
        "Correct: %1 of %2 attempted    Incorrect: %3    Skipped: %4    Unseen: %5")
        .arg(correct_).arg(attempted_).arg(incorrectCards_.size())
        .arg(skipped_).arg(prompts_.size() - attempted_ - skipped_));
    stats->setWordWrap(true);
    layout->addWidget(stats);
    layout->addWidget(new QLabel(QStringLiteral("Incorrect cards (%1)")
                                     .arg(incorrectCards_.size())));
    if (incorrectCards_.isEmpty()) {
        layout->addWidget(new QLabel("No incorrect answers this session."));
        layout->addStretch();
    } else {
        auto *list = new QTreeWidget;
        list->setHeaderLabels({QStringLiteral("Prompt"), QStringLiteral("Your answer"),
                               QStringLiteral("Correct form")});
        list->setAlternatingRowColors(true);
        list->setEditTriggers(QAbstractItemView::NoEditTriggers);
        list->setColumnWidth(0, 340);
        list->setColumnWidth(1, 160);
        list->header()->setStretchLastSection(true);
        for (const IncorrectCard &card : incorrectCards_) {
            auto *item = new QTreeWidgetItem(list);
            item->setText(0, promptDescription(card.prompt));
            item->setText(1, card.response);
            item->setText(2, card.prompt.answer);
            item->setToolTip(0, item->text(0));
        }
        layout->addWidget(list);
    }
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    connect(buttons, &QDialogButtonBox::rejected, &summary, &QDialog::accept);
    layout->addWidget(buttons);
    summary.exec();
    accept();
}

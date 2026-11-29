#include "germanprepositionexercisedialog.h"
#include "germankeyboard.h"

#include <QDialogButtonBox>
#include <QFont>
#include <QGroupBox>
#include <QHash>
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
    return answer.simplified().normalized(QString::NormalizationForm_C);
}

QString articleTypeName(const QString &type)
{
    if (type == QLatin1String("definite")) return QStringLiteral("Definite");
    if (type == QLatin1String("indefinite")) return QStringLiteral("Indefinite (ein/eine)");
    return QStringLiteral("No article");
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
    layout->addSpacing(4);
}

template <typename T>
void shuffle(QVector<T> &items)
{
    for (int i = items.size() - 1; i > 0; --i)
        items.swapItemsAt(i, QRandomGenerator::global()->bounded(i + 1));
}

} // namespace

GermanPrepositionExerciseDialog::GermanPrepositionExerciseDialog(
    const AdjectiveCatalog &catalog, const QStringList &selectedNouns,
    const QStringList &selectedPrepositions, const QStringList &selectedAdjectives,
    const GermanPrepositionOptions &options, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("German prepositions: article, adjective, noun");
    resize(700, 620);
    setMinimumSize(540, 560);

    // Build a finite pool that cycles through selected nouns and adjectives for
    // each preposition, article type, and number. Then draw evenly from the pools.
    QVector<QVector<Prompt>> buckets;
    const int pairsPerBucket = qMax(selectedNouns.size(), selectedAdjectives.size());
    for (int p = 0; p < selectedPrepositions.size(); ++p) {
        const QString &prepositionKey = selectedPrepositions.at(p);
        const QString caseKey = catalog.nouns.prepositionCase.value(prepositionKey);
        for (int t = 0; t < options.articleTypes.size(); ++t) {
            const QString &articleType = options.articleTypes.at(t);
            const QString pattern = articleType == QLatin1String("indefinite")
                                        ? QStringLiteral("mixed") : articleType;
            for (int n = 0; n < options.numbers.size(); ++n) {
                const QString &number = options.numbers.at(n);
                if (articleType == QLatin1String("indefinite") &&
                    number == QLatin1String("plural")) continue;

                QVector<Prompt> bucket;
                for (int i = 0; i < pairsPerBucket; ++i) {
                    const QString &noun = selectedNouns.at((i + p + t + n) % selectedNouns.size());
                    const QString &adjective = selectedAdjectives.at(
                        (i + p + 2 * t + n) % selectedAdjectives.size());
                    const QString referent = number == QLatin1String("plural")
                        ? QStringLiteral("pl") : catalog.nouns.gender.value(noun);
                    const QString declined = catalog.nouns.form(noun, caseKey, number);
                    const QString bareNoun = declined.section(QLatin1Char(' '), 1);
                    const QString determiner = adjectiveDeterminer(pattern, caseKey, referent, 0);
                    const QString adjectiveForm = catalog.form(adjective, pattern, caseKey, referent);
                    const QString nounPhrase = determiner.isEmpty()
                        ? QStringLiteral("%1 %2").arg(adjectiveForm, bareNoun)
                        : QStringLiteral("%1 %2 %3").arg(determiner, adjectiveForm, bareNoun);
                    const QString preposition = catalog.nouns.prepositionSpelling.value(prepositionKey);
                    bucket.append({prepositionKey,
                                   preposition,
                                   catalog.nouns.prepositionEnglish.value(prepositionKey),
                                   noun,
                                   catalog.nouns.form(noun, QStringLiteral("nominative"),
                                                             QStringLiteral("singular")),
                                   catalog.nouns.english.value(noun),
                                   adjective, catalog.english.value(adjective), articleType,
                                   number, caseKey,
                                   QStringLiteral("%1 %2").arg(preposition, nounPhrase)});
                }
                shuffle(bucket);
                buckets.append(bucket);
            }
        }
    }
    shuffle(buckets);
    for (int round = 0; prompts_.size() < options.sessionLimit; ++round) {
        bool added = false;
        for (const QVector<Prompt> &bucket : buckets) {
            if (round >= bucket.size()) continue;
            prompts_.append(bucket.at(round));
            added = true;
            if (prompts_.size() == options.sessionLimit) break;
        }
        if (!added) break;
    }
    shuffle(prompts_);

    auto *layout = new QVBoxLayout(this);
    auto *progressRow = new QHBoxLayout;
    questionNumber_ = new QLabel;
    queueLabel_ = new QLabel;
    progressRow->addWidget(questionNumber_);
    progressRow->addStretch();
    progressRow->addWidget(queueLabel_);
    layout->addLayout(progressRow);

    auto *promptGroup = new QGroupBox("Type the preposition and declined noun phrase");
    auto *promptLayout = new QVBoxLayout(promptGroup);
    promptLayout->setContentsMargins(14, 16, 14, 14);
    promptLayout->setSpacing(2);
    prepositionLabel_ = new QLabel;
    nounLabel_ = new QLabel;
    adjectiveLabel_ = new QLabel;
    numberLabel_ = new QLabel;
    articleLabel_ = new QLabel;
    addField(promptLayout, QStringLiteral("Preposition"), prepositionLabel_);
    addField(promptLayout, QStringLiteral("Noun (base form)"), nounLabel_);
    addField(promptLayout, QStringLiteral("Adjective (base form)"), adjectiveLabel_);
    addField(promptLayout, QStringLiteral("Number"), numberLabel_);
    addField(promptLayout, QStringLiteral("Article type"), articleLabel_);
    layout->addWidget(promptGroup);

    answerEdit_ = new QLineEdit;
    answerEdit_->setPlaceholderText("Type the preposition, article (if any), adjective, and noun");
    layout->addWidget(answerEdit_);
    keyboard_ = createGermanKeyboard(answerEdit_, this);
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
        if (checkButton_->isEnabled()) checkAnswer();
    });
    connect(checkButton_, &QPushButton::clicked, this, [this] { checkAnswer(); });
    connect(showButton_, &QPushButton::clicked, this, [this] { revealAnswer(); });
    connect(nextButton_, &QPushButton::clicked, this, [this] {
        ++questionIndex_;
        if (questionIndex_ == prompts_.size()) finishSession();
        else showQuestion();
    });
    connect(finishButton, &QPushButton::clicked, this, [this] { finishSession(); });
    showQuestion();
}

void GermanPrepositionExerciseDialog::showQuestion()
{
    const Prompt &prompt = prompts_.at(questionIndex_);
    questionNumber_->setText(QStringLiteral("Card %1 of %2")
                                 .arg(questionIndex_ + 1).arg(prompts_.size()));
    queueLabel_->setText(QStringLiteral("Waiting in queue: %1")
                             .arg(prompts_.size() - questionIndex_ - 1));
    prepositionLabel_->setText(QStringLiteral("%1 — %2")
                                   .arg(prompt.preposition, prompt.prepositionMeaning));
    nounLabel_->setText(QStringLiteral("%1 — %2")
                            .arg(prompt.nounHeadword, prompt.nounMeaning));
    adjectiveLabel_->setText(QStringLiteral("%1 — %2")
                                 .arg(prompt.adjective, prompt.adjectiveMeaning));
    numberLabel_->setText(prompt.number == QLatin1String("plural")
                              ? QStringLiteral("Plural") : QStringLiteral("Singular"));
    articleLabel_->setText(articleTypeName(prompt.articleType));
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

void GermanPrepositionExerciseDialog::checkAnswer()
{
    if (answerEdit_->text().trimmed().isEmpty()) return;
    ++attempted_;
    const Prompt &prompt = prompts_.at(questionIndex_);
    const bool correct = normalizedAnswer(answerEdit_->text()) == normalizedAnswer(prompt.answer);
    if (correct) ++correct_;
    else incorrectCards_.append({prompt, answerEdit_->text().trimmed()});
    feedbackLabel_->setText(QStringLiteral("%1 %2 (%3 case).")
                                .arg(correct ? QStringLiteral("Correct! Form:")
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

void GermanPrepositionExerciseDialog::revealAnswer()
{
    ++skipped_;
    const Prompt &prompt = prompts_.at(questionIndex_);
    feedbackLabel_->setText(QStringLiteral("Answer: %1 (%2 case).")
                                .arg(prompt.answer, caseName(prompt.caseKey)));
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

void GermanPrepositionExerciseDialog::updateScore()
{
    scoreLabel_->setText(QStringLiteral("Correct: %1 / %2 tried    Skipped: %3")
                             .arg(correct_).arg(attempted_).arg(skipped_));
}

void GermanPrepositionExerciseDialog::finishSession()
{
    QDialog summary(this);
    summary.setWindowTitle("Session summary");
    summary.resize(760, 440);
    summary.setMinimumSize(540, 320);
    auto *layout = new QVBoxLayout(&summary);
    auto *heading = new QLabel("German prepositions — session summary");
    QFont headingFont = heading->font();
    headingFont.setBold(true);
    heading->setFont(headingFont);
    layout->addWidget(heading);

    const int unseen = prompts_.size() - attempted_ - skipped_;
    auto *stats = new QLabel(QStringLiteral(
        "Correct: %1 of %2 attempted    Incorrect: %3    Skipped: %4    Unseen: %5")
        .arg(correct_).arg(attempted_).arg(incorrectCards_.size())
        .arg(skipped_).arg(unseen));
    stats->setWordWrap(true);
    layout->addWidget(stats);
    layout->addWidget(new QLabel(QStringLiteral("Incorrect cards (%1)")
                                     .arg(incorrectCards_.size())));

    if (incorrectCards_.isEmpty()) {
        layout->addWidget(new QLabel("No incorrect answers this session."));
        layout->addStretch();
    } else {
        auto *list = new QTreeWidget;
        list->setHeaderLabels({QStringLiteral("Preposition / prompt"),
                               QStringLiteral("Your answer"),
                               QStringLiteral("Correct phrase")});
        list->setAlternatingRowColors(true);
        list->setUniformRowHeights(true);
        list->setEditTriggers(QAbstractItemView::NoEditTriggers);
        list->setColumnWidth(0, 330);
        list->setColumnWidth(1, 160);
        list->header()->setStretchLastSection(true);
        QHash<QString, QTreeWidgetItem *> groups;
        for (const IncorrectCard &card : incorrectCards_) {
            auto *group = groups.value(card.prompt.prepositionKey, nullptr);
            if (!group) {
                group = new QTreeWidgetItem(list);
                group->setText(0, QStringLiteral("%1 — %2")
                                      .arg(card.prompt.preposition,
                                           card.prompt.prepositionMeaning));
                QFont groupFont = group->font(0);
                groupFont.setBold(true);
                group->setFont(0, groupFont);
                groups.insert(card.prompt.prepositionKey, group);
            }
            auto *item = new QTreeWidgetItem(group);
            item->setText(0, QStringLiteral("%1 + %2 · %3 · %4")
                                 .arg(card.prompt.adjective, card.prompt.noun,
                                      articleTypeName(card.prompt.articleType),
                                      card.prompt.number));
            item->setText(1, card.response);
            item->setText(2, card.prompt.answer);
            item->setToolTip(0, item->text(0));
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

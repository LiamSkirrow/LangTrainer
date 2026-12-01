#include "sentenceexercisedialog.h"
#include <QDialogButtonBox>
#include <QFont>
#include <QGroupBox>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRandomGenerator>
#include <QShortcut>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <utility>

namespace {
QString normalized(const QString &text)
{
    QString answer = text.simplified().normalized(QString::NormalizationForm_C);
    if (answer.endsWith(QLatin1Char('.')))
        answer.chop(1);
    return answer.trimmed();
}
}

SentenceExerciseDialog::SentenceExerciseDialog(QVector<GermanSentenceCard> cards, QWidget *parent)
    : QDialog(parent), cards_(std::move(cards))
{
    setWindowTitle("German Sentence Construction");
    resize(750, 560);
    setMinimumSize(540, 490);
    for (int i = cards_.size() - 1; i > 0; --i)
        cards_.swapItemsAt(i, QRandomGenerator::global()->bounded(i + 1));
    auto *layout = new QVBoxLayout(this);
    auto *progressRow = new QHBoxLayout;
    progress_ = new QLabel;
    queue_ = new QLabel;
    progressRow->addWidget(progress_);
    progressRow->addStretch();
    progressRow->addWidget(queue_);
    layout->addLayout(progressRow);
    auto *group = new QGroupBox("Translate into German");
    auto *fields = new QVBoxLayout(group);
    english_ = new QLabel;
    english_->setTextFormat(Qt::PlainText);
    english_->setWordWrap(true);
    QFont promptFont = english_->font();
    promptFont.setPointSize(promptFont.pointSize() + 2);
    english_->setFont(promptFont);
    fields->addWidget(english_);
    layout->addWidget(group);
    auto *hint = new QLabel("Type the full German sentence, including capitals, umlauts, and commas. The final full stop is optional.");
    hint->setWordWrap(true);
    layout->addWidget(hint);
    answer_ = new QPlainTextEdit;
    answer_->setPlaceholderText("Write the German sentence here...");
    answer_->setFixedHeight(90);
    layout->addWidget(answer_);
    keyboard_ = new QWidget;
    auto *keys = new QHBoxLayout(keyboard_);
    keys->setContentsMargins(0, 0, 0, 0);
    keys->addWidget(new QLabel("Insert:"));
    for (const QChar letter : QStringLiteral("äöüÄÖÜß")) {
        auto *key = new QToolButton;
        key->setText(QString(letter));
        key->setFixedWidth(34);
        keys->addWidget(key);
        connect(key, &QToolButton::clicked, this, [this, letter] {
            answer_->insertPlainText(QString(letter));
            answer_->setFocus();
        });
    }
    keys->addStretch();
    layout->addWidget(keyboard_);
    feedback_ = new QLabel;
    feedback_->setTextFormat(Qt::PlainText);
    feedback_->setWordWrap(true);
    feedback_->setMinimumHeight(feedback_->fontMetrics().height() * 2);
    layout->addWidget(feedback_);
    score_ = new QLabel;
    layout->addWidget(score_);
    auto *row = new QHBoxLayout;
    check_ = new QPushButton("Check answer");
    show_ = new QPushButton("Show answer");
    override_ = new QPushButton("Count as correct");
    next_ = new QPushButton("Next question");
    auto *finish = new QPushButton("Finish");
    row->addWidget(check_);
    row->addWidget(show_);
    row->addWidget(override_);
    row->addWidget(next_);
    row->addStretch();
    row->addWidget(finish);
    layout->addLayout(row);
    connect(answer_, &QPlainTextEdit::textChanged, this, [this] {
        check_->setEnabled(answer_->isEnabled() && !answer_->toPlainText().trimmed().isEmpty());
    });
    connect(check_, &QPushButton::clicked, this, [this] { checkAnswer(); });
    connect(show_, &QPushButton::clicked, this, [this] { revealAnswer(); });
    connect(override_, &QPushButton::clicked, this, [this] { countAsCorrect(); });
    connect(next_, &QPushButton::clicked, this, [this] {
        ++index_;
        if (index_ == cards_.size()) finishSession();
        else showQuestion();
    });
    connect(finish, &QPushButton::clicked, this, [this] { finishSession(); });
    auto *submit = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_Return), this);
    connect(submit, &QShortcut::activated, this, [this] {
        if (check_->isEnabled()) checkAnswer();
    });
    if (!cards_.isEmpty()) showQuestion();
}

void SentenceExerciseDialog::showQuestion()
{
    const auto &card = cards_.at(index_);
    progress_->setText(QStringLiteral("Card %1 of %2").arg(index_ + 1).arg(cards_.size()));
    queue_->setText(QStringLiteral("Waiting in queue: %1").arg(cards_.size() - index_ - 1));
    english_->setText(card.english);
    answer_->clear();
    answer_->setEnabled(true);
    keyboard_->setEnabled(true);
    feedback_->clear();
    currentWrong_ = false;
    check_->setEnabled(false);
    show_->setEnabled(true);
    override_->setEnabled(false);
    next_->setEnabled(false);
    next_->setText(index_ + 1 == cards_.size() ? QStringLiteral("View summary")
                                               : QStringLiteral("Next question"));
    check_->setDefault(true);
    next_->setDefault(false);
    updateScore();
    answer_->setFocus();
}

void SentenceExerciseDialog::checkAnswer()
{
    const QString response = answer_->toPlainText().trimmed();
    if (response.isEmpty()) return;
    ++attempted_;
    const auto &card = cards_.at(index_);
    bool correct = false;
    for (const QString &accepted : card.answers)
        if (normalized(response) == normalized(accepted)) { correct = true; break; }
    if (correct) ++correct_;
    else { incorrect_.append({card, response}); currentWrong_ = true; }
    feedback_->setText(QStringLiteral("%1 %2")
        .arg(correct ? QStringLiteral("Correct! Example answer:")
                     : QStringLiteral("Stored answer:"), card.answers.first()));
    answer_->setEnabled(false);
    keyboard_->setEnabled(false);
    check_->setEnabled(false);
    show_->setEnabled(false);
    override_->setEnabled(!correct);
    next_->setEnabled(true);
    check_->setDefault(false);
    next_->setDefault(true);
    next_->setFocus();
    updateScore();
}

void SentenceExerciseDialog::revealAnswer()
{
    ++skipped_;
    feedback_->setText(QStringLiteral("Example answer: %1").arg(cards_.at(index_).answers.first()));
    answer_->setEnabled(false);
    keyboard_->setEnabled(false);
    check_->setEnabled(false);
    show_->setEnabled(false);
    override_->setEnabled(false);
    next_->setEnabled(true);
    next_->setDefault(true);
    next_->setFocus();
    updateScore();
}

void SentenceExerciseDialog::countAsCorrect()
{
    if (!currentWrong_) return;
    currentWrong_ = false;
    ++correct_;
    incorrect_.removeLast();
    override_->setEnabled(false);
    feedback_->setText(QStringLiteral("Counted as correct. Example answer: %1")
                           .arg(cards_.at(index_).answers.first()));
    updateScore();
}

void SentenceExerciseDialog::updateScore()
{
    score_->setText(QStringLiteral("Correct: %1 / %2 tried    Skipped: %3")
                        .arg(correct_).arg(attempted_).arg(skipped_));
}

void SentenceExerciseDialog::finishSession()
{
    QDialog summary(this);
    summary.setWindowTitle("Session summary");
    summary.resize(820, 440);
    auto *layout = new QVBoxLayout(&summary);
    auto *heading = new QLabel("German sentences — session summary");
    QFont font = heading->font();
    font.setBold(true);
    heading->setFont(font);
    layout->addWidget(heading);
    auto *stats = new QLabel(QStringLiteral(
        "Correct: %1 of %2 attempted    Incorrect: %3    Skipped: %4    Unseen: %5")
        .arg(correct_).arg(attempted_).arg(incorrect_.size())
        .arg(skipped_).arg(cards_.size() - attempted_ - skipped_));
    stats->setWordWrap(true);
    layout->addWidget(stats);
    if (incorrect_.isEmpty()) {
        layout->addWidget(new QLabel("No incorrect answers this session."));
        layout->addStretch();
    } else {
        auto *list = new QTreeWidget;
        list->setHeaderLabels({QStringLiteral("English prompt"), QStringLiteral("Your answer"),
                               QStringLiteral("Example answer")});
        list->setAlternatingRowColors(true);
        list->setEditTriggers(QAbstractItemView::NoEditTriggers);
        list->setColumnWidth(0, 260);
        list->setColumnWidth(1, 260);
        list->header()->setStretchLastSection(true);
        for (const auto &wrong : incorrect_) {
            auto *item = new QTreeWidgetItem(list);
            item->setText(0, wrong.card.english);
            item->setText(1, wrong.response);
            item->setText(2, wrong.card.answers.first());
            for (int column = 0; column < 3; ++column)
                item->setToolTip(column, item->text(column));
        }
        layout->addWidget(list);
    }
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    connect(buttons, &QDialogButtonBox::rejected, &summary, &QDialog::accept);
    layout->addWidget(buttons);
    summary.exec();
    accept();
}

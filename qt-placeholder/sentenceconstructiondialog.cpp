#include "sentenceconstructiondialog.h"
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QRandomGenerator>
#include <QRadioButton>
#include <QSettings>
#include <QVBoxLayout>

namespace {
const QVector<QPair<QString, QString>> conjunctionChoices = {
    {QStringLiteral("weil"), QStringLiteral("weil — because")},
    {QStringLiteral("dass"), QStringLiteral("dass — that")},
    {QStringLiteral("wenn"), QStringLiteral("wenn — if / when")},
    {QStringLiteral("obwohl"), QStringLiteral("obwohl — although")},
    {QStringLiteral("bevor"), QStringLiteral("bevor — before")},
    {QStringLiteral("als"), QStringLiteral("als — when (one past event)")}
};
const QVector<QPair<QString, QString>> relativeChoices = {
    {QStringLiteral("nominative:der"), QStringLiteral("Nominative — der")},
    {QStringLiteral("nominative:die"), QStringLiteral("Nominative — die")},
    {QStringLiteral("nominative:das"), QStringLiteral("Nominative — das")},
    {QStringLiteral("accusative:den"), QStringLiteral("Accusative — den")},
    {QStringLiteral("accusative:die"), QStringLiteral("Accusative — die")},
    {QStringLiteral("accusative:das"), QStringLiteral("Accusative — das")},
    {QStringLiteral("dative:dem"), QStringLiteral("Dative — dem")},
    {QStringLiteral("dative:der"), QStringLiteral("Dative — der")},
    {QStringLiteral("genitive:dessen"), QStringLiteral("Genitive — dessen")},
    {QStringLiteral("genitive:deren"), QStringLiteral("Genitive — deren")}
};

QString choiceSummary(const QSet<QString> &selected,
                      const QVector<QPair<QString, QString>> &choices)
{
    if (selected.isEmpty()) return QStringLiteral("None selected");
    if (selected.size() == choices.size())
        return QStringLiteral("All %1 selected").arg(choices.size());
    if (selected.size() == 1)
        for (const auto &choice : choices)
            if (selected.contains(choice.first)) return choice.second;
    return QStringLiteral("%1 selected").arg(selected.size());
}
} // namespace

SentenceConstructionDialog::SentenceConstructionDialog(const GermanSentenceCatalog &catalog,
                                                       const QHash<QString, QVector<GermanSentenceCard>> &generated,
                                                       QWidget *parent)
    : QDialog(parent), catalog_(catalog), generated_(generated)
{
    setWindowTitle("German Sentence Construction");
    resize(520, 580);
    setMinimumSize(460, 540);
    auto *layout = new QVBoxLayout(this);
    auto *instruction = new QLabel("Choose one focus for this session. Translate each English sentence into German.");
    instruction->setWordWrap(true);
    layout->addWidget(instruction);
    focusGroup_ = new QButtonGroup(this);
    focusGroup_->setExclusive(true);
    const auto addGroup = [this, layout](const QString &title,
                                         const QList<QPair<QString, QString>> &choices) {
        auto *group = new QGroupBox(title);
        auto *items = new QVBoxLayout(group);
        for (const auto &choice : choices) {
            auto *button = new QRadioButton(choice.second);
            button->setProperty("sentenceFocus", choice.first);
            focusGroup_->addButton(button);
            items->addWidget(button);
        }
        layout->addWidget(group);
    };
    addGroup(QStringLiteral("Tense"), {{QStringLiteral("present"), QStringLiteral("Present")},
        {QStringLiteral("simple-past"), QStringLiteral("Simple past")},
        {QStringLiteral("perfect"), QStringLiteral("Perfect")},
        {QStringLiteral("future"), QStringLiteral("Future")}});
    addGroup(QStringLiteral("Sentence type"), {{QStringLiteral("main"), QStringLiteral("Main clause")},
        {QStringLiteral("subordinate"), QStringLiteral("Subordinate clause")},
        {QStringLiteral("relative"), QStringLiteral("Relative clause")}});
    addGroup(QStringLiteral("Grammar focus"), {{QStringLiteral("pronouns"), QStringLiteral("Pronoun declension")},
        {QStringLiteral("adjectives"), QStringLiteral("Adjective agreement")}});
    auto *details = new QFormLayout;
    conjunctionLabel_ = new QLabel("Conjunctions:");
    conjunctionButton_ = new QPushButton;
    conjunctionButton_->setObjectName(QStringLiteral("sentenceConjunctions"));
    details->addRow(conjunctionLabel_, conjunctionButton_);
    relativeCaseLabel_ = new QLabel("Relative pronouns:");
    relativeButton_ = new QPushButton;
    relativeButton_->setObjectName(QStringLiteral("sentenceRelativePronouns"));
    details->addRow(relativeCaseLabel_, relativeButton_);
    sessionSize_ = new QComboBox;
    sessionSize_->setObjectName(QStringLiteral("sentenceSessionSize"));
    for (const int size : {10, 20, 30, 50, 100})
        sessionSize_->addItem(QString::number(size), size);
    sessionSize_->addItem(QStringLiteral("All available"), 0);
    details->addRow(QStringLiteral("Cards per session:"), sessionSize_);
    layout->addLayout(details);
    countLabel_ = new QLabel;
    layout->addWidget(countLabel_);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    startButton_ = buttons->addButton("Start practice", QDialogButtonBox::AcceptRole);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(startButton_, &QPushButton::clicked, this, [this] {
        QSettings settings;
        settings.setValue(QStringLiteral("German/sentences/focus"),
                          focusGroup_->checkedButton()->property("sentenceFocus").toString());
        settings.setValue(QStringLiteral("German/sentences/conjunctions"),
                          QStringList(conjunctions_.begin(), conjunctions_.end()));
        settings.setValue(QStringLiteral("German/sentences/relativePronouns"),
                          QStringList(relativePronouns_.begin(), relativePronouns_.end()));
        settings.setValue(QStringLiteral("German/sentences/sessionSize"), sessionSize_->currentData());
        accept();
    });
    layout->addWidget(buttons);
    QSettings settings;
    const QString savedFocus = settings.value(QStringLiteral("German/sentences/focus"),
                                               QStringLiteral("present")).toString();
    for (auto *button : focusGroup_->buttons())
        if (button->property("sentenceFocus").toString() == savedFocus) button->setChecked(true);
    if (!focusGroup_->checkedButton()) focusGroup_->buttons().first()->setChecked(true);
    if (settings.contains(QStringLiteral("German/sentences/conjunctions"))) {
        for (const QString &key : settings.value(QStringLiteral("German/sentences/conjunctions")).toStringList())
            for (const auto &choice : conjunctionChoices)
                if (choice.first == key) conjunctions_.insert(key);
    } else {
        const QString oldChoice = settings.value(QStringLiteral("German/sentences/conjunction")).toString();
        for (const auto &choice : conjunctionChoices)
            if (oldChoice.isEmpty() || oldChoice == choice.first) conjunctions_.insert(choice.first);
    }
    if (settings.contains(QStringLiteral("German/sentences/relativePronouns"))) {
        for (const QString &key : settings.value(QStringLiteral("German/sentences/relativePronouns")).toStringList())
            for (const auto &choice : relativeChoices)
                if (choice.first == key) relativePronouns_.insert(key);
    } else {
        const QString oldCase = settings.value(QStringLiteral("German/sentences/relativeCase")).toString();
        for (const auto &choice : relativeChoices)
            if (oldCase.isEmpty() || choice.first.startsWith(oldCase + QLatin1Char(':')))
                relativePronouns_.insert(choice.first);
    }
    const int sizeIndex = sessionSize_->findData(
        settings.value(QStringLiteral("German/sentences/sessionSize"), 30));
    if (sizeIndex >= 0) sessionSize_->setCurrentIndex(sizeIndex);
    connect(focusGroup_, &QButtonGroup::buttonToggled, this,
            [this](QAbstractButton *, bool) { updateSelection(); });
    connect(conjunctionButton_, &QPushButton::clicked, this, [this] {
        editSelection(QStringLiteral("Choose conjunctions"), conjunctionChoices, conjunctions_);
    });
    connect(relativeButton_, &QPushButton::clicked, this, [this] {
        editSelection(QStringLiteral("Choose relative pronouns"), relativeChoices, relativePronouns_);
    });
    connect(sessionSize_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) { updateSelection(); });
    updateSelection();
}

void SentenceConstructionDialog::editSelection(
    const QString &title, const QVector<QPair<QString, QString>> &choices,
    QSet<QString> &selected)
{
    QDialog chooser(this);
    chooser.setWindowTitle(title);
    auto *layout = new QVBoxLayout(&chooser);
    auto *instruction = new QLabel(QStringLiteral("Select one or more for the next session."));
    layout->addWidget(instruction);
    QVector<QCheckBox *> boxes;
    for (const auto &choice : choices) {
        auto *box = new QCheckBox(choice.second);
        box->setObjectName(choice.first);
        box->setChecked(selected.contains(choice.first));
        layout->addWidget(box);
        boxes.append(box);
    }
    auto *selectionRow = new QHBoxLayout;
    auto *selectAll = new QPushButton(QStringLiteral("Select all"));
    auto *clear = new QPushButton(QStringLiteral("Clear"));
    selectionRow->addWidget(selectAll);
    selectionRow->addWidget(clear);
    selectionRow->addStretch();
    layout->addLayout(selectionRow);
    connect(selectAll, &QPushButton::clicked, &chooser, [boxes] {
        for (auto *box : boxes) box->setChecked(true);
    });
    connect(clear, &QPushButton::clicked, &chooser, [boxes] {
        for (auto *box : boxes) box->setChecked(false);
    });
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, &chooser, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &chooser, &QDialog::reject);
    layout->addWidget(buttons);
    if (chooser.exec() != QDialog::Accepted) return;
    selected.clear();
    for (int i = 0; i < choices.size(); ++i)
        if (boxes.at(i)->isChecked()) selected.insert(choices.at(i).first);
    updateSelection();
}

QVector<GermanSentenceCard> SentenceConstructionDialog::selectedCards() const
{
    const auto *button = focusGroup_->checkedButton();
    if (!button) return {};
    const QString focus = button->property("sentenceFocus").toString();
    if (generated_.contains(focus)) return generated_.value(focus);
    if (focus != QLatin1String("subordinate") && focus != QLatin1String("relative"))
        return catalog_.matching(focus);
    QVector<GermanSentenceCard> cards;
    for (const auto &card : catalog_.cards) {
        if (card.focus != focus) continue;
        if (focus == QLatin1String("subordinate") && conjunctions_.contains(card.detail))
            cards.append(card);
        if (focus == QLatin1String("relative") &&
            relativePronouns_.contains(card.detail + QLatin1Char(':') + card.relativePronoun))
            cards.append(card);
    }
    return cards;
}

QVector<GermanSentenceCard> SentenceConstructionDialog::sessionCards() const
{
    auto cards = selectedCards();
    const int requested = sessionSize_->currentData().toInt();
    if (requested > 0 && requested < cards.size()) {
        for (int i = cards.size() - 1; i > 0; --i)
            cards.swapItemsAt(i, QRandomGenerator::global()->bounded(i + 1));
        const QString focus = focusGroup_->checkedButton()->property("sentenceFocus").toString();
        if (focus == QLatin1String("subordinate") || focus == QLatin1String("relative")) {
            QSet<QString> groups;
            QSet<int> picked;
            QVector<GermanSentenceCard> chosen;
            for (int i = 0; i < cards.size() && chosen.size() < requested; ++i) {
                const auto &card = cards.at(i);
                const QString key = focus == QLatin1String("subordinate")
                    ? card.detail : card.detail + QLatin1Char(':') + card.relativePronoun;
                if (groups.contains(key)) continue;
                groups.insert(key);
                picked.insert(i);
                chosen.append(card);
            }
            for (int i = 0; i < cards.size() && chosen.size() < requested; ++i)
                if (!picked.contains(i)) chosen.append(cards.at(i));
            return chosen;
        }
        cards.resize(requested);
    }
    return cards;
}

void SentenceConstructionDialog::updateSelection()
{
    const QString focus = focusGroup_->checkedButton()
        ? focusGroup_->checkedButton()->property("sentenceFocus").toString() : QString();
    const bool subordinate = focus == QLatin1String("subordinate");
    const bool relative = focus == QLatin1String("relative");
    conjunctionLabel_->setVisible(subordinate);
    conjunctionButton_->setVisible(subordinate);
    relativeCaseLabel_->setVisible(relative);
    relativeButton_->setVisible(relative);
    conjunctionButton_->setText(choiceSummary(conjunctions_, conjunctionChoices));
    relativeButton_->setText(choiceSummary(relativePronouns_, relativeChoices));
    const int count = selectedCards().size();
    const int requested = sessionSize_->currentData().toInt();
    const int sessionCount = requested > 0 ? qMin(requested, count) : count;
    countLabel_->setText(QStringLiteral("%1 cards available; %2 in this session.")
                             .arg(count).arg(sessionCount));
    startButton_->setEnabled(count > 0);
}

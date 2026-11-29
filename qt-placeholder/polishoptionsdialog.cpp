#include "polishoptionsdialog.h"
#include "polishadjectivedata.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSettings>
#include <QVBoxLayout>

namespace {
const QStringList cases = {QStringLiteral("nominative"), QStringLiteral("genitive"),
    QStringLiteral("dative"), QStringLiteral("accusative"), QStringLiteral("instrumental"),
    QStringLiteral("locative"), QStringLiteral("vocative")};
const QStringList numbers = {QStringLiteral("singular"), QStringLiteral("plural")};
const QStringList nounClasses = {QStringLiteral("m_personal"), QStringLiteral("m_animate"),
    QStringLiteral("m_inanimate"), QStringLiteral("f"), QStringLiteral("n")};
}

PolishOptionsDialog::PolishOptionsDialog(bool prepositionMode, QWidget *parent)
    : QDialog(parent), prepositionMode_(prepositionMode),
      settingsPrefix_(prepositionMode ? QStringLiteral("Polish/prepositionPhrases/")
                                     : QStringLiteral("Polish/adjectiveDeclension/"))
{
    setWindowTitle(prepositionMode ? QStringLiteral("Choose Polish phrase targets")
                                   : QStringLiteral("Choose Polish adjective targets"));
    resize(530, prepositionMode ? 270 : 570);
    auto *layout = new QVBoxLayout(this);
    auto *instruction = new QLabel(prepositionMode
        ? QStringLiteral("The preposition determines the case. Type the preposition, declined adjective, and declined noun.")
        : QStringLiteral("Choose cases, numbers, and noun types. Type the declined adjective only."));
    instruction->setWordWrap(true);
    layout->addWidget(instruction);

    if (!prepositionMode_) {
        auto *filters = new QHBoxLayout;
        auto *caseGroup = new QGroupBox("Cases");
        auto *caseLayout = new QVBoxLayout(caseGroup);
        QStringList caseLabels;
        for (const QString &caseKey : cases) caseLabels.append(caseName(caseKey));
        addChecks(caseLayout, settingsPrefix_ + QStringLiteral("cases"), cases, caseLabels, caseBoxes_);
        filters->addWidget(caseGroup);
        auto *classGroup = new QGroupBox("Noun types");
        auto *classLayout = new QVBoxLayout(classGroup);
        QStringList classLabels;
        for (const QString &nounClass : nounClasses)
            classLabels.append(polishNounClassName(nounClass));
        addChecks(classLayout, settingsPrefix_ + QStringLiteral("nounClasses"), nounClasses,
                  classLabels, classBoxes_);
        filters->addWidget(classGroup);
        layout->addLayout(filters);
    }
    auto *numberGroup = new QGroupBox("Number");
    auto *numberLayout = new QHBoxLayout(numberGroup);
    QSettings settings;
    const QString numberKey = settingsPrefix_ + QStringLiteral("numbers");
    const bool hasSavedNumbers = settings.contains(numberKey);
    const QStringList savedNumbers = settings.value(numberKey).toStringList();
    for (int i = 0; i < numbers.size(); ++i) {
        auto *box = new QCheckBox(i == 0 ? QStringLiteral("Singular") : QStringLiteral("Plural"));
        box->setChecked(!hasSavedNumbers || savedNumbers.contains(numbers.at(i)));
        numberBoxes_.insert(numbers.at(i), box);
        numberLayout->addWidget(box);
        connect(box, &QCheckBox::toggled, this, [this] { updateStart(); });
    }
    numberLayout->addStretch();
    layout->addWidget(numberGroup);

    auto *sessionRow = new QHBoxLayout;
    sessionRow->addWidget(new QLabel("Cards this session:"));
    sessionLimit_ = new QComboBox;
    sessionLimit_->addItem("30 cards", 30);
    sessionLimit_->addItem("60 cards", 60);
    sessionLimit_->addItem("100 cards", 100);
    const int savedLimit = settings.value(settingsPrefix_ + QStringLiteral("sessionLimit"), 30).toInt();
    const int index = sessionLimit_->findData(savedLimit);
    sessionLimit_->setCurrentIndex(index >= 0 ? index : 0);
    sessionRow->addWidget(sessionLimit_);
    sessionRow->addStretch();
    layout->addLayout(sessionRow);
    layout->addStretch();
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    startButton_ = buttons->addButton("Start practice", QDialogButtonBox::AcceptRole);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(startButton_, &QPushButton::clicked, this, [this] {
        const PolishExerciseOptions chosen = options();
        QSettings settings;
        settings.setValue(settingsPrefix_ + QStringLiteral("cases"), chosen.cases);
        settings.setValue(settingsPrefix_ + QStringLiteral("numbers"), chosen.numbers);
        settings.setValue(settingsPrefix_ + QStringLiteral("nounClasses"), chosen.nounClasses);
        settings.setValue(settingsPrefix_ + QStringLiteral("sessionLimit"), chosen.sessionLimit);
        accept();
    });
    layout->addWidget(buttons);
    updateStart();
}

void PolishOptionsDialog::addChecks(QVBoxLayout *layout, const QString &setting,
                                    const QStringList &keys, const QStringList &labels,
                                    QHash<QString, QCheckBox *> &boxes)
{
    QSettings settings;
    const bool hasSaved = settings.contains(setting);
    const QStringList saved = settings.value(setting).toStringList();
    for (int i = 0; i < keys.size(); ++i) {
        auto *box = new QCheckBox(labels.at(i));
        box->setChecked(!hasSaved || saved.contains(keys.at(i)));
        boxes.insert(keys.at(i), box);
        layout->addWidget(box);
        connect(box, &QCheckBox::toggled, this, [this] { updateStart(); });
    }
}

QStringList PolishOptionsDialog::checked(const QStringList &keys,
                                         const QHash<QString, QCheckBox *> &boxes) const
{
    QStringList result;
    for (const QString &key : keys)
        if (boxes.contains(key) && boxes.value(key)->isChecked()) result.append(key);
    return result;
}

PolishExerciseOptions PolishOptionsDialog::options() const
{
    PolishExerciseOptions chosen;
    chosen.cases = prepositionMode_ ? cases : checked(cases, caseBoxes_);
    chosen.numbers = checked(numbers, numberBoxes_);
    chosen.nounClasses = prepositionMode_ ? nounClasses : checked(nounClasses, classBoxes_);
    chosen.sessionLimit = sessionLimit_->currentData().toInt();
    return chosen;
}

void PolishOptionsDialog::updateStart()
{
    const PolishExerciseOptions chosen = options();
    startButton_->setEnabled(!chosen.cases.isEmpty() && !chosen.numbers.isEmpty() &&
                             !chosen.nounClasses.isEmpty());
}

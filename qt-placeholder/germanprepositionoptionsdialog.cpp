#include "germanprepositionoptionsdialog.h"
#include "packdata.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSet>
#include <QSettings>
#include <QVBoxLayout>

namespace {
const QString settingsPrefix = QStringLiteral("de-DE/prepositionPhrases/");
QStringList articleTypes() { return packMorphologyList(QStringLiteral("de-DE"),
    {QStringLiteral("preposition_article_choices")}); }
QStringList numbers() { return packFormValues(QStringLiteral("de-DE"),
    QStringLiteral("noun"), QStringLiteral("number")); }
}

GermanPrepositionOptionsDialog::GermanPrepositionOptionsDialog(
    int nounCount, int adjectiveCount, int prepositionCount, QWidget *parent)
    : QDialog(parent), nounCount_(nounCount), adjectiveCount_(adjectiveCount),
      prepositionCount_(prepositionCount)
{
    setWindowTitle("Choose German preposition targets");
    resize(510, 460);
    setMinimumSize(420, 390);
    auto *layout = new QVBoxLayout(this);
    auto *instruction = new QLabel(
        "Choose article types and noun numbers. The preposition determines the case; "
        "you will type the preposition, article, adjective, and noun.");
    instruction->setWordWrap(true);
    layout->addWidget(instruction);

    auto *filters = new QHBoxLayout;
    auto *articles = new QGroupBox("Article type");
    auto *articleLayout = new QVBoxLayout(articles);
    QStringList articleLabels;
    for (const QString &type : articleTypes())
        articleLabels.append(packFeatureLabel(QStringLiteral("de-DE"),
            QStringLiteral("preposition_article_choice"), type));
    addChecks(articleLayout, settingsPrefix + QStringLiteral("articleTypes"), articleTypes(),
              articleLabels, articleBoxes_);
    filters->addWidget(articles);

    auto *numberGroup = new QGroupBox("Number");
    auto *numberLayout = new QVBoxLayout(numberGroup);
    QStringList numberLabels;
    for (const QString &number : numbers())
        numberLabels.append(packFeatureLabel(QStringLiteral("de-DE"),
            QStringLiteral("number"), number));
    addChecks(numberLayout, settingsPrefix + QStringLiteral("numbers"), numbers(),
              numberLabels, numberBoxes_);
    filters->addWidget(numberGroup);
    layout->addLayout(filters);

    auto *note = new QLabel(
        "Write prepositions and articles as separate words (for example, in dem, not im). "
        "Indefinite ein/eine has no plural form. Some article-free singular combinations "
        "are morphology prompts rather than natural phrases.");
    note->setWordWrap(true);
    layout->addWidget(note);

    auto *sessionRow = new QHBoxLayout;
    sessionRow->addWidget(new QLabel("Cards this session:"));
    sessionLimit_ = new QComboBox;
    sessionLimit_->addItem("30 cards", 30);
    sessionLimit_->addItem("60 cards", 60);
    sessionLimit_->addItem("100 cards", 100);
    QSettings settings;
    const int savedLimit = settings.value(settingsPrefix + QStringLiteral("sessionLimit"), 30).toInt();
    const int savedIndex = sessionLimit_->findData(savedLimit);
    sessionLimit_->setCurrentIndex(savedIndex >= 0 ? savedIndex : 0);
    sessionRow->addWidget(sessionLimit_);
    sessionRow->addStretch();
    layout->addLayout(sessionRow);

    countLabel_ = new QLabel;
    countLabel_->setWordWrap(true);
    layout->addWidget(countLabel_);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    startButton_ = buttons->addButton("Start practice", QDialogButtonBox::AcceptRole);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(startButton_, &QPushButton::clicked, this, [this] {
        const GermanPrepositionOptions chosen = options();
        QSettings settings;
        settings.setValue(settingsPrefix + QStringLiteral("articleTypes"), chosen.articleTypes);
        settings.setValue(settingsPrefix + QStringLiteral("numbers"), chosen.numbers);
        settings.setValue(settingsPrefix + QStringLiteral("sessionLimit"), chosen.sessionLimit);
        accept();
    });
    connect(sessionLimit_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) { updateCount(); });
    layout->addWidget(buttons);
    updateCount();
}

void GermanPrepositionOptionsDialog::addChecks(
    QVBoxLayout *layout, const QString &setting, const QStringList &keys,
    const QStringList &labels, QHash<QString, QCheckBox *> &destination)
{
    QSettings settings;
    const bool hasSaved = settings.contains(setting);
    QSet<QString> saved;
    for (const QString &value : settings.value(setting).toStringList()) saved.insert(value);
    for (int i = 0; i < keys.size(); ++i) {
        auto *box = new QCheckBox(labels.at(i));
        box->setChecked(!hasSaved || saved.contains(keys.at(i)));
        destination.insert(keys.at(i), box);
        layout->addWidget(box);
        connect(box, &QCheckBox::toggled, this, [this] { updateCount(); });
    }
}

QStringList GermanPrepositionOptionsDialog::checked(
    const QStringList &keys, const QHash<QString, QCheckBox *> &boxes) const
{
    QStringList result;
    for (const QString &key : keys)
        if (boxes.value(key)->isChecked()) result.append(key);
    return result;
}

GermanPrepositionOptions GermanPrepositionOptionsDialog::options() const
{
    GermanPrepositionOptions chosen;
    chosen.articleTypes = checked(articleTypes(), articleBoxes_);
    chosen.numbers = checked(numbers(), numberBoxes_);
    chosen.sessionLimit = sessionLimit_->currentData().toInt();
    return chosen;
}

void GermanPrepositionOptionsDialog::updateCount()
{
    const GermanPrepositionOptions chosen = options();
    int combinations = 0;
    for (const QString &articleType : chosen.articleTypes)
        for (const QString &number : chosen.numbers)
            if (articleType != QLatin1String("indefinite") || number == QLatin1String("singular"))
                ++combinations;
    const int possible = prepositionCount_ * qMax(nounCount_, adjectiveCount_) * combinations;
    countLabel_->setText(possible > 0
        ? QStringLiteral("%1 possible prompts; %2 cards in this session.")
              .arg(possible).arg(qMin(possible, chosen.sessionLimit))
        : QStringLiteral("No cards match these article and number choices."));
    startButton_->setEnabled(possible > 0);
}

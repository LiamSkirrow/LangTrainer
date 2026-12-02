#include "addworddialog.h"

#include "adjectivedata.h"
#include "noundata.h"
#include "polishadjectivedata.h"
#include "pronoundata.h"
#include "verbdata.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

AddWordDialog::AddWordDialog(const QString &defaultLanguage, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("Add vocabulary"));
    resize(760, 720);
    setMinimumSize(580, 500);
    auto *layout = new QVBoxLayout(this);
    auto *intro = new QLabel(QStringLiteral(
        "Add a word to the local vocabulary. Every required form must be completed before saving."));
    intro->setWordWrap(true);
    layout->addWidget(intro);

    auto *fields = new QFormLayout;
    language_ = new QComboBox;
    language_->addItems({QStringLiteral("Spanish"), QStringLiteral("Russian"),
                         QStringLiteral("German"), QStringLiteral("Polish")});
    const int defaultIndex = language_->findText(defaultLanguage);
    if (defaultIndex >= 0) language_->setCurrentIndex(defaultIndex);
    fields->addRow(QStringLiteral("Language:"), language_);
    type_ = new QComboBox;
    fields->addRow(QStringLiteral("Word type:"), type_);
    lemma_ = new QLineEdit;
    fields->addRow(QStringLiteral("Dictionary form:"), lemma_);
    english_ = new QLineEdit;
    fields->addRow(QStringLiteral("English meaning:"), english_);
    family_ = new QComboBox;
    family_->addItem(QStringLiteral("Personal"), QStringLiteral("personal"));
    family_->addItem(QStringLiteral("Possessive"), QStringLiteral("possessive"));
    familyLabel_ = new QLabel(QStringLiteral("Pronoun family:"));
    fields->addRow(familyLabel_, family_);
    gender_ = new QComboBox;
    gender_->addItem(QStringLiteral("Masculine"), QStringLiteral("m"));
    gender_->addItem(QStringLiteral("Feminine"), QStringLiteral("f"));
    gender_->addItem(QStringLiteral("Neuter"), QStringLiteral("n"));
    genderLabel_ = new QLabel(QStringLiteral("Gender:"));
    fields->addRow(genderLabel_, gender_);
    nounClass_ = new QComboBox;
    for (const QString &value : {QStringLiteral("m_personal"), QStringLiteral("m_animate"),
                                 QStringLiteral("m_inanimate"), QStringLiteral("f"), QStringLiteral("n")})
        nounClass_->addItem(polishNounClassName(value), value);
    classLabel_ = new QLabel(QStringLiteral("Noun class:"));
    fields->addRow(classLabel_, nounClass_);
    stem_ = new QLineEdit;
    stem_->setPlaceholderText(QStringLiteral("Usually the dictionary form"));
    stemLabel_ = new QLabel(QStringLiteral("Adjective stem:"));
    fields->addRow(stemLabel_, stem_);
    source_ = new QComboBox;
    source_->addItem(QStringLiteral("Offline suggestions"), QStringLiteral("offline"));
    source_->addItem(QStringLiteral("Online lookup (planned)"), QStringLiteral("online"));
    fields->addRow(QStringLiteral("Autocomplete:"), source_);
    layout->addLayout(fields);

    sourceHint_ = new QLabel;
    sourceHint_->setWordWrap(true);
    layout->addWidget(sourceHint_);
    formHint_ = new QLabel;
    formHint_->setWordWrap(true);
    layout->addWidget(formHint_);
    forms_ = new QTableWidget;
    forms_->setColumnCount(2);
    forms_->setHorizontalHeaderLabels({QStringLiteral("Required form"), QStringLiteral("Answer")});
    forms_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    forms_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    forms_->setAlternatingRowColors(true);
    layout->addWidget(forms_, 1);
    suggest_ = new QPushButton(QStringLiteral("Fill predictable forms"));
    layout->addWidget(suggest_);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &AddWordDialog::saveWord);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(language_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &AddWordDialog::updateTypes);
    connect(type_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &AddWordDialog::updateFields);
    connect(family_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &AddWordDialog::updateForms);
    connect(source_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this] {
        const bool offline = source_->currentData() == QLatin1String("offline");
        suggest_->setEnabled(offline);
        sourceHint_->setText(offline
            ? QStringLiteral("Local suggestions fill only predictable forms. Review every answer before saving.")
            : QStringLiteral("Online grammar lookup is planned for a future update. Enter the forms manually for now."));
    });
    connect(suggest_, &QPushButton::clicked, this, &AddWordDialog::suggestForms);
    updateTypes();
    sourceHint_->setText(QStringLiteral(
        "Local suggestions fill only predictable forms. Review every answer before saving."));
}

void AddWordDialog::updateTypes()
{
    type_->blockSignals(true);
    type_->clear();
    type_->addItem(QStringLiteral("Verb"), QStringLiteral("verb"));
    if (language_->currentText() != QLatin1String("Spanish"))
        type_->addItem(QStringLiteral("Noun"), QStringLiteral("noun"));
    if (language_->currentText() == QLatin1String("German") ||
        language_->currentText() == QLatin1String("Polish"))
        type_->addItem(QStringLiteral("Adjective"), QStringLiteral("adjective"));
    if (language_->currentText() == QLatin1String("German"))
        type_->addItem(QStringLiteral("Pronoun"), QStringLiteral("pronoun"));
    type_->blockSignals(false);
    updateFields();
}

void AddWordDialog::updateFields()
{
    const QString language = language_->currentText();
    const QString type = type_->currentData().toString();
    const bool noun = type == QLatin1String("noun");
    const bool pronoun = type == QLatin1String("pronoun");
    const bool germanAdjective = language == QLatin1String("German") &&
                                  type == QLatin1String("adjective");
    for (QWidget *widget : {static_cast<QWidget *>(family_), static_cast<QWidget *>(familyLabel_)}) widget->setVisible(pronoun);
    for (QWidget *widget : {static_cast<QWidget *>(gender_), static_cast<QWidget *>(genderLabel_)})
        widget->setVisible(noun && language != QLatin1String("Polish"));
    for (QWidget *widget : {static_cast<QWidget *>(nounClass_), static_cast<QWidget *>(classLabel_)})
        widget->setVisible(noun && language == QLatin1String("Polish"));
    for (QWidget *widget : {static_cast<QWidget *>(stem_), static_cast<QWidget *>(stemLabel_)})
        widget->setVisible(germanAdjective);
    formHint_->setText(noun && language == QLatin1String("German")
        ? QStringLiteral("German noun answers include the definite article and capitalized noun, for example “der Mann”.")
        : noun ? QStringLiteral("Enter the declined noun alone in each case and number.")
        : pronoun ? QStringLiteral("Enter one accepted form for each case and use.")
        : germanAdjective ? QStringLiteral("The stem and endings generate editable suggestions for all article patterns.")
        : QStringLiteral("Enter exactly what should be accepted as the answer for each card."));
    updateForms();
}

QStringList AddWordDialog::expectedKeys(QString &error) const
{
    QStringList keys;
    const QString language = language_->currentText();
    const QString part = type_->currentData().toString();
    if (part == QLatin1String("verb")) {
        VerbCatalog catalog;
        if (!loadVerbCatalog(language, catalog, error)) return {};
        for (const QString &tense : catalog.tenses)
            for (const QString &subject : catalog.subjectsForTense(tense))
                keys.append(QStringLiteral("Verbs-%1-%2").arg(tense, subject));
    } else if (part == QLatin1String("noun")) {
        NounCatalog catalog;
        if (!loadNounCatalog(language, catalog, error)) return {};
        for (const QString &number : catalog.numbers)
            for (const QString &caseKey : catalog.cases)
                keys.append(number + QLatin1Char('-') + caseKey);
    } else if (part == QLatin1String("pronoun")) {
        PronounCatalog catalog;
        if (!loadGermanPronounCatalog(catalog, error)) return {};
        if (family_->currentData() == QLatin1String("personal")) {
            for (const QString &caseKey : catalog.cases)
                keys.append(QStringLiteral("personal-%1").arg(caseKey));
        } else {
            for (const QString &use : {QStringLiteral("before"), QStringLiteral("alone")})
                for (const QString &referent : {QStringLiteral("m"), QStringLiteral("f"),
                                                QStringLiteral("n"), QStringLiteral("pl")})
                    for (const QString &caseKey : catalog.cases)
                        keys.append(QStringLiteral("%1-%2-%3").arg(use, referent, caseKey));
        }
    } else if (language == QLatin1String("German")) {
        for (const QString &pattern : adjectivePatterns())
            for (const QString &caseKey : {QStringLiteral("nominative"), QStringLiteral("accusative"),
                                           QStringLiteral("dative"), QStringLiteral("genitive")})
                for (const QString &referent : adjectiveReferents())
                    keys.append(pattern + QLatin1Char('-') + caseKey + QLatin1Char('-') + referent);
    } else if (language == QLatin1String("Polish")) {
        NounCatalog catalog;
        if (!loadNounCatalog(language, catalog, error)) return {};
        for (const QString &number : catalog.numbers)
            for (const QString &caseKey : catalog.cases) {
                const QStringList classes = number == QLatin1String("plural")
                    ? QStringList{QStringLiteral("m_personal"), QStringLiteral("other")}
                    : QStringList{QStringLiteral("m_animate"), QStringLiteral("m_inanimate"),
                                  QStringLiteral("f"), QStringLiteral("n")};
                for (const QString &nounClass : classes)
                    keys.append(number + QLatin1Char('-') + caseKey + QLatin1Char('-') + nounClass);
            }
    }
    return keys;
}

void AddWordDialog::updateForms()
{
    QString error;
    keys_ = expectedKeys(error);
    if (!error.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("Vocabulary unavailable"), error);
        return;
    }
    forms_->setRowCount(keys_.size());
    for (int row = 0; row < keys_.size(); ++row) {
        QString displayKey = keys_.at(row);
        auto *label = new QTableWidgetItem(displayKey.replace(QLatin1Char('-'), QLatin1Char(' ')));
        label->setFlags(label->flags() & ~Qt::ItemIsEditable);
        forms_->setItem(row, 0, label);
        forms_->setItem(row, 1, new QTableWidgetItem);
    }
}

QString AddWordDialog::detail() const
{
    const QString language = language_->currentText();
    const QString type = type_->currentData().toString();
    if (type == QLatin1String("noun")) {
        const QString gender = language == QLatin1String("Polish")
            ? nounClass_->currentData().toString().left(1) : gender_->currentData().toString();
        return language == QLatin1String("Polish")
            ? gender + QLatin1Char('|') + nounClass_->currentData().toString() : gender;
    }
    if (type == QLatin1String("pronoun")) return family_->currentData().toString();
    if (language == QLatin1String("German") && type == QLatin1String("adjective"))
        return stem_->text().trimmed();
    return {};
}

void AddWordDialog::suggestForms()
{
    const QString language = language_->currentText();
    const QString part = type_->currentData().toString();
    const QString lemma = lemma_->text().trimmed();
    if (lemma.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("Enter a word"),
                                 QStringLiteral("Enter the dictionary form first."));
        return;
    }
    if (language == QLatin1String("German") && part == QLatin1String("adjective") &&
        stem_->text().trimmed().isEmpty())
        stem_->setText(lemma);
    for (int row = 0; row < keys_.size(); ++row) {
        auto *answer = forms_->item(row, 1);
        if (!answer || !answer->text().trimmed().isEmpty()) continue;
        const QString key = keys_.at(row);
        QString suggestion;
        if (language == QLatin1String("German") && part == QLatin1String("adjective")) {
            const QStringList bits = key.split(QLatin1Char('-'));
            if (bits.size() == 3)
                suggestion = regularGermanAdjectiveForm(stem_->text().trimmed(),
                                                         bits.at(0), bits.at(1), bits.at(2));
        } else if (part == QLatin1String("noun")) {
            if (language == QLatin1String("German")) {
                const QString gender = gender_->currentData().toString();
                if (key == QLatin1String("singular-nominative") ||
                    (key == QLatin1String("singular-accusative") && gender != QLatin1String("m"))) {
                    const QString article = gender == QLatin1String("m") ? QStringLiteral("der")
                        : gender == QLatin1String("f") ? QStringLiteral("die") : QStringLiteral("das");
                    suggestion = article + QLatin1Char(' ') + lemma;
                }
            } else if (key == QLatin1String("singular-nominative")) {
                suggestion = lemma;
            }
        } else if (language == QLatin1String("Spanish") && part == QLatin1String("verb") &&
                   key.startsWith(QLatin1String("Verbs-present-")) && lemma.size() > 2) {
            const QString ending = lemma.right(2);
            if (ending == QLatin1String("ar") || ending == QLatin1String("er") ||
                ending == QLatin1String("ir")) {
                const QString subject = key.mid(QStringLiteral("Verbs-present-").size());
                const QHash<QString, QString> endings = ending == QLatin1String("ar")
                    ? QHash<QString, QString>{{"1psing", "o"}, {"2pfam", "as"}, {"2ppol", "a"},
                                             {"3psing", "a"}, {"1ppl", "amos"}, {"2ppl", "an"}, {"3ppl", "an"}}
                    : QHash<QString, QString>{{"1psing", "o"}, {"2pfam", ending == QLatin1String("er") ? "es" : "es"},
                                             {"2ppol", "e"}, {"3psing", "e"},
                                             {"1ppl", ending == QLatin1String("er") ? "emos" : "imos"},
                                             {"2ppl", "en"}, {"3ppl", "en"}};
                if (endings.contains(subject)) suggestion = lemma.chopped(2) + endings.value(subject);
            }
        }
        if (!suggestion.isEmpty()) answer->setText(suggestion);
    }
}

void AddWordDialog::saveWord()
{
    CustomWord word;
    word.language = language_->currentText();
    word.part = type_->currentData().toString();
    word.lemma = lemma_->text().trimmed();
    word.english = english_->text().trimmed();
    word.detail = detail();
    if (word.lemma.isEmpty() || word.english.isEmpty() ||
        (word.language == QLatin1String("German") && word.part == QLatin1String("adjective") &&
         word.detail.isEmpty())) {
        QMessageBox::warning(this, QStringLiteral("Incomplete word"),
                             QStringLiteral("Enter the dictionary form, meaning, and required details."));
        return;
    }
    for (int row = 0; row < keys_.size(); ++row) {
        const QString answer = forms_->item(row, 1)->text().trimmed();
        if (answer.isEmpty()) {
            forms_->scrollToItem(forms_->item(row, 1));
            forms_->setCurrentCell(row, 1);
            QMessageBox::warning(this, QStringLiteral("Incomplete forms"),
                                 QStringLiteral("Fill every form before saving. The first missing form is selected."));
            return;
        }
        word.forms.insert(keys_.at(row), answer);
    }
    QString error;
    bool duplicate = false;
    if (word.part == QLatin1String("verb")) {
        VerbCatalog catalog;
        if (!loadVerbCatalog(word.language, catalog, error)) duplicate = false;
        else duplicate = catalog.verbs.contains(word.lemma);
    } else if (word.part == QLatin1String("noun")) {
        NounCatalog catalog;
        if (!loadNounCatalog(word.language, catalog, error)) duplicate = false;
        else duplicate = catalog.nouns.contains(word.lemma);
    } else if (word.part == QLatin1String("pronoun")) {
        PronounCatalog catalog;
        if (!loadGermanPronounCatalog(catalog, error)) duplicate = false;
        else duplicate = catalog.pronouns.contains(word.lemma) ||
                         catalog.lemma.values().contains(word.lemma);
    } else if (word.language == QLatin1String("German")) {
        AdjectiveCatalog catalog;
        if (!loadGermanAdjectiveCatalog(catalog, error)) duplicate = false;
        else duplicate = catalog.adjectives.contains(word.lemma);
    } else {
        PolishAdjectiveCatalog catalog;
        if (!loadPolishAdjectiveCatalog(catalog, error)) duplicate = false;
        else duplicate = catalog.adjectives.contains(word.lemma);
    }
    if (!error.isEmpty() || duplicate) {
        QMessageBox::warning(this, QStringLiteral("Could not add word"),
            !error.isEmpty() ? error : QStringLiteral("This dictionary form is already in the vocabulary."));
        return;
    }
    if (!CustomVocabulary::save(word, error)) {
        QMessageBox::warning(this, QStringLiteral("Could not save word"), error);
        return;
    }
    accept();
}

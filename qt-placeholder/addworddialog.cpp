#include "addworddialog.h"

#include "customvocab.h"
#include "packdata.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QJsonArray>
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
    language_->setObjectName(QStringLiteral("wordLanguage"));
    for (const LanguagePack &pack : discoverLanguagePacks().packs)
        language_->addItem(pack.displayName, pack.id);
    const int defaultIndex = language_->findData(defaultLanguage);
    if (defaultIndex >= 0) language_->setCurrentIndex(defaultIndex);
    fields->addRow(QStringLiteral("Language:"), language_);
    type_ = new QComboBox;
    type_->setObjectName(QStringLiteral("wordType"));
    fields->addRow(QStringLiteral("Word type:"), type_);
    lemma_ = new QLineEdit;
    lemma_->setObjectName(QStringLiteral("wordLemma"));
    fields->addRow(QStringLiteral("Dictionary form:"), lemma_);
    english_ = new QLineEdit;
    english_->setObjectName(QStringLiteral("wordMeaning"));
    fields->addRow(QStringLiteral("English meaning:"), english_);
    layout->addLayout(fields);
    metadataLayout_ = new QFormLayout;
    layout->addLayout(metadataLayout_);

    source_ = new QComboBox;
    source_->addItem(QStringLiteral("Offline suggestions"), QStringLiteral("offline"));
    source_->addItem(QStringLiteral("Online lookup (planned)"), QStringLiteral("online"));
    auto *sourceFields = new QFormLayout;
    sourceFields->addRow(QStringLiteral("Autocomplete:"), source_);
    layout->addLayout(sourceFields);
    sourceHint_ = new QLabel;
    sourceHint_->setWordWrap(true);
    layout->addWidget(sourceHint_);
    formHint_ = new QLabel;
    formHint_->setWordWrap(true);
    layout->addWidget(formHint_);
    forms_ = new QTableWidget;
    forms_->setObjectName(QStringLiteral("wordForms"));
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

QJsonObject AddWordDialog::currentPack() const
{
    for (const LanguagePack &pack : discoverLanguagePacks().packs)
        if (pack.id == language_->currentData().toString()) return pack.definition;
    return {};
}

QJsonObject AddWordDialog::currentEntry() const
{
    return WordEntry::definition(currentPack(), type_->currentData().toString());
}

void AddWordDialog::updateTypes()
{
    type_->blockSignals(true);
    type_->clear();
    const QJsonObject pack = currentPack();
    const QJsonObject entries = pack.value(QStringLiteral("word_entry")).toObject();
    const QJsonObject names = pack.value(QStringLiteral("parts_of_speech")).toObject();
    QStringList ordered;
    for (const QJsonValue &value : pack.value(QStringLiteral("modes")).toArray())
        for (const QJsonValue &part : value.toObject().value(QStringLiteral("vocabulary")).toArray()) {
            const QString id = part.toString();
            if (entries.contains(id) && !ordered.contains(id)) ordered.append(id);
        }
    for (auto it = entries.begin(); it != entries.end(); ++it)
        if (!ordered.contains(it.key())) ordered.append(it.key());
    for (const QString &part : ordered)
        type_->addItem(names.value(part).toString(part), part);
    type_->blockSignals(false);
    updateFields();
}

void AddWordDialog::updateFields()
{
    while (metadataLayout_->rowCount() > 0) metadataLayout_->removeRow(0);
    metadataWidgets_.clear();
    const QJsonObject fields = currentEntry().value(QStringLiteral("fields")).toObject();
    for (auto it = fields.begin(); it != fields.end(); ++it) {
        const QJsonObject field = it.value().toObject();
        if (field.contains(QStringLiteral("derive_from"))) continue;
        QWidget *editor = nullptr;
        const QJsonObject options = field.value(QStringLiteral("options")).toObject();
        if (!options.isEmpty()) {
            auto *choice = new QComboBox;
            for (auto option = options.begin(); option != options.end(); ++option)
                choice->addItem(option.value().toString(), option.key());
            connect(choice, QOverload<int>::of(&QComboBox::currentIndexChanged),
                    this, &AddWordDialog::updateForms);
            editor = choice;
        } else {
            auto *text = new QLineEdit;
            if (field.value(QStringLiteral("default")).toString() == QLatin1String("lemma"))
                text->setPlaceholderText(QStringLiteral("Defaults to the dictionary form"));
            editor = text;
        }
        metadataWidgets_.insert(it.key(), editor);
        metadataLayout_->addRow(field.value(QStringLiteral("label")).toString(it.key())
                                + QLatin1Char(':'), editor);
    }
    formHint_->setText(currentEntry().value(QStringLiteral("hints")).toString(
        QStringLiteral("Enter exactly what should be accepted as the answer for each card.")));
    updateForms();
}

QJsonObject AddWordDialog::metadata() const
{
    QJsonObject result;
    const QJsonObject fields = currentEntry().value(QStringLiteral("fields")).toObject();
    for (auto it = fields.begin(); it != fields.end(); ++it) {
        const QJsonObject field = it.value().toObject();
        if (field.contains(QStringLiteral("derive_from"))) continue;
        QWidget *widget = metadataWidgets_.value(it.key());
        if (auto *choice = qobject_cast<QComboBox *>(widget))
            result.insert(it.key(), choice->currentData().toString());
        else if (auto *text = qobject_cast<QLineEdit *>(widget)) {
            QString value = text->text().trimmed();
            if (value.isEmpty() && field.value(QStringLiteral("default")).toString() == QLatin1String("lemma"))
                value = lemma_->text().trimmed();
            result.insert(it.key(), value);
        }
    }
    for (auto it = fields.begin(); it != fields.end(); ++it) {
        const QJsonObject field = it.value().toObject();
        const QString source = field.value(QStringLiteral("derive_from")).toString();
        if (!source.isEmpty())
            result.insert(it.key(), field.value(QStringLiteral("values")).toObject()
                                    .value(result.value(source).toString()).toString());
    }
    return result;
}

void AddWordDialog::updateForms()
{
    QString error;
    slots_ = WordEntry::requiredSlots(currentPack(), type_->currentData().toString(), metadata(), error);
    forms_->setRowCount(slots_.size());
    for (int row = 0; row < slots_.size(); ++row) {
        auto *label = new QTableWidgetItem(slots_.at(row).label);
        label->setFlags(label->flags() & ~Qt::ItemIsEditable);
        label->setToolTip(slots_.at(row).id);
        forms_->setItem(row, 0, label);
        forms_->setItem(row, 1, new QTableWidgetItem);
    }
    if (!error.isEmpty()) formHint_->setText(error);
}

void AddWordDialog::suggestForms()
{
    const QString lemma = lemma_->text().trimmed();
    if (lemma.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("Enter a word"),
                                 QStringLiteral("Enter the dictionary form first."));
        return;
    }
    const QJsonObject pack = currentPack();
    const QJsonObject entry = currentEntry();
    const QJsonObject features = metadata();
    for (int row = 0; row < slots_.size(); ++row) {
        auto *answer = forms_->item(row, 1);
        if (!answer || !answer->text().trimmed().isEmpty()) continue;
        const QString suggestion = WordEntry::suggestion(pack, entry, features, lemma, slots_.at(row));
        if (!suggestion.isEmpty()) answer->setText(suggestion);
    }
}

void AddWordDialog::saveWord()
{
    CustomWord word;
    word.language = language_->currentData().toString();
    word.part = type_->currentData().toString();
    word.lemma = lemma_->text().trimmed();
    word.english = english_->text().trimmed();
    word.features = metadata();
    if (word.lemma.isEmpty() || word.english.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("Incomplete word"),
                             QStringLiteral("Enter the dictionary form and English meaning."));
        return;
    }
    for (int row = 0; row < slots_.size(); ++row) {
        const QString answer = forms_->item(row, 1)->text().trimmed();
        if (answer.isEmpty()) {
            forms_->scrollToItem(forms_->item(row, 1));
            forms_->setCurrentCell(row, 1);
            QMessageBox::warning(this, QStringLiteral("Incomplete forms"),
                QStringLiteral("Fill every form before saving. The first missing form is selected."));
            return;
        }
        word.forms.insert(slots_.at(row).id, {answer});
    }
    QString error;
    if (!CustomVocabulary::save(word, error)) {
        QMessageBox::warning(this, QStringLiteral("Could not save word"), error);
        return;
    }
    accept();
}

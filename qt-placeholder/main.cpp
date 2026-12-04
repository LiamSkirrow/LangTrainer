#include "verbdata.h"
#include "noundata.h"
#include "nounformsdialog.h"
#include "nounexercisedialog.h"
#include "selectiondialog.h"
#include "pronoundata.h"
#include "pronounformsdialog.h"
#include "pronounexercisedialog.h"
#include "adjectivedata.h"
#include "adjectiveformsdialog.h"
#include "adjectivetargetsdialog.h"
#include "adjectiveexercisedialog.h"
#include "germanprepositionoptionsdialog.h"
#include "germanprepositionexercisedialog.h"
#include "polishadjectivedata.h"
#include "polishadjectiveformsdialog.h"
#include "polishoptionsdialog.h"
#include "polishexercisedialog.h"
#include "sentenceconstructiondialog.h"
#include "sentenceexercisedialog.h"
#include "germansentencedata.h"
#include "germansentencegenerator.h"
#include "fluency.h"
#include "addworddialog.h"
#include "customvocab.h"
#include "packdata.h"
#include "paradigmdrill.h"
#include "packphrasedrill.h"
#include "vocabstore.h"
#include "wordentry.h"

#include <QApplication>
#include <QCheckBox>
#include <QDebug>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFont>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMainWindow>
#include <QMessageBox>
#include <QPalette>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSet>
#include <QSettings>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QWidget>
#include <algorithm>
#include <tuple>

namespace {

QPushButton *addPracticeRow(QGridLayout *layout, int row, const QString &name,
                            const QString &description, const QString &buttonText,
                            bool available)
{
    auto *nameLabel = new QLabel(name);
    QFont nameFont = nameLabel->font();
    nameFont.setBold(true);
    nameLabel->setFont(nameFont);
    layout->addWidget(nameLabel, row, 0);

    auto *descriptionLabel = new QLabel(description);
    descriptionLabel->setWordWrap(true);
    layout->addWidget(descriptionLabel, row, 1);

    auto *button = new QPushButton(buttonText);
    button->setMinimumWidth(110);
    button->setEnabled(available);
    layout->addWidget(button, row, 2);
    return button;
}

void migrateLanguageSettings(const QVector<LanguagePack> &packs)
{
    QSettings settings;
    const QStringList oldKeys = settings.allKeys();
    for (const LanguagePack &pack : packs) {
        const QString oldName = pack.definition.value(QStringLiteral("language")).toObject()
                                    .value(QStringLiteral("legacy_attempt_name")).toString();
        if (oldName.isEmpty() || oldName == pack.id) continue;
        const QString prefix = oldName + QLatin1Char('/');
        for (const QString &key : oldKeys) {
            if (!key.startsWith(prefix)) continue;
            const QString current = pack.id + key.mid(oldName.size());
            if (!settings.contains(current)) settings.setValue(current, settings.value(key));
        }
    }
}

class MainWindow : public QMainWindow {
public:
    MainWindow()
    {
        const PackDiscovery discovery = discoverLanguagePacks();
        packs_ = discovery.packs;
        migrateLanguageSettings(packs_);
        setWindowTitle("LangTrainer");
        resize(800, 660);
        setMinimumSize(650, 560);

        auto *central = new QWidget(this);
        auto *layout = new QVBoxLayout(central);
        layout->setContentsMargins(20, 18, 20, 20);
        layout->setSpacing(14);

        auto *title = new QLabel("LangTrainer");
        QFont titleFont = title->font();
        titleFont.setPointSize(titleFont.pointSize() + 5);
        titleFont.setBold(true);
        title->setFont(titleFont);
        layout->addWidget(title);
        layout->addWidget(new QLabel("Choose a language, then choose what to practise."));

        auto *languageGroup = new QGroupBox("Language");
        auto *languageLayout = new QHBoxLayout(languageGroup);
        languageLayout->addWidget(new QLabel("Language:"));

        auto *languagePicker = new QComboBox;
        languagePicker->setObjectName(QStringLiteral("languagePicker"));
        languagePicker->addItem("Select a language...");
        for (const LanguagePack &pack : packs_)
            languagePicker->addItem(pack.displayName, pack.id);
        languagePicker->setMinimumWidth(220);

        // A dedicated popup view and palette keep the choices readable on dark themes.
        languagePicker->setView(new QListView(languagePicker));
        QPalette pickerPalette = languagePicker->palette();
        pickerPalette.setColor(QPalette::Base, Qt::white);
        pickerPalette.setColor(QPalette::Button, Qt::white);
        pickerPalette.setColor(QPalette::Text, Qt::black);
        pickerPalette.setColor(QPalette::ButtonText, Qt::black);
        pickerPalette.setColor(QPalette::Highlight, QColor(45, 103, 173));
        pickerPalette.setColor(QPalette::HighlightedText, Qt::white);
        languagePicker->setPalette(pickerPalette);
        languagePicker->view()->setPalette(pickerPalette);

        languageLayout->addWidget(languagePicker);
        languageLayout->addSpacing(18);
        languageLayout->addWidget(new QLabel("Mode:"));
        auto *freeMode = new QRadioButton("Free mode");
        auto *scheduledMode = new QRadioButton("Scheduled mode");
        scheduledMode->setToolTip("Automatic vocabulary selection is coming later; choose vocabulary manually for now.");
        languageLayout->addWidget(freeMode);
        languageLayout->addWidget(scheduledMode);
        QSettings settings;
        const QString savedMode = settings.value(QStringLiteral("practiceMode"),
                                                  QStringLiteral("free")).toString();
        (savedMode == QLatin1String("scheduled") || savedMode == QLatin1String("langtrainer")
             ? scheduledMode : freeMode)->setChecked(true);
        if (savedMode == QLatin1String("langtrainer"))
            settings.setValue(QStringLiteral("practiceMode"), QStringLiteral("scheduled"));
        connect(freeMode, &QRadioButton::toggled, this, [](bool checked) {
            if (checked) QSettings().setValue(QStringLiteral("practiceMode"), QStringLiteral("free"));
        });
        connect(scheduledMode, &QRadioButton::toggled, this, [](bool checked) {
            if (checked) QSettings().setValue(QStringLiteral("practiceMode"), QStringLiteral("scheduled"));
        });
        languageLayout->addStretch();
        layout->addWidget(languageGroup);

        if (!fluency_.ready()) {
            auto *trackingWarning = new QLabel(
                QStringLiteral("Progress tracking is unavailable: %1").arg(fluency_.error()));
            trackingWarning->setWordWrap(true);
            layout->addWidget(trackingWarning);
        }
        if (!discovery.errors.isEmpty()) {
            auto *packWarning = new QLabel(QStringLiteral("Some language packs could not be loaded:\n%1")
                .arg(discovery.errors.join(QLatin1Char('\n'))));
            packWarning->setWordWrap(true);
            layout->addWidget(packWarning);
        }

        auto *selectionHint = new QLabel(packs_.isEmpty()
            ? QStringLiteral("No valid language packs were found. See the pack contract for installation paths.")
            : QStringLiteral("Select a language to see its practice modes."));
        auto *hintRow = new QHBoxLayout;
        hintRow->addWidget(selectionHint);
        hintRow->addStretch();
        auto *addWordButton = new QPushButton(QStringLiteral("Add word..."));
        hintRow->addWidget(addWordButton);
        auto *importButton = new QPushButton(QStringLiteral("Import vocab..."));
        auto *exportButton = new QPushButton(QStringLiteral("Export vocab..."));
        hintRow->addWidget(importButton);
        hintRow->addWidget(exportButton);
        layout->addLayout(hintRow);
        addWordButton->setEnabled(!packs_.isEmpty());
        importButton->setEnabled(false);
        exportButton->setEnabled(false);
        connect(addWordButton, &QPushButton::clicked, this, [this, languagePicker] {
            AddWordDialog dialog(languagePicker->currentData().toString(), this);
            dialog.exec();
        });
        connect(exportButton, &QPushButton::clicked, this, [this, languagePicker] {
            const QString language = languagePicker->currentData().toString();
            if (language.isEmpty()) return;
            bool accepted = false;
            const QString all = QStringLiteral("Pack and user-added words");
            const QString userOnly = QStringLiteral("User-added words only");
            const QString scope = QInputDialog::getItem(this, QStringLiteral("Export vocabulary"),
                QStringLiteral("Include:"), {all, userOnly}, 0, false, &accepted);
            if (!accepted) return;
            const QString fileName = QStringLiteral("%1-%2.csv")
                .arg(languagePicker->currentData().toString(),
                     scope == all ? QStringLiteral("all-vocab") : QStringLiteral("user-vocab"));
            QString path = QFileDialog::getSaveFileName(this, QStringLiteral("Export vocabulary"),
                QDir(QDir::homePath()).filePath(fileName), QStringLiteral("CSV files (*.csv)"));
            if (path.isEmpty()) return;
            if (!path.endsWith(QLatin1String(".csv"), Qt::CaseInsensitive))
                path += QStringLiteral(".csv");
            QString error;
            if (!VocabularyStore::exportLanguageCsv(language, scope == all, path, error))
                QMessageBox::warning(this, QStringLiteral("Export failed"), error);
            else QMessageBox::information(this, QStringLiteral("Export complete"),
                QStringLiteral("Vocabulary saved to %1").arg(path));
        });
        connect(importButton, &QPushButton::clicked, this, [this, languagePicker] {
            const QString language = languagePicker->currentData().toString();
            if (language.isEmpty()) return;
            const QString path = QFileDialog::getOpenFileName(this,
                QStringLiteral("Import vocabulary for %1").arg(packDisplayName(language)), QDir::homePath(),
                QStringLiteral("CSV files (*.csv)"));
            if (path.isEmpty()) return;
            int added = 0, skipped = 0;
            QString error;
            if (!VocabularyStore::importLanguageCsv(language, path, added, skipped, error))
                QMessageBox::warning(this, QStringLiteral("Import failed"), error);
            else QMessageBox::information(this, QStringLiteral("Import complete"),
                QStringLiteral("Added %1 words; %2 identical words were already present.")
                    .arg(added).arg(skipped));
        });

        auto *practiceHolder = new QWidget;
        auto *practiceLayout = new QVBoxLayout(practiceHolder);
        practiceLayout->setContentsMargins(0, 0, 0, 0);
        auto *practiceScroll = new QScrollArea;
        practiceScroll->setFrameShape(QFrame::NoFrame);
        practiceScroll->setWidgetResizable(true);
        practiceScroll->setWidget(practiceHolder);
        layout->addWidget(practiceScroll, 1);
        setCentralWidget(central);

        connect(languagePicker, QOverload<int>::of(&QComboBox::currentIndexChanged),
                this, [this, languagePicker, practiceLayout, selectionHint, addWordButton,
                       importButton, exportButton](int index) {
                    while (QLayoutItem *item = practiceLayout->takeAt(0)) {
                        delete item->widget();
                        delete item;
                    }
                    if (index <= 0 || index > packs_.size()) {
                        selectionHint->setText(QStringLiteral("Select a language to see its practice modes."));
                        addWordButton->setEnabled(!packs_.isEmpty());
                        importButton->setEnabled(false);
                        exportButton->setEnabled(false);
                        return;
                    }
                    LanguagePack pack;
                    QString error;
                    if (!loadLanguagePack(packs_.at(index - 1).filePath, pack, error)) {
                        selectionHint->setText(QStringLiteral("Cannot load this language pack: %1").arg(error));
                        addWordButton->setEnabled(false);
                        importButton->setEnabled(false);
                        exportButton->setEnabled(false);
                        return;
                    }
                    languagePicker->setItemText(index, pack.displayName);
                    practiceLayout->addWidget(createPracticeGroup(pack));
                    practiceLayout->addStretch();
                    selectionHint->setText(QStringLiteral("%1 is selected. Choose a practice mode below.")
                                               .arg(pack.displayName));
                    addWordButton->setEnabled(true);
                    importButton->setEnabled(true);
                    exportButton->setEnabled(true);
                });
    }

private:
    FluencyStore fluency_;
    QVector<LanguagePack> packs_;

    static bool isGenericVerbMode(const LanguagePack &pack, const PackMode &mode)
    {
        if (mode.engine != QLatin1String("paradigm")) return false;
        for (const QJsonValue &value : pack.definition.value(QStringLiteral("modes")).toArray()) {
            const QJsonObject declared = value.toObject();
            if (declared.value(QStringLiteral("id")).toString() != mode.id) continue;
            const QJsonArray words = declared.value(QStringLiteral("vocabulary")).toArray();
            const QJsonArray forms = declared.value(QStringLiteral("form_sets")).toArray();
            return words.size() == 1 && forms.size() == 1 &&
                   words.first().toString() == QLatin1String("verb") &&
                   forms.first().toString() == QLatin1String("verb");
        }
        return false;
    }

    QGroupBox *createPracticeGroup(const LanguagePack &pack)
    {
        auto *group = new QGroupBox(QStringLiteral("%1 practice modes").arg(pack.displayName));
        group->setObjectName(QStringLiteral("practiceGroup"));
        auto *grid = new QGridLayout(group);
        grid->setHorizontalSpacing(18);
        grid->setVerticalSpacing(13);
        grid->setColumnStretch(1, 1);
        for (int row = 0; row < pack.modes.size(); ++row) {
            const PackMode &mode = pack.modes.at(row);
            const bool supported = mode.engine == QLatin1String("paradigm") ||
                                   mode.engine == QLatin1String("governed_phrase") ||
                                   (mode.engine == QLatin1String("sentence") &&
                                    pack.id == QLatin1String("de-DE") &&
                                    mode.id == QLatin1String("sentence_construction"));
            auto *button = addPracticeRow(grid, row, mode.title, mode.description,
                                          mode.action,
                                          mode.status == QLatin1String("ready") && supported);
            if (mode.status == QLatin1String("ready") && !supported)
                button->setToolTip(QStringLiteral("This mode needs the generic drill engine from a later refactor stage."));
            connect(button, &QPushButton::clicked, this,
                    [this, packId = pack.id, modeId = mode.id] { startPackMode(packId, modeId); });
        }
        return group;
    }

    void startPackMode(const QString &packId, const QString &modeId)
    {
        for (const LanguagePack &pack : packs_) {
            if (pack.id != packId) continue;
            for (const PackMode &mode : pack.modes) {
                if (mode.id != modeId) continue;
                if (mode.engine == QLatin1String("paradigm")) {
                    if (isGenericVerbMode(pack, mode)) startVerbPractice(packId, modeId);
                    else startParadigmPractice(packId, modeId);
                    return;
                }
                if (mode.engine == QLatin1String("governed_phrase")) {
                    startPhrasePractice(packId, modeId);
                    return;
                }
            }
        }
        if (packId == QLatin1String("de-DE")) {
            if (modeId == QLatin1String("sentence_construction")) startGermanSentencePractice();
        }
    }

    void startGermanSentencePractice()
    {
        GermanSentenceCatalog catalog;
        QString error;
        if (!loadGermanSentenceCatalog(catalog, error)) {
            QMessageBox::critical(this, "Sentence data error", error);
            return;
        }
        VerbCatalog verbs;
        AdjectiveCatalog adjectives;
        if (!loadVerbCatalog(QStringLiteral("de-DE"), verbs, error) ||
            !loadGermanAdjectiveCatalog(adjectives, error)) {
            QMessageBox::critical(this, "Sentence data error", error);
            return;
        }
        QHash<QString, QVector<GermanSentenceCard>> generated;
        if (!generateGermanMainClauseDecks(verbs, adjectives, generated, error)) {
            QMessageBox::critical(this, "Sentence data error", error);
            return;
        }
        SentenceConstructionDialog options(catalog, generated, this);
        if (options.exec() != QDialog::Accepted) return;
        SentenceExerciseDialog exercise(options.sessionCards(), this);
        exercise.exec();
    }

    bool choosePolishAdjectives(const PolishAdjectiveCatalog &catalog,
                               const QString &modeKey, QStringList &selected)
    {
        SelectionDialogConfig config;
        config.title = "Choose Polish adjectives";
        config.instruction = "Check adjectives to practise. Highlight one to view its forms.";
        config.searchPlaceholder = "Search adjectives or English meanings...";
        config.itemName = "adjectives";
        config.settingsKey = QStringLiteral("pl-PL/%1/selectedAdjectives").arg(modeKey);
        config.continueLabel = "Next: targets";
        config.detailsLabel = "View forms...";
        config.showDetails = [&catalog](const QString &adjective, QWidget *parent) {
            PolishAdjectiveFormsDialog forms(catalog, adjective, parent);
            forms.exec();
        };
        QStringList sorted = catalog.adjectives;
        sorted.sort(Qt::CaseInsensitive);
        for (const QString &adjective : sorted) {
            const auto summary = summarizePolishAdjective(fluency_, catalog, adjective);
            config.options.append({adjective, QStringLiteral("%1 — %2")
                                       .arg(adjective, catalog.english.value(adjective)),
                                   summary.strongText(), summary.triedText()});
        }
        SelectionDialog adjectives(config, this);
        if (adjectives.exec() != QDialog::Accepted) return false;
        selected = adjectives.selectedValues();
        return true;
    }

    void startPolishAdjectivePractice()
    {
        PolishAdjectiveCatalog catalog;
        QString error;
        if (!loadPolishAdjectiveCatalog(catalog, error)) {
            QMessageBox::critical(this, "Vocabulary error", error);
            return;
        }
        QStringList selectedAdjectives;
        if (!choosePolishAdjectives(catalog, QStringLiteral("adjectiveDeclension"),
                                    selectedAdjectives)) return;
        PolishOptionsDialog options(false, this);
        if (options.exec() != QDialog::Accepted) return;
        PolishExerciseDialog exercise(catalog, PolishExerciseDialog::Mode::Adjectives,
            selectedAdjectives, {}, {}, options.options(), this);
        if (exercise.cardCount() == 0) {
            QMessageBox::information(this, "No cards", "No adjective cards match these choices.");
            return;
        }
        exercise.exec();
    }

    void startPolishPrepositionPractice()
    {
        PolishAdjectiveCatalog catalog;
        QString error;
        if (!loadPolishAdjectiveCatalog(catalog, error)) {
            QMessageBox::critical(this, "Vocabulary error", error);
            return;
        }
        QStringList selectedNouns;
        if (!chooseNouns(catalog.nouns, QStringLiteral("prepositionPhrases"),
                         QStringLiteral("Next: prepositions"), selectedNouns)) return;
        SelectionDialogConfig config;
        config.title = "Choose Polish prepositions";
        config.instruction = "Choose meanings. The required case is revealed after each answer.";
        config.searchPlaceholder = "Search prepositions or meanings...";
        config.itemName = "prepositions";
        config.settingsKey = "pl-PL/prepositionPhrases/selectedPrepositions";
        config.continueLabel = "Next: adjectives";
        for (const QString &key : catalog.nouns.prepositions)
            config.options.append({key, QStringLiteral("%1 — %2")
                .arg(catalog.nouns.prepositionSpelling.value(key),
                     catalog.nouns.prepositionEnglish.value(key))});
        SelectionDialog prepositions(config, this);
        if (prepositions.exec() != QDialog::Accepted) return;
        QStringList selectedAdjectives;
        if (!choosePolishAdjectives(catalog, QStringLiteral("prepositionPhrases"),
                                    selectedAdjectives)) return;
        PolishOptionsDialog options(true, this);
        if (options.exec() != QDialog::Accepted) return;
        PolishExerciseDialog exercise(catalog, PolishExerciseDialog::Mode::PrepositionPhrases,
            selectedAdjectives, selectedNouns, prepositions.selectedValues(), options.options(), this);
        if (exercise.cardCount() == 0) {
            QMessageBox::information(this, "No cards", "No preposition cards match these choices.");
            return;
        }
        exercise.exec();
    }

    void startPronounPractice()
    {
        PronounCatalog catalog;
        QString error;
        if (!loadGermanPronounCatalog(catalog, error)) {
            QMessageBox::critical(this, "Vocabulary error", error);
            return;
        }

        SelectionDialogConfig pronounConfig;
        pronounConfig.title = "Choose German pronouns";
        pronounConfig.instruction =
            "Choose personal or possessive pronouns. Highlight one to view its forms. "
            "Possessive cards cover forms before a noun and standalone forms.";
        pronounConfig.searchPlaceholder = "Search pronouns or English meanings...";
        pronounConfig.itemName = "pronouns";
        pronounConfig.settingsKey = "de-DE/pronounDeclension/selectedPronouns";
        pronounConfig.continueLabel = "Next: cases";
        pronounConfig.detailsLabel = "View forms...";
        pronounConfig.showDetails = [&catalog](const QString &pronoun, QWidget *parent) {
            PronounFormsDialog forms(catalog, pronoun, parent);
            forms.exec();
        };
        for (const QString &pronoun : catalog.pronouns) {
            const QString family = catalog.kind.value(pronoun) == QLatin1String("personal")
                ? QStringLiteral("Personal") : QStringLiteral("Possessive");
            const auto summary = summarizePronoun(fluency_, catalog, pronoun);
            pronounConfig.options.append({pronoun,
                QStringLiteral("%1 · %2").arg(family, catalog.displayName(pronoun)),
                summary.strongText(), summary.triedText()});
        }
        SelectionDialog pronouns(pronounConfig, this);
        if (pronouns.exec() != QDialog::Accepted)
            return;

        SelectionDialogConfig caseConfig;
        caseConfig.title = "Choose German pronoun cases";
        caseConfig.instruction =
            "Choose cases to practise. Genitive personal pronouns are rare in everyday speech.";
        caseConfig.searchPlaceholder = "Search cases...";
        caseConfig.itemName = "cases";
        caseConfig.settingsKey = "de-DE/pronounDeclension/selectedCases";
        caseConfig.continueLabel = "Start practice";
        for (const QString &caseKey : catalog.cases)
            caseConfig.options.append({caseKey, caseName(caseKey)});
        SelectionDialog cases(caseConfig, this);
        if (cases.exec() != QDialog::Accepted)
            return;

        PronounExerciseDialog exercise(catalog, pronouns.selectedValues(),
                                       cases.selectedValues(), this);
        exercise.exec();
    }

    void startAdjectivePractice()
    {
        AdjectiveCatalog catalog;
        QString error;
        if (!loadGermanAdjectiveCatalog(catalog, error)) {
            QMessageBox::critical(this, "Vocabulary error", error);
            return;
        }

        SelectionDialogConfig config;
        config.title = "Choose German adjectives";
        config.instruction = "Check adjectives to practise. Highlight one to view its endings.";
        config.searchPlaceholder = "Search adjectives or English meanings...";
        config.itemName = "adjectives";
        config.settingsKey = "de-DE/adjectiveEndings/selectedAdjectives";
        config.continueLabel = "Next: targets";
        config.detailsLabel = "View forms...";
        config.showDetails = [&catalog](const QString &adjective, QWidget *parent) {
            AdjectiveFormsDialog forms(catalog, adjective, parent);
            forms.exec();
        };
        QStringList sorted = catalog.adjectives;
        sorted.sort(Qt::CaseInsensitive);
        for (const QString &adjective : sorted) {
            const auto summary = summarizeGermanAdjective(fluency_, catalog, adjective);
            config.options.append({adjective, QStringLiteral("%1 — %2")
                                       .arg(adjective, catalog.english.value(adjective)),
                                   summary.strongText(), summary.triedText()});
        }
        SelectionDialog adjectives(config, this);
        if (adjectives.exec() != QDialog::Accepted) return;

        AdjectiveTargetsDialog targets(adjectives.selectedValues().size(), this);
        if (targets.exec() != QDialog::Accepted) return;

        AdjectiveExerciseDialog exercise(catalog, adjectives.selectedValues(),
                                         targets.targets(), this);
        exercise.exec();
    }

    void startVerbPractice(const QString &language, const QString &modeId)
    {
        ParadigmSpec spec;
        QString error;
        if (!loadParadigmSpec(language, modeId, spec, error)) {
            QMessageBox::critical(this, "Vocabulary error", error);
            return;
        }

        SelectionDialogConfig verbConfig;
        verbConfig.title = QStringLiteral("Choose %1 verbs").arg(packDisplayName(language));
        verbConfig.instruction = "Check verbs to practise. Highlight one to view its forms.";
        verbConfig.searchPlaceholder = "Search verbs or English meanings...";
        verbConfig.itemName = "verbs";
        const QString settingsPrefix = modeId == QLatin1String("verb_conjugation")
            ? QStringLiteral("verbConjugation") : modeId;
        verbConfig.settingsKey = language + QLatin1Char('/') + settingsPrefix
            + QStringLiteral("/selectedVerbs");
        verbConfig.continueLabel = "Next: tenses";
        verbConfig.detailsLabel = "View forms...";
        verbConfig.showDetails = [&spec](const QString &verb, QWidget *parent) {
            showParadigmForms(spec, verb, parent);
        };
        QVector<VocabEntry> sortedVerbs = spec.words;
        std::sort(sortedVerbs.begin(), sortedVerbs.end(), [](const VocabEntry &a, const VocabEntry &b) {
            return a.lemma.compare(b.lemma, Qt::CaseInsensitive) < 0;
        });
        for (const VocabEntry &verb : sortedVerbs) {
            const auto summary = summarizeParadigmWord(spec, verb, fluency_);
            verbConfig.options.append(
                {verb.key, QStringLiteral("%1 — %2").arg(verb.lemma, verb.english),
                 summary.strongText(), summary.triedText()});
        }
        SelectionDialog verbs(verbConfig, this);
        if (verbs.exec() != QDialog::Accepted)
            return;

        SelectionDialogConfig tenseConfig;
        tenseConfig.title = QStringLiteral("Choose %1 tenses").arg(packDisplayName(language));
        tenseConfig.instruction = "Choose the tenses for this practice session.";
        tenseConfig.searchPlaceholder = "Search tenses...";
        tenseConfig.itemName = "tenses";
        tenseConfig.settingsKey = language + QLatin1Char('/') + settingsPrefix
            + QStringLiteral("/selectedTenses");
        tenseConfig.continueLabel = "Start practice";
        QStringList tenseValues;
        const QString primary = spec.dimensions.value(0);
        for (const ParadigmSlot &slot : spec.formSlots) {
            const QString tense = slot.features.value(primary);
            if (!tenseValues.contains(tense)) tenseValues.append(tense);
        }
        for (const QString &tense : tenseValues)
            tenseConfig.options.append({tense, packFeatureLabel(language, primary, tense)});
        SelectionDialog tenses(tenseConfig, this);
        if (tenses.exec() != QDialog::Accepted)
            return;

        ParadigmExerciseDialog exercise(spec, buildParadigmDeck(
            spec, verbs.selectedValues(), tenses.selectedValues()), this);
        exercise.exec();
    }

    void startParadigmPractice(const QString &language, const QString &modeId)
    {
        ParadigmSpec spec;
        QString error;
        if (!loadParadigmSpec(language, modeId, spec, error)) {
            QMessageBox::critical(this, "Vocabulary error", error);
            return;
        }
        const QString partLabel = spec.pack.definition.value(QStringLiteral("parts_of_speech"))
            .toObject().value(spec.part).toString(spec.part).toLower();
        SelectionDialogConfig config;
        config.title = QStringLiteral("Choose %1 %2s").arg(spec.pack.displayName, partLabel);
        config.instruction = QStringLiteral("Choose %1s to practise. Highlight one to view its forms.").arg(partLabel);
        config.searchPlaceholder = QStringLiteral("Search %1s or meanings...").arg(partLabel);
        config.itemName = partLabel + QLatin1Char('s');
        config.settingsKey = language + QLatin1Char('/') + modeId + QStringLiteral("/selectedWords");
        config.continueLabel = QStringLiteral("Next: targets");
        config.detailsLabel = QStringLiteral("View forms...");
        config.showDetails = [&spec](const QString &key, QWidget *parent) {
            showParadigmForms(spec, key, parent);
        };
        QVector<VocabEntry> sorted = spec.words;
        std::sort(sorted.begin(), sorted.end(), [](const VocabEntry &a, const VocabEntry &b) {
            return a.lemma.compare(b.lemma, Qt::CaseInsensitive) < 0;
        });
        for (const VocabEntry &word : sorted) {
            const auto summary = summarizeParadigmWord(spec, word, fluency_);
            config.options.append({word.key,
                QStringLiteral("%1 — %2").arg(packWordDisplay(spec.pack, word), word.english),
                summary.strongText(), summary.triedText()});
        }
        SelectionDialog selection(config, this);
        if (selection.exec() != QDialog::Accepted) return;

        QDialog targetDialog(this);
        targetDialog.setWindowTitle(QStringLiteral("Choose %1 targets").arg(spec.pack.displayName));
        targetDialog.resize(560, 520);
        auto *outer = new QVBoxLayout(&targetDialog);
        outer->addWidget(new QLabel(QStringLiteral("Choose the forms to include in this session.")));
        auto *scroll = new QScrollArea;
        scroll->setWidgetResizable(true);
        auto *content = new QWidget;
        auto *groups = new QVBoxLayout(content);
        QHash<QString, QHash<QString, QCheckBox *>> choices;
        for (const QString &axis : spec.dimensions) {
            QStringList values;
            for (const ParadigmSlot &slot : spec.formSlots) {
                const QString value = slot.features.value(axis);
                if (!value.isEmpty() && !values.contains(value)) values.append(value);
            }
            auto *group = new QGroupBox(axis.left(1).toUpper() + axis.mid(1).replace('_', ' '));
            auto *grid = new QGridLayout(group);
            for (int i = 0; i < values.size(); ++i) {
                const QString &value = values.at(i);
                auto *box = new QCheckBox(packFeatureLabel(language, axis, value));
                box->setChecked(true);
                grid->addWidget(box, i / 2, i % 2);
                choices[axis].insert(value, box);
            }
            groups->addWidget(group);
        }
        groups->addStretch();
        scroll->setWidget(content);
        outer->addWidget(scroll);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel | QDialogButtonBox::Ok);
        connect(buttons, &QDialogButtonBox::accepted, &targetDialog, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, &targetDialog, &QDialog::reject);
        outer->addWidget(buttons);
        if (targetDialog.exec() != QDialog::Accepted) return;
        QHash<QString, QStringList> targets;
        for (auto axis = choices.begin(); axis != choices.end(); ++axis)
            for (auto option = axis.value().begin(); option != axis.value().end(); ++option)
                if (option.value()->isChecked()) targets[axis.key()].append(option.key());
        for (const QString &axis : spec.dimensions) {
            if (!targets.value(axis).isEmpty()) continue;
            QMessageBox::information(this, "No targets", "Choose at least one value in each target group.");
            return;
        }
        QVector<ParadigmCard> deck = buildParadigmDeck(spec, selection.selectedValues(), targets);
        if (deck.isEmpty()) {
            QMessageBox::information(this, "No cards", "No cards match these choices.");
            return;
        }
        if (spec.part == QLatin1String("adjective")) {
            bool accepted = false;
            const int limit = QInputDialog::getInt(this, "Session size", "Number of cards:",
                qMin(30, deck.size()), 1, deck.size(), 1, &accepted);
            if (!accepted) return;
            deck.resize(qMin(limit, deck.size()));
        }
        ParadigmExerciseDialog exercise(spec, std::move(deck), this);
        exercise.exec();
    }

    void startPhrasePractice(const QString &language, const QString &modeId)
    {
        PhraseSpec spec;
        QString error;
        if (!loadPhraseSpec(language, modeId, spec, error)) {
            QMessageBox::critical(this, "Vocabulary error", error);
            return;
        }
        QHash<QString, QStringList> selected;
        QStringList order{QStringLiteral("noun"), QStringLiteral("preposition"),
                          QStringLiteral("adjective")};
        for (const QString &part : order) {
            if (!spec.vocabulary.contains(part)) continue;
            const QString label = spec.exercise.pack.definition
                .value(QStringLiteral("parts_of_speech")).toObject().value(part).toString(part).toLower();
            SelectionDialogConfig config;
            config.title = QStringLiteral("Choose %1 %2s").arg(spec.exercise.pack.displayName, label);
            config.instruction = QStringLiteral("Choose %1s for the phrase drill.").arg(label);
            config.searchPlaceholder = QStringLiteral("Search %1s or meanings...").arg(label);
            config.itemName = label + QLatin1Char('s');
            config.settingsKey = language + QLatin1Char('/') + modeId + QLatin1Char('/') + part;
            config.continueLabel = part == QLatin1String("adjective") ||
                (!spec.vocabulary.contains(QStringLiteral("adjective")) &&
                 part == QLatin1String("preposition"))
                ? QStringLiteral("Next: options") : QStringLiteral("Next");
            ParadigmSpec formsSpec;
            bool hasForms = false;
            for (const QJsonValue &value : spec.exercise.pack.definition.value(QStringLiteral("modes")).toArray()) {
                const QJsonObject declaration = value.toObject();
                if (declaration.value(QStringLiteral("engine")).toString() != QLatin1String("paradigm") ||
                    declaration.value(QStringLiteral("vocabulary")).toArray().first().toString() != part)
                    continue;
                hasForms = loadParadigmSpec(language,
                    declaration.value(QStringLiteral("id")).toString(), formsSpec, error);
                break;
            }
            if (hasForms) {
                config.detailsLabel = QStringLiteral("View forms...");
                config.showDetails = [&formsSpec](const QString &key, QWidget *parent) {
                    showParadigmForms(formsSpec, key, parent);
                };
            }
            QVector<VocabEntry> words = spec.vocabulary.value(part);
            std::sort(words.begin(), words.end(), [](const VocabEntry &a, const VocabEntry &b) {
                return a.lemma.compare(b.lemma, Qt::CaseInsensitive) < 0;
            });
            for (const VocabEntry &word : words) {
                const auto summary = hasForms ? summarizeParadigmWord(formsSpec, word, fluency_)
                                              : FluencySummary{};
                config.options.append({word.key,
                    QStringLiteral("%1 — %2").arg(packWordDisplay(spec.exercise.pack, word), word.english),
                    hasForms ? summary.strongText() : QString(),
                    hasForms ? summary.triedText() : QString()});
            }
            SelectionDialog dialog(config, this);
            if (dialog.exec() != QDialog::Accepted) return;
            selected.insert(part, dialog.selectedValues());
        }
        QStringList numbers;
        for (const QJsonValue &value : spec.rules.value(QStringLiteral("numbers")).toArray())
            numbers.append(value.toString());
        QStringList articles;
        for (const QJsonValue &value : spec.rules.value(QStringLiteral("article_types")).toArray())
            articles.append(value.toString());
        if (numbers.size() > 1 || !articles.isEmpty()) {
            QDialog options(this);
            options.setWindowTitle(QStringLiteral("Phrase targets"));
            auto *layout = new QVBoxLayout(&options);
            QHash<QString, QCheckBox *> numberBoxes, articleBoxes;
            if (numbers.size() > 1) {
                auto *group = new QGroupBox(QStringLiteral("Number"));
                auto *row = new QHBoxLayout(group);
                for (const QString &number : numbers) {
                    auto *box = new QCheckBox(packFeatureLabel(language, QStringLiteral("number"), number));
                    box->setChecked(true);
                    row->addWidget(box);
                    numberBoxes.insert(number, box);
                }
                layout->addWidget(group);
            }
            if (!articles.isEmpty()) {
                auto *group = new QGroupBox(QStringLiteral("Article"));
                auto *row = new QHBoxLayout(group);
                for (const QString &article : articles) {
                    auto *box = new QCheckBox(packFeatureLabel(language,
                        QStringLiteral("preposition_article_type"), article));
                    box->setChecked(true);
                    row->addWidget(box);
                    articleBoxes.insert(article, box);
                }
                layout->addWidget(group);
            }
            auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel | QDialogButtonBox::Ok);
            connect(buttons, &QDialogButtonBox::accepted, &options, &QDialog::accept);
            connect(buttons, &QDialogButtonBox::rejected, &options, &QDialog::reject);
            layout->addWidget(buttons);
            if (options.exec() != QDialog::Accepted) return;
            for (auto it = numberBoxes.begin(); it != numberBoxes.end(); ++it)
                if (!it.value()->isChecked()) numbers.removeAll(it.key());
            for (auto it = articleBoxes.begin(); it != articleBoxes.end(); ++it)
                if (!it.value()->isChecked()) articles.removeAll(it.key());
            if (numbers.isEmpty() || (!articleBoxes.isEmpty() && articles.isEmpty())) {
                QMessageBox::information(this, "No targets", "Choose at least one value in each group.");
                return;
            }
        }
        bool accepted = false;
        const int count = QInputDialog::getInt(this, "Session size", "Number of cards:",
            30, 1, 100, 1, &accepted);
        if (!accepted) return;
        QVector<ParadigmCard> deck = buildPhraseDeck(spec, selected, numbers, articles, count);
        if (deck.isEmpty()) {
            QMessageBox::information(this, "No cards", "No phrase cards match these choices.");
            return;
        }
        ParadigmExerciseDialog exercise(spec.exercise, std::move(deck), this);
        exercise.exec();
    }

    bool chooseNouns(const NounCatalog &catalog, const QString &modeKey,
                            const QString &continueLabel, QStringList &selected)
    {
        SelectionDialogConfig config;
        config.title = QStringLiteral("Choose %1 nouns").arg(packDisplayName(catalog.language));
        config.instruction = "Check nouns to practise. Highlight one to view its forms.";
        config.searchPlaceholder = "Search nouns or English meanings...";
        config.itemName = "nouns";
        config.settingsKey = QStringLiteral("%1/%2/selectedNouns").arg(catalog.language, modeKey);
        config.continueLabel = continueLabel;
        config.detailsLabel = "View forms...";
        config.showDetails = [&catalog](const QString &noun, QWidget *parent) {
            NounFormsDialog forms(catalog, noun, parent);
            forms.exec();
        };
        QStringList sortedNouns = catalog.nouns;
        sortedNouns.sort(Qt::CaseInsensitive);
        for (const QString &noun : sortedNouns) {
            const QString gender = catalog.gender.value(noun);
            const QString article = packMorphologyValue(QStringLiteral("de-DE"),
                {QStringLiteral("definite_articles"), QStringLiteral("nominative"), gender});
            const QString label = catalog.language == QLatin1String("de-DE")
                ? QStringLiteral("%1 %2 — %3").arg(article, noun, catalog.english.value(noun))
                : QStringLiteral("%1 — %2").arg(noun, catalog.english.value(noun));
            const auto summary = summarizeNoun(fluency_, catalog, noun);
            config.options.append({noun, label, summary.strongText(), summary.triedText()});
        }
        SelectionDialog nouns(config, this);
        if (nouns.exec() != QDialog::Accepted)
            return false;
        selected = nouns.selectedValues();
        return true;
    }

    void startNounPractice(const QString &language)
    {
        NounCatalog catalog;
        QString error;
        if (!loadNounCatalog(language, catalog, error)) {
            QMessageBox::critical(this, "Vocabulary error", error);
            return;
        }
        QStringList selectedNouns;
        if (!chooseNouns(catalog, QStringLiteral("nounDeclension"),
                                QStringLiteral("Next: cases"), selectedNouns))
            return;

        SelectionDialogConfig caseConfig;
        caseConfig.title = catalog.numbers.size() > 1
            ? QStringLiteral("Choose %1 cases and numbers").arg(packDisplayName(language))
            : QStringLiteral("Choose %1 cases").arg(packDisplayName(language));
        caseConfig.instruction = catalog.numbers.size() > 1
            ? QStringLiteral("Choose the case and number combinations for this session.")
            : QStringLiteral("Choose the cases for this practice session.");
        caseConfig.searchPlaceholder = "Search cases...";
        caseConfig.itemName = catalog.numbers.size() > 1
            ? QStringLiteral("case/number combinations") : QStringLiteral("cases");
        caseConfig.settingsKey = language == QLatin1String("pl-PL")
            ? QStringLiteral("pl-PL/nounDeclension/selectedCaseNumbers")
            : language + QStringLiteral("/nounDeclension/selectedCases");
        caseConfig.continueLabel = "Start practice";
        for (const QString &number : catalog.numbers) {
            for (const QString &caseKey : catalog.cases) {
                const QString key = catalog.numbers.size() > 1
                    ? number + QLatin1Char('-') + caseKey : caseKey;
                const QString label = catalog.numbers.size() > 1
                    ? QStringLiteral("%1 — %2").arg(number == QLatin1String("plural")
                          ? QStringLiteral("Plural") : QStringLiteral("Singular"), caseName(caseKey))
                    : caseName(caseKey);
                caseConfig.options.append({key, label});
            }
        }
        SelectionDialog cases(caseConfig, this);
        if (cases.exec() != QDialog::Accepted)
            return;

        NounExerciseDialog exercise(catalog, selectedNouns, cases.selectedValues(),
                                    NounExerciseDialog::Mode::Declension, this);
        exercise.exec();
    }

    void startPrepositionPractice(const QString &language)
    {
        NounCatalog catalog;
        QString error;
        if (!loadNounCatalog(language, catalog, error)) {
            QMessageBox::critical(this, "Vocabulary error", error);
            return;
        }
        QStringList selectedNouns;
        if (!chooseNouns(catalog, QStringLiteral("prepositions"),
                                QStringLiteral("Next: prepositions"), selectedNouns))
            return;

        SelectionDialogConfig prepConfig;
        prepConfig.title = QStringLiteral("Choose %1 prepositions").arg(packDisplayName(language));
        prepConfig.instruction = "Choose prepositions. The required case is revealed after each answer.";
        prepConfig.searchPlaceholder = "Search prepositions or meanings...";
        prepConfig.itemName = "prepositions";
        prepConfig.settingsKey = language + QStringLiteral("/prepositions/selectedPrepositions");
        prepConfig.continueLabel = "Start practice";
        for (const QString &preposition : catalog.prepositions)
            prepConfig.options.append({preposition, QStringLiteral("%1 — %2")
                                           .arg(catalog.prepositionSpelling.value(preposition),
                                                catalog.prepositionEnglish.value(preposition))});
        SelectionDialog prepositions(prepConfig, this);
        if (prepositions.exec() != QDialog::Accepted)
            return;

        NounExerciseDialog exercise(catalog, selectedNouns, prepositions.selectedValues(),
                                    NounExerciseDialog::Mode::Prepositions, this);
        exercise.exec();
    }

    void startGermanPrepositionPractice()
    {
        AdjectiveCatalog catalog;
        QString error;
        if (!loadGermanAdjectiveCatalog(catalog, error)) {
            QMessageBox::critical(this, "Vocabulary error", error);
            return;
        }

        QStringList selectedNouns;
        if (!chooseNouns(catalog.nouns, QStringLiteral("prepositions"),
                         QStringLiteral("Next: prepositions"), selectedNouns))
            return;

        SelectionDialogConfig prepConfig;
        prepConfig.title = "Choose German prepositions";
        prepConfig.instruction =
            "Choose prepositions. Location and destination entries have different cases; "
            "the required case is revealed after each answer.";
        prepConfig.searchPlaceholder = "Search prepositions or meanings...";
        prepConfig.itemName = "prepositions";
        prepConfig.settingsKey = "de-DE/prepositions/selectedPrepositions";
        prepConfig.continueLabel = "Next: adjectives";
        for (const QString &preposition : catalog.nouns.prepositions)
            prepConfig.options.append({preposition, QStringLiteral("%1 — %2")
                                           .arg(catalog.nouns.prepositionSpelling.value(preposition),
                                                catalog.nouns.prepositionEnglish.value(preposition))});
        SelectionDialog prepositions(prepConfig, this);
        if (prepositions.exec() != QDialog::Accepted)
            return;

        SelectionDialogConfig adjectiveConfig;
        adjectiveConfig.title = "Choose German adjectives for prepositions";
        adjectiveConfig.instruction = "Check adjectives to combine with the selected nouns and prepositions.";
        adjectiveConfig.searchPlaceholder = "Search adjectives or English meanings...";
        adjectiveConfig.itemName = "adjectives";
        adjectiveConfig.settingsKey = "de-DE/prepositionPhrases/selectedAdjectives";
        adjectiveConfig.continueLabel = "Next: article types";
        adjectiveConfig.detailsLabel = "View forms...";
        adjectiveConfig.showDetails = [&catalog](const QString &adjective, QWidget *parent) {
            AdjectiveFormsDialog forms(catalog, adjective, parent);
            forms.exec();
        };
        QStringList sortedAdjectives = catalog.adjectives;
        sortedAdjectives.sort(Qt::CaseInsensitive);
        for (const QString &adjective : sortedAdjectives) {
            const auto summary = summarizeGermanAdjective(fluency_, catalog, adjective);
            adjectiveConfig.options.append({adjective, QStringLiteral("%1 — %2")
                .arg(adjective, catalog.english.value(adjective)),
                summary.strongText(), summary.triedText()});
        }
        SelectionDialog adjectives(adjectiveConfig, this);
        if (adjectives.exec() != QDialog::Accepted)
            return;

        GermanPrepositionOptionsDialog options(selectedNouns.size(),
            adjectives.selectedValues().size(), prepositions.selectedValues().size(), this);
        if (options.exec() != QDialog::Accepted)
            return;

        GermanPrepositionExerciseDialog exercise(catalog, selectedNouns,
            prepositions.selectedValues(), adjectives.selectedValues(), options.options(), this);
        exercise.exec();
    }
};

} // namespace

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setOrganizationName("LangTrainer");
    QApplication::setApplicationName("LangTrainer");

    if (app.arguments().contains(QStringLiteral("--check-packs"))) {
        const PackDiscovery discovery = discoverLanguagePacks();
        for (const LanguagePack &pack : discovery.packs)
            qInfo().noquote() << QStringLiteral("%1: %2 modes, %3 form slots (%4)")
                .arg(pack.id).arg(pack.modes.size()).arg(pack.formSlotCount).arg(pack.filePath);
        for (const QString &error : discovery.errors) qCritical().noquote() << error;
        if (discovery.packs.isEmpty()) qCritical() << "No valid language packs found.";
        return discovery.errors.isEmpty() && !discovery.packs.isEmpty() ? 0 : 1;
    }

    if (app.arguments().contains(QStringLiteral("--check-data"))) {
        QTemporaryDir testSettings;
        if (!testSettings.isValid()) {
            qCritical() << "Could not create isolated data-check settings.";
            return 1;
        }
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, testSettings.path());
        QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, testSettings.path());
        FluencyStore::setDatabasePathForTesting(
            testSettings.filePath(QStringLiteral("app-attempts.sqlite")));
        QSettings().setValue(QStringLiteral("German/pronounDeclension/selectedCases"),
                             QStringList{QStringLiteral("dative")});
        QSettings().setValue(QStringLiteral("practiceMode"), QStringLiteral("langtrainer"));
        MainWindow modeSmoke;
        for (const QPair<QString, QString> &target : {
                 QPair<QString, QString>{QStringLiteral("ru-RU"), QStringLiteral("noun_declension")},
                 {QStringLiteral("de-DE"), QStringLiteral("noun_declension")},
                 {QStringLiteral("pl-PL"), QStringLiteral("noun_declension")},
                 {QStringLiteral("de-DE"), QStringLiteral("pronoun_declension")},
                 {QStringLiteral("de-DE"), QStringLiteral("adjective_endings")},
                 {QStringLiteral("pl-PL"), QStringLiteral("adjective_declension")}}) {
            ParadigmSpec drill;
            QString drillError;
            if (!loadParadigmSpec(target.first, target.second, drill, drillError)) {
                qCritical().noquote() << drillError;
                return 1;
            }
            const auto cards = buildParadigmDeck(drill, {drill.words.first().key},
                                                 QHash<QString, QStringList>{});
            if (cards.isEmpty() || cards.first().answers.isEmpty() ||
                summarizeParadigmWord(drill, drill.words.first(), FluencyStore()).total != cards.size()) {
                qCritical() << "Pack paradigm did not produce a complete word deck" << target;
                return 1;
            }
            if (drill.part == QLatin1String("adjective") &&
                !cards.first().promptValues.contains(QStringLiteral("context"))) {
                qCritical() << "Adjective context is missing" << target;
                return 1;
            }
        }
        for (const QPair<QString, QString> &target : {
                 QPair<QString, QString>{QStringLiteral("ru-RU"), QStringLiteral("prepositions")},
                 {QStringLiteral("de-DE"), QStringLiteral("prepositions")},
                 {QStringLiteral("pl-PL"), QStringLiteral("preposition_phrases")}}) {
            PhraseSpec phrase;
            QString phraseError;
            if (!loadPhraseSpec(target.first, target.second, phrase, phraseError)) {
                qCritical().noquote() << phraseError;
                return 1;
            }
            QHash<QString, QStringList> selected;
            for (auto it = phrase.vocabulary.begin(); it != phrase.vocabulary.end(); ++it)
                selected.insert(it.key(), {it.value().first().key});
            QStringList numbers, articles;
            for (const QJsonValue &value : phrase.rules.value(QStringLiteral("numbers")).toArray())
                numbers.append(value.toString());
            for (const QJsonValue &value : phrase.rules.value(QStringLiteral("article_types")).toArray())
                articles.append(value.toString());
            const auto cards = buildPhraseDeck(phrase, selected, numbers, articles, 3);
            if (cards.isEmpty() || cards.first().answers.first().isEmpty() ||
                !cards.first().answers.first().contains(QLatin1Char(' '))) {
                qCritical() << "Pack phrase mode produced no complete answer" << target;
                return 1;
            }
        }
        PhraseSpec germanPhrase;
        QString phraseError;
        if (!loadPhraseSpec(QStringLiteral("de-DE"), QStringLiteral("prepositions"),
                            germanPhrase, phraseError)) {
            qCritical().noquote() << phraseError;
            return 1;
        }
        for (const QString &article : {QStringLiteral("definite"),
                                       QStringLiteral("indefinite"), QStringLiteral("none")}) {
            const auto cards = buildPhraseDeck(germanPhrase,
                {{QStringLiteral("preposition"), {QStringLiteral("aus")}},
                 {QStringLiteral("noun"), {germanPhrase.vocabulary.value(QStringLiteral("noun")).first().key}},
                 {QStringLiteral("adjective"), {QStringLiteral("gut")}}},
                {QStringLiteral("singular")}, {article}, 1);
            if (cards.size() != 1 ||
                cards.first().promptValues.value(QStringLiteral("article_pattern")).isEmpty() ||
                cards.first().answers.first().split(QLatin1Char(' ')).size() !=
                    (article == QLatin1String("none") ? 3 : 4)) {
                qCritical() << "German phrase article pattern failed" << article;
                return 1;
            }
        }
        PhraseSpec russianPhrase;
        if (!loadPhraseSpec(QStringLiteral("ru-RU"), QStringLiteral("prepositions"),
                            russianPhrase, phraseError)) {
            qCritical().noquote() << phraseError;
            return 1;
        }
        const auto russianVariant = buildPhraseDeck(russianPhrase,
            {{QStringLiteral("preposition"), {QStringLiteral("с-with")}},
             {QStringLiteral("noun"), {QStringLiteral("стол")}}},
            {QStringLiteral("singular")}, {}, 1);
        if (russianVariant.size() != 1 ||
            !russianVariant.first().answers.first().startsWith(QStringLiteral("со "))) {
            qCritical() << "Russian preposition variant failed";
            return 1;
        }
        bool foundGermanExtension = false;
        for (const LanguagePack &pack : discoverLanguagePacks().packs)
            if (pack.id == QLatin1String("de-DE") &&
                pack.sentenceExtensionPath.endsWith(QLatin1String("sentence-templates.yaml")) &&
                pack.sentenceExtension.value(QStringLiteral("schema_version")).toInt() == 1 &&
                pack.sentenceExtension.value(QStringLiteral("templates")).toArray().isEmpty())
                foundGermanExtension = true;
        if (!foundGermanExtension) {
            qCritical() << "German sentence extension placeholder did not load.";
            return 1;
        }
        if (packFeatureLabel(QStringLiteral("de-DE"), QStringLiteral("tense"),
                             QStringLiteral("simple_past")) != QStringLiteral("Simple past (Präteritum)") ||
            regularGermanAdjectiveForm(QStringLiteral("gut"), QStringLiteral("none"),
                QStringLiteral("dative"), QStringLiteral("m")) != QLatin1String("gutem") ||
            adjectiveDeterminer(QStringLiteral("definite"), QStringLiteral("dative"),
                QStringLiteral("f"), 0) != QLatin1String("der") ||
            adjectiveDeterminer(QStringLiteral("mixed"), QStringLiteral("genitive"),
                QStringLiteral("m"), 0) != QLatin1String("eines") ||
            packMorphologyValue(QStringLiteral("es-MX"),
                {QStringLiteral("regular_present_endings"), QStringLiteral("ar"),
                 QStringLiteral("2pfam")}) != QLatin1String("as")) {
            qCritical() << "Pack labels or morphology rules were not loaded correctly.";
            return 1;
        }
        if (QSettings().value(QStringLiteral("de-DE/pronounDeclension/selectedCases"))
                .toStringList() != QStringList{QStringLiteral("dative")}) {
            qCritical() << "Saved language selections were not migrated to pack IDs.";
            return 1;
        }
        auto *packPicker = modeSmoke.findChild<QComboBox *>(QStringLiteral("languagePicker"));
        if (!packPicker || packPicker->count() < 5 ||
            packPicker->findData(QStringLiteral("de-DE")) < 0 ||
            packPicker->findData(QStringLiteral("es-MX")) < 0) {
            qCritical() << "Runtime language packs did not populate the language selector.";
            return 1;
        }
        for (const auto &sample : {
                 std::make_tuple(QStringLiteral("es-MX"), QStringLiteral("verb"), QJsonObject(), 70),
                 std::make_tuple(QStringLiteral("ru-RU"), QStringLiteral("noun"),
                                 QJsonObject{{QStringLiteral("gender"), QStringLiteral("f")}}, 6),
                 std::make_tuple(QStringLiteral("de-DE"), QStringLiteral("noun"),
                                 QJsonObject{{QStringLiteral("gender"), QStringLiteral("f")}}, 8),
                 std::make_tuple(QStringLiteral("de-DE"), QStringLiteral("pronoun"),
                                 QJsonObject{{QStringLiteral("kind"), QStringLiteral("personal")}}, 4),
                 std::make_tuple(QStringLiteral("de-DE"), QStringLiteral("pronoun"),
                                 QJsonObject{{QStringLiteral("kind"), QStringLiteral("possessive")}}, 32),
                 std::make_tuple(QStringLiteral("de-DE"), QStringLiteral("adjective"),
                                 QJsonObject{{QStringLiteral("stem"), QStringLiteral("gut")}}, 48),
                 std::make_tuple(QStringLiteral("pl-PL"), QStringLiteral("noun"),
                                 QJsonObject{{QStringLiteral("noun_class"), QStringLiteral("f")},
                                             {QStringLiteral("gender"), QStringLiteral("f")}}, 14),
                 std::make_tuple(QStringLiteral("pl-PL"), QStringLiteral("adjective"), QJsonObject(), 42)}) {
            QJsonObject definition;
            QString entryError;
            if (!VocabularyStore::definition(std::get<0>(sample), definition, entryError) ||
                WordEntry::requiredSlots(definition, std::get<1>(sample),
                    std::get<2>(sample), entryError).size() != std::get<3>(sample)) {
                qCritical().noquote() << "Pack-driven Add word forms are incomplete:"
                                      << std::get<0>(sample) << std::get<1>(sample) << entryError;
                return 1;
            }
        }
        QJsonObject spanishEntryPack, germanEntryPack;
        QString entryError;
        if (!VocabularyStore::definition(QStringLiteral("es-MX"), spanishEntryPack, entryError) ||
            !VocabularyStore::definition(QStringLiteral("de-DE"), germanEntryPack, entryError)) {
            qCritical().noquote() << entryError;
            return 1;
        }
        const auto spanishSlots = WordEntry::requiredSlots(spanishEntryPack,
            QStringLiteral("verb"), {}, entryError);
        const auto germanNounSlots = WordEntry::requiredSlots(germanEntryPack,
            QStringLiteral("noun"),
            QJsonObject{{QStringLiteral("gender"), QStringLiteral("m")}}, entryError);
        const auto findEntrySlot = [](const QVector<EntryFormSlot> &forms, const QString &id) {
            for (const EntryFormSlot &form : forms) if (form.id == id) return form;
            return EntryFormSlot();
        };
        if (WordEntry::suggestion(spanishEntryPack, WordEntry::definition(
                spanishEntryPack, QStringLiteral("verb")), {}, QStringLiteral("hablar"),
                findEntrySlot(spanishSlots, QStringLiteral("verb.present.1psing")))
                    != QLatin1String("hablo") ||
            WordEntry::suggestion(germanEntryPack, WordEntry::definition(
                germanEntryPack, QStringLiteral("noun")),
                QJsonObject{{QStringLiteral("gender"), QStringLiteral("m")}},
                QStringLiteral("Hund"),
                findEntrySlot(germanNounSlots, QStringLiteral("noun.singular.nominative")))
                    != QLatin1String("der Hund")) {
            qCritical() << "Pack-driven offline word suggestions failed.";
            return 1;
        }
        AddWordDialog wizardSmoke(QStringLiteral("de-DE"));
        auto *wordType = wizardSmoke.findChild<QComboBox *>(QStringLiteral("wordType"));
        auto *wordForms = wizardSmoke.findChild<QTableWidget *>(QStringLiteral("wordForms"));
        if (!wordType || !wordForms || wordType->count() != 4 ||
            wordType->findData(QStringLiteral("pronoun")) < 0) {
            qCritical() << "Pack-driven Add word types did not populate the wizard.";
            return 1;
        }
        wordType->setCurrentIndex(wordType->findData(QStringLiteral("pronoun")));
        if (wordForms->rowCount() != 4) {
            qCritical() << "Personal pronoun form rows did not appear in Add word.";
            return 1;
        }
        for (auto *choice : wizardSmoke.findChildren<QComboBox *>())
            if (choice->findData(QStringLiteral("possessive")) >= 0)
                choice->setCurrentIndex(choice->findData(QStringLiteral("possessive")));
        if (wordForms->rowCount() != 32) {
            qCritical() << "The pronoun family did not change required Add word forms.";
            return 1;
        }
        packPicker->setCurrentIndex(packPicker->findData(QStringLiteral("de-DE")));
        auto *packGroup = modeSmoke.findChild<QGroupBox *>(QStringLiteral("practiceGroup"));
        if (!packGroup || packGroup->findChildren<QPushButton *>().size() != 7) {
            qCritical() << "Runtime language pack did not populate practice modes.";
            return 1;
        }
        bool scheduledSelected = false;
        for (auto *button : modeSmoke.findChildren<QRadioButton *>())
            if (button->text() == QLatin1String("Scheduled mode"))
                scheduledSelected = button->isChecked();
        if (!scheduledSelected || QSettings().value(QStringLiteral("practiceMode"))
                                  != QLatin1String("scheduled")) {
            qCritical() << "Saved LangTrainer mode was not migrated to Scheduled mode.";
            return 1;
        }
        const QString fluencyTestFile = testSettings.filePath(QStringLiteral("fluency.sqlite"));
        {
            FluencyStore fluency(fluencyTestFile);
            if (!fluency.ready()) {
                qCritical().noquote() << fluency.error();
                return 1;
            }
            const QString form = FluencyKey::verb(QStringLiteral("present"), QStringLiteral("1psing"));
            const QString otherForm = FluencyKey::verb(QStringLiteral("present"), QStringLiteral("3psing"));
            if (fluency.wordRating(QStringLiteral("de-DE"), QStringLiteral("verb"),
                                   QStringLiteral("sehen")) != QLatin1String("N/A") ||
                fluency.formRating(QStringLiteral("de-DE"), QStringLiteral("verb"),
                                   QStringLiteral("sehen"), form) != QLatin1String("N/A")) {
                qCritical() << "Untested fluency did not show N/A.";
                return 1;
            }
            fluency.record(QStringLiteral("de-DE"), QStringLiteral("verb"),
                           QStringLiteral("sehen"), form, false);
            for (int i = 0; i < 10; ++i)
                fluency.record(QStringLiteral("de-DE"), QStringLiteral("verb"),
                               QStringLiteral("sehen"), form, true);
            fluency.record(QStringLiteral("de-DE"), QStringLiteral("verb"),
                           QStringLiteral("sehen"), otherForm, false);
        }
        {
            FluencyStore fluency(fluencyTestFile);
            if (fluency.formRating(QStringLiteral("de-DE"), QStringLiteral("verb"),
                                   QStringLiteral("sehen"), FluencyKey::verb(
                                       QStringLiteral("present"), QStringLiteral("1psing")))
                    != QLatin1String("100% (5/5)") ||
                fluency.wordRating(QStringLiteral("de-DE"), QStringLiteral("verb"),
                                   QStringLiteral("sehen")) != QLatin1String("80% (4/5)") ||
                fluency.wordRating(QStringLiteral("es-MX"), QStringLiteral("verb"),
                                   QStringLiteral("sehen")) != QLatin1String("N/A")) {
                qCritical() << "Fluency rolling window or persistence failed.";
                return 1;
            }
            const QString form = FluencyKey::verb(QStringLiteral("present"),
                                                  QStringLiteral("1psing"));
            for (int i = 0; i < 4; ++i)
                fluency.record(QStringLiteral("de-DE"), QStringLiteral("verb"),
                               QStringLiteral("kaufen"), form, true);
            if (fluency.formScore(QStringLiteral("de-DE"), QStringLiteral("verb"),
                                  QStringLiteral("kaufen"), form).strong()) {
                qCritical() << "A form became strong before five scored cards.";
                return 1;
            }
            fluency.record(QStringLiteral("de-DE"), QStringLiteral("verb"),
                           QStringLiteral("kaufen"), form, false);
            if (!fluency.formScore(QStringLiteral("de-DE"), QStringLiteral("verb"),
                                   QStringLiteral("kaufen"), form).strong()) {
                qCritical() << "Four correct answers in five did not mark a form strong.";
                return 1;
            }
            fluency.record(QStringLiteral("de-DE"), QStringLiteral("verb"),
                           QStringLiteral("kaufen"), form, false);
            if (fluency.formScore(QStringLiteral("de-DE"), QStringLiteral("verb"),
                                  QStringLiteral("kaufen"), form).strong()) {
                qCritical() << "Strong status did not follow the rolling five-card window.";
                return 1;
            }
        }
        {
            const QString connection = QStringLiteral("attempt-log-check");
            QSqlDatabase inspection = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection);
            inspection.setDatabaseName(fluencyTestFile);
            if (!inspection.open()) {
                qCritical() << "Could not inspect the attempt log.";
                return 1;
            }
            {
                QSqlQuery query(inspection);
                if (!query.exec(QStringLiteral(
                        "SELECT COUNT(*), "
                        "SUM(CASE WHEN outcome = 'correct' THEN 1 ELSE 0 END), "
                        "MIN(attempted_at_utc), MIN(selection_mode), MAX(selection_mode), "
                        "MIN(drill_mode), MAX(drill_mode) FROM attempts")) || !query.next() ||
                    query.value(0).toInt() != 18 || query.value(1).toInt() != 14 ||
                    query.value(2).toString().isEmpty() ||
                    query.value(3).toString() != QLatin1String("scheduled") ||
                    query.value(4).toString() != QLatin1String("scheduled") ||
                    query.value(5).toString() != QLatin1String("verb_conjugation") ||
                    query.value(6).toString() != QLatin1String("verb_conjugation")) {
                    qCritical() << "The attempt log did not retain full history or metadata.";
                    return 1;
                }
            }
            inspection.close();
            inspection = QSqlDatabase();
            QSqlDatabase::removeDatabase(connection);
        }
        GermanSentenceCatalog sentenceCatalog;
        QString sentenceError;
        if (!loadGermanSentenceCatalog(sentenceCatalog, sentenceError)) {
            qCritical().noquote() << sentenceError;
            return 1;
        }
        qInfo().noquote() << QStringLiteral("Loaded %1 German sentence cards across single-focus topics.")
                                 .arg(sentenceCatalog.cards.size());
        const auto firstSentence = sentenceCatalog.cards.first();
        SentenceExerciseDialog sentenceSmoke({firstSentence});
        for (auto *label : sentenceSmoke.findChildren<QLabel *>())
            if (label->text().startsWith(QLatin1String("Use:"))) {
                qCritical() << "German sentence prompt still shows a vocabulary cue.";
                return 1;
            }
        auto *sentenceEdit = sentenceSmoke.findChild<QPlainTextEdit *>();
        if (!sentenceEdit) {
            qCritical() << "German sentence answer field is missing.";
            return 1;
        }
        sentenceEdit->setPlainText(firstSentence.answers.first());
        for (auto *button : sentenceSmoke.findChildren<QPushButton *>())
            if (button->text() == QLatin1String("Check answer")) button->click();
        bool sentenceCorrect = false;
        for (auto *label : sentenceSmoke.findChildren<QLabel *>())
            if (label->text().startsWith(QLatin1String("Correct: 1 / 1 tried")))
                sentenceCorrect = true;
        if (!sentenceCorrect) {
            qCritical() << "German sentence grading failed on a stored answer.";
            return 1;
        }
        SentenceExerciseDialog noPeriodSmoke({firstSentence});
        auto *noPeriodEdit = noPeriodSmoke.findChild<QPlainTextEdit *>();
        QString noPeriodAnswer = firstSentence.answers.first();
        noPeriodAnswer.chop(1);
        noPeriodEdit->setPlainText(noPeriodAnswer);
        for (auto *button : noPeriodSmoke.findChildren<QPushButton *>())
            if (button->text() == QLatin1String("Check answer")) button->click();
        bool noPeriodCorrect = false;
        for (auto *label : noPeriodSmoke.findChildren<QLabel *>())
            if (label->text().startsWith(QLatin1String("Correct: 1 / 1 tried")))
                noPeriodCorrect = true;
        if (!noPeriodCorrect) {
            qCritical() << "German sentence grading required a final full stop.";
            return 1;
        }
        SentenceExerciseDialog alternativeSmoke({firstSentence});
        auto *alternativeEdit = alternativeSmoke.findChild<QPlainTextEdit *>();
        alternativeEdit->setPlainText(QStringLiteral("A different valid translation."));
        for (auto *button : alternativeSmoke.findChildren<QPushButton *>()) {
            if (button->text() == QLatin1String("Check answer")) button->click();
            if (button->text() == QLatin1String("Count as correct")) button->click();
        }
        bool overrideWorked = false;
        for (auto *label : alternativeSmoke.findChildren<QLabel *>())
            if (label->text().startsWith(QLatin1String("Correct: 1 / 1 tried")))
                overrideWorked = true;
        if (!overrideWorked) {
            qCritical() << "German sentence manual correction failed.";
            return 1;
        }
        for (const QString &language : {QStringLiteral("es-MX"), QStringLiteral("ru-RU"),
                                        QStringLiteral("de-DE"), QStringLiteral("pl-PL")}) {
            VerbCatalog catalog;
            QString error;
            if (!loadVerbCatalog(language, catalog, error)) {
                qCritical().noquote() << error;
                return 1;
            }
            int cardsPerVerb = 0;
            for (const QString &tense : catalog.tenses)
                cardsPerVerb += catalog.subjectsForTense(tense).size();
            ParadigmSpec paradigm;
            if (!loadParadigmSpec(language, QStringLiteral("verb_conjugation"),
                                  paradigm, error) ||
                paradigm.words.size() != catalog.verbs.size() ||
                paradigm.formSlots.size() != cardsPerVerb) {
                qCritical().noquote() << "Generic verb paradigm differs from legacy catalog:" << language << error;
                return 1;
            }
            const QVector<ParadigmCard> cards = buildParadigmDeck(
                paradigm, {catalog.verbs.first()}, catalog.tenses);
            if (cards.size() != cardsPerVerb) {
                qCritical() << "Generic verb deck has the wrong card count:" << language;
                return 1;
            }
            for (const ParadigmCard &card : cards) {
                const QString tense = card.features.value(QStringLiteral("tense"));
                const QString subject = card.features.value(QStringLiteral("subject"));
                const QString legacy = catalog.forms.value(
                    QStringLiteral("Verbs-%1-%2").arg(tense, subject)).value(card.key);
                if (card.answers.isEmpty() || card.answers.first() != legacy ||
                    card.fluencyKey != FluencyKey::verb(tense, subject)) {
                    qCritical() << "Generic verb form or fluency key differs:" << language << card.slotId;
                    return 1;
                }
            }
            qInfo().noquote() << QStringLiteral("Loaded %1 %2 verbs, %3 tenses, and %4 cards per verb.")
                                     .arg(catalog.verbs.size()).arg(language)
                                     .arg(catalog.tenses.size()).arg(cardsPerVerb);
        }
        for (const QString &language : {QStringLiteral("ru-RU"), QStringLiteral("de-DE"),
                                        QStringLiteral("pl-PL")}) {
            NounCatalog nouns;
            QString error;
            if (!loadNounCatalog(language, nouns, error)) {
                qCritical().noquote() << error;
                return 1;
            }
            qInfo().noquote() << QStringLiteral("Loaded %1 %2 nouns, %3 cases, and %5 prepositions (number categories: %4).")
                                     .arg(nouns.nouns.size()).arg(language).arg(nouns.cases.size())
                                     .arg(nouns.numbers.size()).arg(nouns.prepositions.size());
        }
        PronounCatalog pronouns;
        QString pronounError;
        if (!loadGermanPronounCatalog(pronouns, pronounError)) {
            qCritical().noquote() << pronounError;
            return 1;
        }
        qInfo().noquote() << QStringLiteral("Loaded %1 German pronoun bases across %2 cases.")
                                 .arg(pronouns.pronouns.size()).arg(pronouns.cases.size());
        AdjectiveCatalog adjectives;
        QString adjectiveError;
        if (!loadGermanAdjectiveCatalog(adjectives, adjectiveError)) {
            qCritical().noquote() << adjectiveError;
            return 1;
        }
        qInfo().noquote() << QStringLiteral("Loaded %1 German adjectives across 3 article patterns and 4 cases.")
                                 .arg(adjectives.adjectives.size());
        QHash<QString, QVector<GermanSentenceCard>> generatedSentences;
        QString generationError;
        VerbCatalog germanVerbs;
        if (!loadVerbCatalog(QStringLiteral("de-DE"), germanVerbs, generationError) ||
            !generateGermanMainClauseDecks(germanVerbs, adjectives,
                                           generatedSentences, generationError)) {
            qCritical().noquote() << generationError;
            return 1;
        }
        ParadigmSpec germanVerbSpec;
        if (!loadParadigmSpec(QStringLiteral("de-DE"), QStringLiteral("verb_conjugation"),
                              germanVerbSpec, generationError)) {
            qCritical().noquote() << generationError;
            return 1;
        }
        const auto verbWord = std::find_if(germanVerbSpec.words.cbegin(),
            germanVerbSpec.words.cend(), [](const VocabEntry &word) {
                return word.key == QLatin1String("sehen");
            });
        if (verbWord == germanVerbSpec.words.cend()) {
            qCritical() << "German test verb is missing from its paradigm.";
            return 1;
        }
        const auto rollingSummary = summarizeParadigmWord(germanVerbSpec, *verbWord,
                                                          FluencyStore(fluencyTestFile));
        if (rollingSummary.total != 32 || rollingSummary.tried != 2 ||
            rollingSummary.strong != 1) {
            qCritical() << "Strong-form summary did not use all conjugation targets.";
            return 1;
        }
        SentenceConstructionDialog sentenceOptions(sentenceCatalog, generatedSentences);
        auto *sessionSize = sentenceOptions.findChild<QComboBox *>(QStringLiteral("sentenceSessionSize"));
        if (!sessionSize || sessionSize->findData(30) < 0) {
            qCritical() << "German sentence session-size selector is missing.";
            return 1;
        }
        sessionSize->setCurrentIndex(sessionSize->findData(30));
        for (auto *button : sentenceOptions.findChildren<QRadioButton *>())
            if (button->text() == QLatin1String("Present")) button->setChecked(true);
        if (sentenceOptions.selectedCards().size() != 100 ||
            sentenceOptions.sessionCards().size() != 30) {
            qCritical() << "Generated German sentence chooser has no initial deck.";
            return 1;
        }
        for (const QString &focus : {QStringLiteral("present"), QStringLiteral("simple-past"),
                                     QStringLiteral("perfect"), QStringLiteral("future"),
                                     QStringLiteral("main")}) {
            const auto deck = generatedSentences.value(focus);
            if (deck.size() != 100) {
                qCritical() << "Invalid generated German deck:" << focus;
                return 1;
            }
            QSet<QString> prompts;
            for (const auto &card : deck) {
                if (card.english.isEmpty() || card.answers.isEmpty() ||
                    !card.english.at(0).isUpper() || !card.answers.first().at(0).isUpper() ||
                    prompts.contains(card.english)) {
                    qCritical() << "Invalid or repeated generated German card:" << focus << card.english;
                    return 1;
                }
                prompts.insert(card.english);
            }
        }
        for (const int size : {10, 20, 30, 50, 100, 0}) {
            sessionSize->setCurrentIndex(sessionSize->findData(size));
            const int expected = size == 0 ? 100 : size;
            if (sentenceOptions.sessionCards().size() != expected) {
                qCritical() << "German sentence session size failed:" << size;
                return 1;
            }
        }
        sessionSize->setCurrentIndex(sessionSize->findData(30));
        const auto selectSentenceChoices = [&sentenceOptions](const QString &buttonName,
                                                               const QSet<QString> &wanted) {
            auto *button = sentenceOptions.findChild<QPushButton *>(buttonName);
            if (!button) qFatal("German sentence multi-select button is missing.");
            QTimer::singleShot(0, &sentenceOptions, [wanted] {
                auto *chooser = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                if (!chooser) qFatal("German sentence multi-select dialog did not open.");
                for (auto *box : chooser->findChildren<QCheckBox *>())
                    box->setChecked(wanted.contains(box->objectName()));
                chooser->accept();
            });
            button->click();
        };
        for (auto *button : sentenceOptions.findChildren<QRadioButton *>())
            if (button->text() == QLatin1String("Subordinate clause")) button->setChecked(true);
        selectSentenceChoices(QStringLiteral("sentenceConjunctions"),
                              {QStringLiteral("weil"), QStringLiteral("dass")});
        if (sentenceOptions.selectedCards().size() != 6 ||
            sentenceOptions.sessionCards().size() != 6) {
            qCritical() << "German conjunction filtering failed.";
            return 1;
        }
        selectSentenceChoices(QStringLiteral("sentenceConjunctions"),
                              {QStringLiteral("weil"), QStringLiteral("dass"),
                               QStringLiteral("wenn"), QStringLiteral("obwohl"),
                               QStringLiteral("bevor"), QStringLiteral("als")});
        sessionSize->setCurrentIndex(sessionSize->findData(10));
        QSet<QString> drawnConjunctions;
        const auto subordinateSession = sentenceOptions.sessionCards();
        for (const auto &card : subordinateSession) drawnConjunctions.insert(card.detail);
        if (sentenceOptions.selectedCards().size() != 18 ||
            subordinateSession.size() != 10 || drawnConjunctions.size() != 6) {
            qCritical() << "German mixed conjunction session failed.";
            return 1;
        }
        for (auto *button : sentenceOptions.findChildren<QRadioButton *>())
            if (button->text() == QLatin1String("Relative clause")) button->setChecked(true);
        selectSentenceChoices(QStringLiteral("sentenceRelativePronouns"),
                              {QStringLiteral("nominative:der"), QStringLiteral("genitive:deren")});
        if (sentenceOptions.selectedCards().size() != 3 ||
            sentenceOptions.sessionCards().size() != 3) {
            qCritical() << "German relative-case filtering failed.";
            return 1;
        }
        selectSentenceChoices(QStringLiteral("sentenceRelativePronouns"),
                              {QStringLiteral("nominative:der"), QStringLiteral("nominative:die"),
                               QStringLiteral("nominative:das"), QStringLiteral("accusative:den"),
                               QStringLiteral("accusative:die"), QStringLiteral("accusative:das"),
                               QStringLiteral("dative:dem"), QStringLiteral("dative:der"),
                               QStringLiteral("genitive:dessen"), QStringLiteral("genitive:deren")});
        QSet<QString> drawnPronouns;
        const auto relativeSession = sentenceOptions.sessionCards();
        for (const auto &card : relativeSession)
            drawnPronouns.insert(card.detail + QLatin1Char(':') + card.relativePronoun);
        if (sentenceOptions.selectedCards().size() != 12 ||
            relativeSession.size() != 10 || drawnPronouns.size() != 10) {
            qCritical() << "German mixed relative-pronoun session failed.";
            return 1;
        }
        const auto scoredCorrectly = [](QDialog &drill, const QString &response) {
            auto *edit = drill.findChild<QLineEdit *>();
            if (!edit) return false;
            edit->setText(response);
            for (auto *button : drill.findChildren<QPushButton *>())
                if (button->text() == QLatin1String("Check answer")) {
                    button->click();
                    break;
                }
            for (auto *label : drill.findChildren<QLabel *>())
                if (label->text().startsWith(QLatin1String("Correct: "))) {
                    return label->text().startsWith(QLatin1String("Correct: 1 / 1 tried"));
                }
            return false;
        };
        const auto reveal = [](QDialog &drill) {
            for (auto *button : drill.findChildren<QPushButton *>())
                if (button->text() == QLatin1String("Show answer")) {
                    button->click();
                    return;
                }
        };
        ParadigmExerciseDialog verbFluency(germanVerbSpec, buildParadigmDeck(
            germanVerbSpec, {QStringLiteral("sehen")},
            {QStringLiteral("present")}));
        reveal(verbFluency);
        FluencyStore currentFluency;
        if (currentFluency.wordRating(QStringLiteral("de-DE"), QStringLiteral("verb"),
                                      QStringLiteral("sehen")) != QLatin1String("0% (0/1)")) {
            qCritical() << "Verb reveal did not record a fluency miss.";
            return 1;
        }
        const auto verbSummary = summarizeParadigmWord(germanVerbSpec, *verbWord,
                                                       currentFluency);
        if (verbSummary.total != 32 || verbSummary.tried != 1 || verbSummary.strong != 0) {
            qCritical() << "Verb summary did not account for untried tenses.";
            return 1;
        }
        const QString noun = QStringLiteral("Hund");
        NounExerciseDialog nounFluency(adjectives.nouns, {noun},
            {QStringLiteral("singular-nominative")}, NounExerciseDialog::Mode::Declension);
        if (!scoredCorrectly(nounFluency, adjectives.nouns.form(
                noun, QStringLiteral("nominative"), QStringLiteral("singular"))) ||
            currentFluency.formRating(QStringLiteral("de-DE"), QStringLiteral("noun"), noun,
                FluencyKey::noun(QStringLiteral("singular"), QStringLiteral("nominative")))
                != QLatin1String("100% (1/1)")) {
            qCritical() << "Noun answer did not update form fluency.";
            return 1;
        }
        NounFormsDialog nounForms(adjectives.nouns, noun);
        auto *nounTable = nounForms.findChild<QTreeWidget *>();
        if (!nounTable || !nounTable->topLevelItem(0) ||
            nounTable->topLevelItem(0)->child(0)->text(2) != QLatin1String("100% (1/1)")) {
            qCritical() << "Noun form fluency is missing from View forms.";
            return 1;
        }
        SelectionDialogConfig fluencySelection;
        fluencySelection.title = QStringLiteral("Fluency check");
        fluencySelection.itemName = QStringLiteral("nouns");
        fluencySelection.settingsKey = QStringLiteral("dataCheck/fluencySelection");
        fluencySelection.continueLabel = QStringLiteral("Continue");
        const auto nounSummary = summarizeNoun(currentFluency, adjectives.nouns, noun);
        if (nounSummary.total != 8 || nounSummary.tried != 1 || nounSummary.strong != 0) {
            qCritical() << "Noun summary counted an untried form as strong.";
            return 1;
        }
        fluencySelection.options.append({noun, noun,
            nounSummary.strongText(), nounSummary.triedText()});
        fluencySelection.options.append({QStringLiteral("Katze"), QStringLiteral("Katze"),
            QStringLiteral("N/A"), QStringLiteral("0 / 8")});
        SelectionDialog fluencyList(fluencySelection);
        auto *list = fluencyList.findChild<QTreeWidget *>();
        if (!list || list->columnCount() != 3 || !list->topLevelItem(0) ||
            list->topLevelItem(0)->text(1) != QLatin1String("0 / 8") ||
            list->topLevelItem(0)->text(2) != QLatin1String("1 / 8") ||
            fluencyList.selectedValues().size() != 2) {
            qCritical() << "Vocabulary selection columns do not show form coverage.";
            return 1;
        }
        for (auto *button : fluencyList.findChildren<QPushButton *>())
            if (button->text() == QLatin1String("Clear all")) button->click();
        if (!fluencyList.selectedValues().isEmpty()) {
            qCritical() << "Selection checklist did not clear its checked rows.";
            return 1;
        }
        for (auto *button : fluencyList.findChildren<QPushButton *>())
            if (button->text() == QLatin1String("Select all")) button->click();
        if (fluencyList.selectedValues().size() != 2) {
            qCritical() << "Selection checklist did not restore its checked rows.";
            return 1;
        }
        QString personalPronoun;
        for (const QString &candidate : pronouns.pronouns)
            if (pronouns.kind.value(candidate) == QLatin1String("personal")) {
                personalPronoun = candidate;
                break;
            }
        PronounExerciseDialog pronounFluency(pronouns, {personalPronoun},
                                             {QStringLiteral("nominative")});
        if (personalPronoun.isEmpty() ||
            !scoredCorrectly(pronounFluency, pronouns.answers(
                personalPronoun, QStringLiteral("nominative")).first()) ||
            currentFluency.formRating(QStringLiteral("de-DE"), QStringLiteral("pronoun"),
                personalPronoun, FluencyKey::pronoun(QStringLiteral("nominative"), {}, {}))
                != QLatin1String("100% (1/1)")) {
            qCritical() << "Pronoun answer did not update form fluency.";
            return 1;
        }
        const auto pronounSummary = summarizePronoun(currentFluency, pronouns, personalPronoun);
        if (pronounSummary.total != 4 || pronounSummary.tried != 1 ||
            pronounSummary.strong != 0) {
            qCritical() << "Pronoun summary did not count all cases.";
            return 1;
        }
        PronounFormsDialog pronounForms(pronouns, personalPronoun);
        auto *pronounTable = pronounForms.findChild<QTreeWidget *>();
        if (!pronounTable || !pronounTable->topLevelItem(0) ||
            pronounTable->topLevelItem(0)->text(2) != QLatin1String("100% (1/1)")) {
            qCritical() << "Pronoun form fluency is missing from View forms.";
            return 1;
        }
        AdjectiveTargets adjectiveTarget;
        adjectiveTarget.patterns = {QStringLiteral("definite")};
        adjectiveTarget.cases = {QStringLiteral("nominative")};
        adjectiveTarget.referents = {QStringLiteral("m")};
        adjectiveTarget.sessionLimit = 1;
        AdjectiveExerciseDialog adjectiveFluency(adjectives, {QStringLiteral("klein")},
                                                  adjectiveTarget);
        if (!scoredCorrectly(adjectiveFluency, adjectives.form(QStringLiteral("klein"),
                QStringLiteral("definite"), QStringLiteral("nominative"), QStringLiteral("m"))) ||
            currentFluency.formRating(QStringLiteral("de-DE"), QStringLiteral("adjective"),
                QStringLiteral("klein"), FluencyKey::germanAdjective(
                    QStringLiteral("definite"), QStringLiteral("nominative"), QStringLiteral("m")))
                != QLatin1String("100% (1/1)")) {
            qCritical() << "German adjective answer did not update form fluency.";
            return 1;
        }
        const auto adjectiveSummary = summarizeGermanAdjective(currentFluency, adjectives,
                                                               QStringLiteral("klein"));
        if (adjectiveSummary.total != 48 || adjectiveSummary.tried != 1 ||
            adjectiveSummary.strong != 0) {
            qCritical() << "German adjective summary did not count all targets.";
            return 1;
        }
        AdjectiveFormsDialog adjectiveForms(adjectives, QStringLiteral("klein"));
        auto *adjectiveTable = adjectiveForms.findChild<QTreeWidget *>();
        if (!adjectiveTable || !adjectiveTable->topLevelItem(0) ||
            !adjectiveTable->topLevelItem(0)->child(0)->text(1)
                 .contains(QLatin1String("100% (1/1)"))) {
            qCritical() << "German adjective fluency is missing from View forms.";
            return 1;
        }
        GermanPrepositionOptions germanOptions;
        germanOptions.articleTypes = {QStringLiteral("definite")};
        germanOptions.numbers = {QStringLiteral("singular")};
        germanOptions.sessionLimit = 1;
        const auto germanAnswerCorrect = [&adjectives, &germanOptions, &scoredCorrectly](const QString &response) {
            GermanPrepositionExerciseDialog drill(adjectives, {QStringLiteral("Hund")},
                {QStringLiteral("mit")}, {QStringLiteral("klein")}, germanOptions);
            return scoredCorrectly(drill, response);
        };
        if (germanAnswerCorrect(QStringLiteral("dem kleinen Hund")) ||
            !germanAnswerCorrect(QStringLiteral("mit dem kleinen Hund"))) {
            qCritical() << "German phrase grading did not require the preposition.";
            return 1;
        }
        NounCatalog russianNouns;
        QString russianNounError;
        if (!loadRussianNounCatalog(russianNouns, russianNounError)) {
            qCritical().noquote() << russianNounError;
            return 1;
        }
        const auto russianAnswerCorrect = [&russianNouns, &scoredCorrectly](
            const QString &noun, const QString &preposition, const QString &response) {
            NounExerciseDialog drill(russianNouns, {noun}, {preposition},
                                      NounExerciseDialog::Mode::Prepositions);
            return scoredCorrectly(drill, response);
        };
        const bool nounOnlyAccepted = russianAnswerCorrect(QStringLiteral("стол"), QStringLiteral("с-with"),
                                                             QStringLiteral("столом"));
        const bool soAccepted = russianAnswerCorrect(QStringLiteral("стол"), QStringLiteral("с-with"),
                                                     QStringLiteral("со столом"));
        const bool sAccepted = russianAnswerCorrect(QStringLiteral("дом"), QStringLiteral("с-with"),
                                                    QStringLiteral("с домом"));
        const bool besideAccepted = russianAnswerCorrect(QStringLiteral("стол"), QStringLiteral("рядом-с"),
                                                         QStringLiteral("рядом со столом"));
        if (nounOnlyAccepted || !soAccepted || !sAccepted || !besideAccepted) {
            qCritical() << "Russian phrase grading or с/со selection failed:"
                        << nounOnlyAccepted << soAccepted << sAccepted << besideAccepted;
            return 1;
        }
        PolishAdjectiveCatalog polishAdjectives;
        QString polishAdjectiveError;
        if (!loadPolishAdjectiveCatalog(polishAdjectives, polishAdjectiveError)) {
            qCritical().noquote() << polishAdjectiveError;
            return 1;
        }
        qInfo().noquote() << QStringLiteral("Loaded %1 Polish adjectives across 7 cases and 2 numbers.")
                                 .arg(polishAdjectives.adjectives.size());
        PolishExerciseOptions polishTarget;
        polishTarget.cases = {QStringLiteral("nominative")};
        polishTarget.numbers = {QStringLiteral("singular")};
        polishTarget.nounClasses = {QStringLiteral("m_personal")};
        polishTarget.sessionLimit = 1;
        PolishExerciseDialog polishFluency(polishAdjectives,
            PolishExerciseDialog::Mode::Adjectives, {QStringLiteral("dobry")}, {}, {}, polishTarget);
        reveal(polishFluency);
        if (currentFluency.formRating(QStringLiteral("pl-PL"), QStringLiteral("adjective"),
            QStringLiteral("dobry"), FluencyKey::polishAdjective(
                QStringLiteral("singular"), QStringLiteral("nominative"),
                QStringLiteral("m_personal"))) != QLatin1String("0% (0/1)")) {
            qCritical() << "Polish adjective reveal did not update form fluency.";
            return 1;
        }
        const auto polishSummary = summarizePolishAdjective(currentFluency, polishAdjectives,
                                                            QStringLiteral("dobry"));
        if (polishSummary.total == 0 || polishSummary.tried != 1 ||
            polishSummary.strong != 0) {
            qCritical() << "Polish adjective summary did not count its targets.";
            return 1;
        }
        PolishAdjectiveFormsDialog polishForms(polishAdjectives, QStringLiteral("dobry"));
        auto *polishTable = polishForms.findChild<QTreeWidget *>();
        if (!polishTable || !polishTable->topLevelItem(0) ||
            polishTable->topLevelItem(0)->child(0)->text(3) != QLatin1String("0% (0/1)")) {
            qCritical() << "Polish adjective fluency is missing from View forms.";
            return 1;
        }
        const auto polishForm = [&polishAdjectives](const char *noun, const char *caseKey,
                                                    const char *number) {
            return polishAdjectives.form(QStringLiteral("dobry"), QString::fromUtf8(noun),
                                         QString::fromUtf8(caseKey), QString::fromUtf8(number));
        };
        if (polishForm("pies", "accusative", "singular") != QLatin1String("dobrego") ||
            polishForm("dom", "accusative", "singular") != QLatin1String("dobry") ||
            polishForm("człowiek", "nominative", "plural") != QLatin1String("dobrzy") ||
            polishForm("kobieta", "nominative", "plural") != QLatin1String("dobre") ||
            polishAdjectives.nouns.form(QStringLiteral("człowiek"), QStringLiteral("instrumental"),
                                        QStringLiteral("plural")) != QStringLiteral("ludźmi") ||
            polishAdjectives.nouns.prepositionCase.value(QStringLiteral("z_with")) != QLatin1String("instrumental") ||
            polishAdjectives.nouns.prepositionCase.value(QStringLiteral("z_from")) != QLatin1String("genitive")) {
            qCritical() << "Polish morphology or preposition examples did not match the expected forms:"
                        << polishForm("pies", "accusative", "singular")
                        << polishForm("dom", "accusative", "singular")
                        << polishForm("człowiek", "nominative", "plural")
                        << polishForm("kobieta", "nominative", "plural")
                        << polishAdjectives.nouns.form(QStringLiteral("człowiek"), QStringLiteral("instrumental"),
                                                       QStringLiteral("plural"))
                        << polishAdjectives.nouns.prepositionCase.value(QStringLiteral("z_with"))
                        << polishAdjectives.nouns.prepositionCase.value(QStringLiteral("z_from"));
            return 1;
        }
        PolishExerciseOptions smokeOptions;
        smokeOptions.cases = {QStringLiteral("accusative")};
        smokeOptions.numbers = {QStringLiteral("singular")};
        smokeOptions.nounClasses = {QStringLiteral("m_animate")};
        PolishExerciseDialog adjectiveSmoke(polishAdjectives,
            PolishExerciseDialog::Mode::Adjectives, {QStringLiteral("dobry")}, {}, {},
            smokeOptions);
        PolishExerciseDialog prepositionSmoke(polishAdjectives,
            PolishExerciseDialog::Mode::PrepositionPhrases, {QStringLiteral("dobry")},
            {QStringLiteral("pies")}, {QStringLiteral("z_with")}, smokeOptions);
        if (adjectiveSmoke.cardCount() != 1 || prepositionSmoke.cardCount() != 1) {
            qCritical() << "Polish exercise deck generation failed.";
            return 1;
        }
        const auto answersCorrectly = [&polishAdjectives, &smokeOptions, &scoredCorrectly](const QString &response) {
            PolishExerciseDialog drill(polishAdjectives,
                PolishExerciseDialog::Mode::PrepositionPhrases,
                {QStringLiteral("dobry")}, {QStringLiteral("pies")},
                {QStringLiteral("z_with")}, smokeOptions);
            return scoredCorrectly(drill, response);
        };
        if (answersCorrectly(QStringLiteral("dobrym psem")) ||
            !answersCorrectly(QStringLiteral("z dobrym psem"))) {
            qCritical() << "Polish phrase grading did not require the preposition.";
            return 1;
        }
        {
            const QString connection = QStringLiteral("direct-drill-check");
            QSqlDatabase inspection = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection);
            inspection.setDatabaseName(testSettings.filePath(QStringLiteral("app-attempts.sqlite")));
            if (!inspection.open()) {
                qCritical() << "Could not inspect direct-drill attempts.";
                return 1;
            }
            {
                QSqlQuery query(inspection);
                if (!query.exec(QStringLiteral(
                        "SELECT COUNT(*), "
                        "SUM(CASE WHEN outcome = 'revealed' THEN 1 ELSE 0 END) "
                        "FROM attempts")) || !query.next() ||
                    query.value(0).toInt() != 5 || query.value(1).toInt() != 2) {
                    qCritical() << "Direct drills, reveals, or stateless modes logged incorrectly.";
                    return 1;
                }
            }
            inspection.close();
            inspection = QSqlDatabase();
            QSqlDatabase::removeDatabase(connection);
        }
        // Saved words must round-trip through the same catalogs that feed the drills.
        {
            QString error;
            VerbCatalog spanishVerbs;
            if (!loadVerbCatalog(QStringLiteral("es-MX"), spanishVerbs, error)) {
                qCritical().noquote() << error;
                return 1;
            }
            CustomWord verb{QStringLiteral("es-MX"), QStringLiteral("verb"),
                            QStringLiteral("probar_custom"), QStringLiteral("test"), {}, {}};
            for (const QString &tense : spanishVerbs.tenses)
                for (const QString &subject : spanishVerbs.subjectsForTense(tense)) {
                    const QString key = QStringLiteral("Verbs-%1-%2").arg(tense, subject);
                    verb.forms.insert(VocabularyStore::slotForLegacyForm(QStringLiteral("verb"), key),
                                      {spanishVerbs.forms.value(key).value(QStringLiteral("hablar"))});
                }
            CustomWord incomplete = verb;
            incomplete.forms.remove(incomplete.forms.cbegin().key());
            if (CustomVocabulary::save(incomplete, error)) {
                qCritical() << "Incomplete custom verb was accepted.";
                return 1;
            }
            error.clear();
            if (!CustomVocabulary::save(verb, error)) {
                qCritical().noquote() << "Could not save custom verb:" << error;
                return 1;
            }
            VerbCatalog reloadedVerbs;
            if (!loadVerbCatalog(QStringLiteral("es-MX"), reloadedVerbs, error) ||
                !reloadedVerbs.verbs.contains(verb.lemma) ||
                reloadedVerbs.forms.value(QStringLiteral("Verbs-present-1psing")).value(verb.lemma)
                    != QLatin1String("hablo")) {
                qCritical().noquote() << "Custom verb did not enter the drill catalog:" << error;
                return 1;
            }
            CustomWord noun{QStringLiteral("de-DE"), QStringLiteral("noun"),
                            QStringLiteral("Probe"), QStringLiteral("test"),
                            QJsonObject{{QStringLiteral("gender"), QStringLiteral("f")}}, {}};
            for (const QString &number : adjectives.nouns.numbers)
                for (const QString &caseKey : adjectives.nouns.cases)
                    noun.forms.insert(QStringLiteral("noun.%1.%2").arg(number, caseKey),
                        {adjectives.nouns.form(QStringLiteral("Zeit"), caseKey, number)});
            if (!CustomVocabulary::save(noun, error)) {
                qCritical().noquote() << "Could not save custom noun:" << error;
                return 1;
            }
            NounCatalog reloadedNouns;
            if (!loadNounCatalog(QStringLiteral("de-DE"), reloadedNouns, error) ||
                !reloadedNouns.nouns.contains(noun.lemma) ||
                reloadedNouns.gender.value(noun.lemma) != QLatin1String("f")) {
                qCritical().noquote() << "Custom noun did not enter the drill catalog:" << error;
                return 1;
            }
            CustomWord adjective{QStringLiteral("de-DE"), QStringLiteral("adjective"),
                                 QStringLiteral("probehaft"), QStringLiteral("test-like"),
                                 QJsonObject{{QStringLiteral("stem"), QStringLiteral("probehaft")}}, {}};
            for (const QString &pattern : adjectivePatterns())
                for (const QString &caseKey : adjectives.nouns.cases)
                    for (const QString &referent : adjectiveReferents())
                        adjective.forms.insert(QStringLiteral("adjective.%1.%2.%3")
                            .arg(pattern, caseKey, referent),
                            {regularGermanAdjectiveForm(adjective.features.value(
                                QStringLiteral("stem")).toString(), pattern, caseKey, referent)});
            if (!CustomVocabulary::save(adjective, error)) {
                qCritical().noquote() << "Could not save custom adjective:" << error;
                return 1;
            }
            AdjectiveCatalog reloadedAdjectives;
            if (!loadGermanAdjectiveCatalog(reloadedAdjectives, error) ||
                !reloadedAdjectives.adjectives.contains(adjective.lemma) ||
                reloadedAdjectives.form(adjective.lemma, QStringLiteral("none"),
                    QStringLiteral("dative"), QStringLiteral("f")) != QLatin1String("probehafter")) {
                qCritical().noquote() << "Custom adjective did not enter the drill catalog:" << error;
                return 1;
            }
            if (!currentFluency.record(QStringLiteral("de-DE"), QStringLiteral("adjective"),
                                       adjective.lemma, FluencyKey::germanAdjective(
                                           QStringLiteral("none"), QStringLiteral("dative"),
                                           QStringLiteral("f")), true) ||
                currentFluency.wordRating(QStringLiteral("de-DE"), QStringLiteral("adjective"),
                                          adjective.lemma) != QLatin1String("100% (1/1)")) {
                qCritical() << "Custom vocabulary did not participate in fluency tracking.";
                return 1;
            }
            CustomWord pronoun{QStringLiteral("de-DE"), QStringLiteral("pronoun"),
                               QStringLiteral("probe_pronoun"), QStringLiteral("test pronoun"),
                               QJsonObject{{QStringLiteral("kind"), QStringLiteral("personal")}}, {}};
            for (const QString &caseKey : pronouns.cases)
                pronoun.forms.insert(QStringLiteral("personal_pronoun.%1").arg(caseKey),
                    {pronouns.answers(QStringLiteral("personal-ich"), caseKey).first()});
            if (!CustomVocabulary::save(pronoun, error)) {
                qCritical().noquote() << "Could not save custom pronoun:" << error;
                return 1;
            }
            PronounCatalog reloadedPronouns;
            if (!loadGermanPronounCatalog(reloadedPronouns, error) ||
                !reloadedPronouns.pronouns.contains(pronoun.lemma) ||
                reloadedPronouns.answers(pronoun.lemma, QStringLiteral("dative")).isEmpty()) {
                qCritical().noquote() << "Custom pronoun did not enter the drill catalog:" << error;
                return 1;
            }
            CustomWord polishAdjective{QStringLiteral("pl-PL"), QStringLiteral("adjective"),
                                       QStringLiteral("testowy_custom"), QStringLiteral("test"), {}, {}};
            for (auto it = polishAdjectives.forms.cbegin(); it != polishAdjectives.forms.cend(); ++it)
                polishAdjective.forms.insert(VocabularyStore::slotForLegacyForm(
                    QStringLiteral("adjective"), it.key()),
                    {it.value().value(QStringLiteral("dobry"))});
            if (!CustomVocabulary::save(polishAdjective, error)) {
                qCritical().noquote() << "Could not save custom Polish adjective:" << error;
                return 1;
            }
            PolishAdjectiveCatalog reloadedPolishAdjectives;
            if (!loadPolishAdjectiveCatalog(reloadedPolishAdjectives, error) ||
                !reloadedPolishAdjectives.adjectives.contains(polishAdjective.lemma) ||
                reloadedPolishAdjectives.form(polishAdjective.lemma, QStringLiteral("pies"),
                    QStringLiteral("accusative"), QStringLiteral("singular")).isEmpty()) {
                qCritical().noquote() << "Custom Polish adjective did not enter the drill catalog:" << error;
                return 1;
            }
        }
        // Existing installations stored custom words in attempts.sqlite. Import once,
        // retain their answers, and leave their attempt history attached.
        {
            QTemporaryDir legacyData;
            if (!legacyData.isValid()) return 1;
            QString error;
            VerbCatalog source;
            if (!loadVerbCatalog(QStringLiteral("es-MX"), source, error)) {
                qCritical().noquote() << error;
                return 1;
            }
            const QString oldPath = legacyData.filePath(QStringLiteral("attempts.sqlite"));
            FluencyStore::setDatabasePathForTesting(oldPath);
            const QString legacyWord = QStringLiteral("legacy_custom_verb");
            const QString presentKey = FluencyKey::verb(QStringLiteral("present"),
                                                         QStringLiteral("1psing"));
            {
                FluencyStore oldAttempts;
                if (!oldAttempts.error().isEmpty() ||
                    !oldAttempts.record(QStringLiteral("es-MX"), QStringLiteral("verb"),
                                        legacyWord, presentKey, true)) {
                    qCritical() << "Could not prepare the legacy attempt fixture.";
                    return 1;
                }
            }
            QJsonObject oldForms;
            for (const QString &tense : source.tenses)
                for (const QString &subject : source.subjectsForTense(tense)) {
                    const QString key = QStringLiteral("Verbs-%1-%2").arg(tense, subject);
                    oldForms.insert(key, source.forms.value(key).value(QStringLiteral("hablar")));
                }
            const QString connection = QStringLiteral("legacy-custom-test");
            {
                QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection);
                db.setDatabaseName(oldPath);
                if (!db.open()) return 1;
                QSqlQuery query(db);
                if (!query.exec(QStringLiteral("UPDATE attempts SET language = 'Spanish'")))
                    return 1;
                if (!query.exec(QStringLiteral(
                        "CREATE TABLE custom_words (language TEXT, part TEXT, lemma TEXT, "
                        "english TEXT, detail TEXT, forms_json TEXT, created_at_utc TEXT)")))
                    return 1;
                query.prepare(QStringLiteral(
                    "INSERT INTO custom_words VALUES (?, ?, ?, ?, ?, ?, ?)"));
                query.addBindValue(QStringLiteral("Spanish"));
                query.addBindValue(QStringLiteral("verb"));
                query.addBindValue(legacyWord);
                query.addBindValue(QStringLiteral("legacy test"));
                query.addBindValue(QString());
                query.addBindValue(QString::fromUtf8(QJsonDocument(oldForms).toJson(QJsonDocument::Compact)));
                query.addBindValue(QStringLiteral("2025-01-01T00:00:00Z"));
                if (!query.exec()) return 1;
                db.close();
            }
            QSqlDatabase::removeDatabase(connection);
            VerbCatalog migrated, reloaded;
            FluencyStore preserved;
            if (!loadVerbCatalog(QStringLiteral("es-MX"), migrated, error) ||
                !loadVerbCatalog(QStringLiteral("es-MX"), reloaded, error) ||
                migrated.verbs.count(legacyWord) != 1 ||
                reloaded.verbs.count(legacyWord) != 1 ||
                migrated.forms.value(QStringLiteral("Verbs-present-1psing")).value(legacyWord)
                    != source.forms.value(QStringLiteral("Verbs-present-1psing")).value(QStringLiteral("hablar")) ||
                preserved.formScore(QStringLiteral("es-MX"), QStringLiteral("verb"),
                                    legacyWord, presentKey).attempts != 1) {
                qCritical().noquote() << "Legacy custom vocabulary migration failed:" << error;
                return 1;
            }
            const QString allCsv = legacyData.filePath(QStringLiteral("all.csv"));
            const QString userCsv = legacyData.filePath(QStringLiteral("user.csv"));
            if (!VocabularyStore::exportLanguageCsv(QStringLiteral("es-MX"), true, allCsv, error) ||
                !VocabularyStore::exportLanguageCsv(QStringLiteral("es-MX"), false, userCsv, error)) {
                qCritical().noquote() << "Vocabulary export failed:" << error;
                return 1;
            }
            QFile allFile(allCsv), userFile(userCsv);
            if (!allFile.open(QIODevice::ReadOnly) || !userFile.open(QIODevice::ReadOnly)) return 1;
            const int allRows = allFile.readAll().count('\n');
            const int userRows = userFile.readAll().count('\n');
            if (allRows != 33 || userRows != 2) {
                qCritical() << "Vocabulary export included the wrong word set:"
                            << allRows << userRows;
                return 1;
            }
            QTemporaryDir importedData;
            if (!importedData.isValid()) return 1;
            FluencyStore::setDatabasePathForTesting(
                importedData.filePath(QStringLiteral("attempts.sqlite")));
            int added = 0, skipped = 0;
            if (!VocabularyStore::importLanguageCsv(QStringLiteral("es-MX"), allCsv,
                                                     added, skipped, error) ||
                added != 1 || skipped != 31 ||
                !VocabularyStore::importLanguageCsv(QStringLiteral("es-MX"), userCsv,
                                                     added, skipped, error) ||
                added != 0 || skipped != 1) {
                qCritical().noquote() << "Vocabulary import or duplicate handling failed:" << error;
                return 1;
            }
            VerbCatalog imported;
            if (!loadVerbCatalog(QStringLiteral("es-MX"), imported, error) ||
                imported.verbs.count(legacyWord) != 1) {
                qCritical().noquote() << "Imported word is absent from drill catalog:" << error;
                return 1;
            }
            QFile corruptUser(userCsv);
            if (!corruptUser.open(QIODevice::ReadOnly)) return 1;
            QByteArray corruptRows = corruptUser.readAll();
            corruptRows.replace("verb.present.1psing", "verb.present.fake");
            const QString badCsv = importedData.filePath(QStringLiteral("incomplete.csv"));
            QFile badFile(badCsv);
            if (!badFile.open(QIODevice::WriteOnly) ||
                badFile.write(corruptRows) != corruptRows.size()) return 1;
            badFile.close();
            if (VocabularyStore::importLanguageCsv(QStringLiteral("es-MX"), badCsv,
                                                   added, skipped, error)) {
                qCritical() << "Import accepted an incomplete form paradigm.";
                return 1;
            }
            for (const auto &sample : {
                     qMakePair(QStringLiteral("ru-RU"), 57),
                     qMakePair(QStringLiteral("de-DE"), 195),
                     qMakePair(QStringLiteral("pl-PL"), 66)}) {
                const QString csv = importedData.filePath(sample.first + QStringLiteral(".csv"));
                if (!VocabularyStore::exportLanguageCsv(sample.first, true, csv, error) ||
                    !VocabularyStore::importLanguageCsv(sample.first, csv, added, skipped, error) ||
                    added != 0 || skipped != sample.second) {
                    qCritical().noquote() << "Pack vocabulary round-trip failed for"
                                           << sample.first << error;
                    return 1;
                }
            }
        }
        return 0;
    }

    MainWindow window;
    window.show();
    return app.exec();
}

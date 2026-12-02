#include "selectiondialog.h"

#include <QDialogButtonBox>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QTreeWidget>
#include <QOperatingSystemVersion>
#include <QPushButton>
#include <QSet>
#include <QSettings>
#include <QSignalBlocker>
#include <QStyleFactory>
#include <QVBoxLayout>

SelectionDialog::SelectionDialog(const SelectionDialogConfig &config, QWidget *parent)
    : QDialog(parent), itemName_(config.itemName), settingsKey_(config.settingsKey)
{
    setWindowTitle(config.title);
    bool showFluency = false;
    for (const SelectionOption &option : config.options)
        if (!option.strongForms.isEmpty() || !option.formsTried.isEmpty()) {
            showFluency = true;
            break;
        }
    resize(showFluency ? 650 : 560, 520);
    setMinimumSize(420, 380);

    auto *layout = new QVBoxLayout(this);
    auto *instruction = new QLabel(config.instruction);
    instruction->setWordWrap(true);
    layout->addWidget(instruction);

    auto *search = new QLineEdit;
    search->setPlaceholderText(config.searchPlaceholder);
    search->setClearButtonEnabled(true);
    layout->addWidget(search);

    auto *selectionRow = new QHBoxLayout;
    auto *selectAll = new QPushButton("Select all");
    auto *clearAll = new QPushButton("Clear all");
    selectAll->setToolTip(QStringLiteral("Selects all %1, including those hidden by the search.")
                              .arg(itemName_));
    clearAll->setToolTip(QStringLiteral("Clears all %1, including those hidden by the search.")
                             .arg(itemName_));
    selectionRow->addWidget(selectAll);
    selectionRow->addWidget(clearAll);
    selectionRow->addStretch();
    layout->addLayout(selectionRow);

    itemList_ = new QTreeWidget;
    itemList_->setColumnCount(showFluency ? 3 : 1);
    itemList_->setRootIsDecorated(false);
    itemList_->setItemsExpandable(false);
    if (showFluency) {
        itemList_->setHeaderLabels({QStringLiteral("Vocabulary"), QStringLiteral("Strong forms"),
                                    QStringLiteral("Forms tried")});
        itemList_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
        itemList_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
        itemList_->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
        itemList_->headerItem()->setToolTip(1,
            QStringLiteral("At least 8 scored cards and 80% correct in the last 10 for that form."));
    } else {
        itemList_->setHeaderHidden(true);
    }
    itemList_->setAlternatingRowColors(true);
#if defined(Q_OS_MACOS) && QT_VERSION < QT_VERSION_CHECK(6, 12, 1)
    // QTBUG-150017: native item-view check indicators disappear on macOS 27.
    if (QOperatingSystemVersion::current() >= QOperatingSystemVersion(QOperatingSystemVersion::MacOS, 27)) {
        if (auto *fusionStyle = QStyleFactory::create(QStringLiteral("Fusion"))) {
            fusionStyle->setParent(itemList_);
            itemList_->setStyle(fusionStyle);
        }
    }
#endif
    layout->addWidget(itemList_);

    QSettings settings;
    const bool hasSavedSelection = settings.contains(settingsKey_);
    QSet<QString> saved;
    for (const QString &value : settings.value(settingsKey_).toStringList())
        saved.insert(value);
    for (const SelectionOption &option : config.options) {
        auto *item = new QTreeWidgetItem(itemList_);
        item->setText(0, option.label);
        if (showFluency) {
            item->setText(1, option.strongForms);
            item->setText(2, option.formsTried);
        }
        item->setData(0, Qt::UserRole, option.value);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(0, !hasSavedSelection || saved.contains(option.value)
                                ? Qt::Checked : Qt::Unchecked);
    }

    countLabel_ = new QLabel;
    layout->addWidget(countLabel_);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    continueButton_ = buttons->addButton(config.continueLabel, QDialogButtonBox::AcceptRole);
    if (config.showDetails) {
        auto *detailsButton = buttons->addButton(config.detailsLabel, QDialogButtonBox::ActionRole);
        detailsButton->setEnabled(false);
        detailsButton->setToolTip("Highlight one row to view its details.");
        connect(itemList_, &QTreeWidget::currentItemChanged, this,
                [detailsButton](QTreeWidgetItem *current) {
                    detailsButton->setEnabled(current != nullptr);
                });
        connect(detailsButton, &QPushButton::clicked, this,
                [this, showDetails = config.showDetails] {
                    if (const auto *item = itemList_->currentItem())
                        showDetails(item->data(0, Qt::UserRole).toString(), this);
                });
    }
    layout->addWidget(buttons);

    connect(search, &QLineEdit::textChanged, this, [this](const QString &query) {
        for (int i = 0; i < itemList_->topLevelItemCount(); ++i) {
            auto *item = itemList_->topLevelItem(i);
            item->setHidden(!item->text(0).contains(query, Qt::CaseInsensitive));
        }
        if (auto *current = itemList_->currentItem(); current && current->isHidden())
            itemList_->setCurrentItem(nullptr);
    });
    connect(selectAll, &QPushButton::clicked, this, [this] {
        const QSignalBlocker blocker(itemList_);
        for (int i = 0; i < itemList_->topLevelItemCount(); ++i)
            itemList_->topLevelItem(i)->setCheckState(0, Qt::Checked);
        updateCount();
    });
    connect(clearAll, &QPushButton::clicked, this, [this] {
        const QSignalBlocker blocker(itemList_);
        for (int i = 0; i < itemList_->topLevelItemCount(); ++i)
            itemList_->topLevelItem(i)->setCheckState(0, Qt::Unchecked);
        updateCount();
    });
    connect(itemList_, &QTreeWidget::itemChanged, this, [this] { updateCount(); });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(continueButton_, &QPushButton::clicked, this, [this] {
        QSettings settings;
        settings.setValue(settingsKey_, selectedValues());
        accept();
    });
    updateCount();
    search->setFocus();
}

QStringList SelectionDialog::selectedValues() const
{
    QStringList result;
    for (int i = 0; i < itemList_->topLevelItemCount(); ++i) {
        const auto *item = itemList_->topLevelItem(i);
        if (item->checkState(0) == Qt::Checked)
            result.append(item->data(0, Qt::UserRole).toString());
    }
    return result;
}

void SelectionDialog::updateCount()
{
    const int count = selectedValues().size();
    countLabel_->setText(QStringLiteral("%1 of %2 %3 selected")
                             .arg(count).arg(itemList_->topLevelItemCount()).arg(itemName_));
    continueButton_->setEnabled(count > 0);
}

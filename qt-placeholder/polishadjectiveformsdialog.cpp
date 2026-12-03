#include "polishadjectiveformsdialog.h"
#include "packdata.h"
#include "fluency.h"

#include <QDialogButtonBox>
#include <QFont>
#include <QHeaderView>
#include <QLabel>
#include <QTreeWidget>
#include <QVBoxLayout>

PolishAdjectiveFormsDialog::PolishAdjectiveFormsDialog(
    const PolishAdjectiveCatalog &catalog, const QString &adjective, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("%1 — adjective forms").arg(adjective));
    resize(610, 530);
    auto *layout = new QVBoxLayout(this);
    auto *heading = new QLabel(QStringLiteral("%1 — %2")
                                   .arg(adjective, catalog.english.value(adjective)));
    QFont font = heading->font();
    font.setBold(true);
    heading->setFont(font);
    layout->addWidget(heading);
    FluencyStore fluency;
    layout->addWidget(new QLabel(QStringLiteral("Forms: %1")
        .arg(summarizePolishAdjective(fluency, catalog, adjective).description())));
    auto *table = new QTreeWidget;
    table->setHeaderLabels({QStringLiteral("Number / case"), QStringLiteral("Noun type"),
                            QStringLiteral("Adjective"), QStringLiteral("Fluency")});
    table->setAlternatingRowColors(true);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setColumnWidth(0, 150);
    table->setColumnWidth(1, 180);
    table->setColumnWidth(2, 150);
    table->header()->setStretchLastSection(true);
    for (const QString &number : catalog.nouns.numbers) {
        auto *group = new QTreeWidgetItem(table);
        group->setText(0, packFeatureLabel(QStringLiteral("pl-PL"),
            QStringLiteral("number"), number));
        for (const QString &caseKey : catalog.nouns.cases) {
            const QStringList types = packMorphologyList(QStringLiteral("pl-PL"),
                {number == QLatin1String("singular") ? QStringLiteral("noun_class_choices")
                                                    : QStringLiteral("noun_class_display_plural")});
            for (const QString &type : types) {
                const QString mappedType = packMorphologyValue(QStringLiteral("pl-PL"),
                    {QStringLiteral("adjective_noun_class"), number, type});
                const QString key = number + QLatin1Char('-') + caseKey + QLatin1Char('-') +
                    mappedType;
                auto *item = new QTreeWidgetItem(group);
                item->setText(0, caseName(caseKey));
                item->setText(1, polishNounClassName(type));
                item->setText(2, catalog.forms.value(key).value(adjective));
                item->setText(3, fluency.formRating(QStringLiteral("pl-PL"),
                    QStringLiteral("adjective"), adjective,
                    FluencyKey::polishAdjective(number, caseKey, type)));
            }
        }
    }
    table->expandAll();
    layout->addWidget(table);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

#include "polishadjectiveformsdialog.h"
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
        group->setText(0, number == QLatin1String("plural")
                              ? QStringLiteral("Plural") : QStringLiteral("Singular"));
        for (const QString &caseKey : catalog.nouns.cases) {
            const QStringList types = number == QLatin1String("singular")
                ? QStringList{QStringLiteral("m_personal"), QStringLiteral("m_animate"),
                              QStringLiteral("m_inanimate"), QStringLiteral("f"), QStringLiteral("n")}
                : QStringList{QStringLiteral("m_personal"), QStringLiteral("other")};
            for (const QString &type : types) {
                const QString key = number + QLatin1Char('-') + caseKey + QLatin1Char('-') +
                    (number == QLatin1String("singular") && type == QLatin1String("m_personal")
                         ? QStringLiteral("m_animate") : type);
                auto *item = new QTreeWidgetItem(group);
                item->setText(0, caseName(caseKey));
                item->setText(1, type == QLatin1String("other")
                                     ? QStringLiteral("Non-masculine-personal")
                                     : polishNounClassName(type));
                item->setText(2, catalog.forms.value(key).value(adjective));
                item->setText(3, fluency.formRating(QStringLiteral("Polish"),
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

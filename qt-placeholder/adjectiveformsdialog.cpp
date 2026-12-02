#include "adjectiveformsdialog.h"
#include "fluency.h"

#include <QDialogButtonBox>
#include <QFont>
#include <QHeaderView>
#include <QLabel>
#include <QTreeWidget>
#include <QVBoxLayout>

AdjectiveFormsDialog::AdjectiveFormsDialog(const AdjectiveCatalog &catalog,
                                           const QString &adjective, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("%1 — adjective endings").arg(adjective));
    resize(840, 540);
    setMinimumSize(620, 380);
    auto *layout = new QVBoxLayout(this);
    auto *heading = new QLabel(QStringLiteral("%1 — %2")
                                   .arg(adjective, catalog.english.value(adjective)));
    QFont headingFont = heading->font();
    headingFont.setBold(true);
    heading->setFont(headingFont);
    layout->addWidget(heading);
    FluencyStore fluency;
    layout->addWidget(new QLabel(QStringLiteral("Forms: %1")
        .arg(summarizeGermanAdjective(fluency, catalog, adjective).description())));
    auto *note = new QLabel("Forms used before a noun. In the mixed group, ein has no plural; "
                            "kein and possessive determiners follow the same adjective endings.");
    note->setWordWrap(true);
    layout->addWidget(note);

    auto *forms = new QTreeWidget;
    forms->setHeaderLabels({QStringLiteral("Pattern / case"), QStringLiteral("Masculine"),
                            QStringLiteral("Feminine"), QStringLiteral("Neuter"),
                            QStringLiteral("Plural")});
    forms->setAlternatingRowColors(true);
    forms->setEditTriggers(QAbstractItemView::NoEditTriggers);
    forms->setColumnWidth(0, 230);
    for (int column = 1; column < 5; ++column) forms->setColumnWidth(column, 135);
    forms->header()->setStretchLastSection(true);
    for (const QString &pattern : adjectivePatterns()) {
        auto *group = new QTreeWidgetItem(forms);
        group->setText(0, adjectivePatternName(pattern));
        QFont groupFont = group->font(0);
        groupFont.setBold(true);
        group->setFont(0, groupFont);
        for (const QString &caseKey : catalog.nouns.cases) {
            auto *row = new QTreeWidgetItem(group);
            row->setText(0, caseName(caseKey));
            const QStringList referents = adjectiveReferents();
            row->setSizeHint(0, QSize(0, forms->fontMetrics().height() * 2 + 9));
            for (int column = 0; column < referents.size(); ++column) {
                const QString rating = fluency.formRating(QStringLiteral("German"),
                    QStringLiteral("adjective"), adjective,
                    FluencyKey::germanAdjective(pattern, caseKey, referents.at(column)));
                row->setText(column + 1,
                    QStringLiteral("%1\n%2").arg(catalog.form(adjective, pattern, caseKey,
                        referents.at(column)), rating));
                row->setToolTip(column + 1, QStringLiteral("Fluency: %1").arg(rating));
            }
        }
    }
    forms->expandAll();
    layout->addWidget(forms);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

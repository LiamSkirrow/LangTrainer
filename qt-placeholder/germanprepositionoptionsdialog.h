#pragma once

#include <QDialog>
#include <QHash>
#include <QStringList>

class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class QVBoxLayout;

struct GermanPrepositionOptions {
    QStringList articleTypes;
    QStringList numbers;
    int sessionLimit = 30;
};

class GermanPrepositionOptionsDialog : public QDialog {
public:
    GermanPrepositionOptionsDialog(int nounCount, int adjectiveCount,
                                   int prepositionCount, QWidget *parent = nullptr);
    GermanPrepositionOptions options() const;

private:
    void addChecks(QVBoxLayout *layout, const QString &setting,
                   const QStringList &keys, const QStringList &labels,
                   QHash<QString, QCheckBox *> &destination);
    QStringList checked(const QStringList &keys,
                        const QHash<QString, QCheckBox *> &boxes) const;
    void updateCount();

    int nounCount_;
    int adjectiveCount_;
    int prepositionCount_;
    QHash<QString, QCheckBox *> articleBoxes_;
    QHash<QString, QCheckBox *> numberBoxes_;
    QComboBox *sessionLimit_ = nullptr;
    QLabel *countLabel_ = nullptr;
    QPushButton *startButton_ = nullptr;
};

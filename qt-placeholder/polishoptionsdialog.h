#pragma once

#include <QDialog>
#include <QHash>
#include <QStringList>

class QCheckBox;
class QComboBox;
class QPushButton;
class QVBoxLayout;

struct PolishExerciseOptions {
    QStringList cases;
    QStringList numbers;
    QStringList nounClasses;
    int sessionLimit = 30;
};

class PolishOptionsDialog : public QDialog {
public:
    explicit PolishOptionsDialog(bool prepositionMode, QWidget *parent = nullptr);
    PolishExerciseOptions options() const;

private:
    void addChecks(QVBoxLayout *layout, const QString &setting, const QStringList &keys,
                   const QStringList &labels, QHash<QString, QCheckBox *> &boxes);
    QStringList checked(const QStringList &keys, const QHash<QString, QCheckBox *> &boxes) const;
    void updateStart();

    bool prepositionMode_;
    QString settingsPrefix_;
    QHash<QString, QCheckBox *> caseBoxes_;
    QHash<QString, QCheckBox *> numberBoxes_;
    QHash<QString, QCheckBox *> classBoxes_;
    QComboBox *sessionLimit_ = nullptr;
    QPushButton *startButton_ = nullptr;
};

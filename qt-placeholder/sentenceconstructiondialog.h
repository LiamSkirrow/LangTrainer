#pragma once
#include "germansentencedata.h"
#include <QDialog>
#include <QHash>
#include <QSet>
class QButtonGroup;
class QComboBox;
class QLabel;
class QPushButton;
class SentenceConstructionDialog : public QDialog {
public:
    SentenceConstructionDialog(const GermanSentenceCatalog &catalog,
                               const QHash<QString, QVector<GermanSentenceCard>> &generated,
                               QWidget *parent = nullptr);
    QVector<GermanSentenceCard> selectedCards() const;
    QVector<GermanSentenceCard> sessionCards() const;
private:
    void editSelection(const QString &title, const QVector<QPair<QString, QString>> &choices,
                       QSet<QString> &selected);
    void updateSelection();
    const GermanSentenceCatalog &catalog_;
    const QHash<QString, QVector<GermanSentenceCard>> &generated_;
    QButtonGroup *focusGroup_ = nullptr;
    QSet<QString> conjunctions_;
    QSet<QString> relativePronouns_;
    QPushButton *conjunctionButton_ = nullptr;
    QPushButton *relativeButton_ = nullptr;
    QComboBox *sessionSize_ = nullptr;
    QLabel *conjunctionLabel_ = nullptr;
    QLabel *relativeCaseLabel_ = nullptr;
    QLabel *countLabel_ = nullptr;
    QPushButton *startButton_ = nullptr;
};

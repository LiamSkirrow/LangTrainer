#pragma once
#include "germansentencedata.h"
#include <QDialog>
#include <QVector>
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QWidget;
class SentenceExerciseDialog : public QDialog {
public:
    explicit SentenceExerciseDialog(QVector<GermanSentenceCard> cards, QWidget *parent = nullptr);
private:
    struct IncorrectCard { GermanSentenceCard card; QString response; };
    void showQuestion();
    void checkAnswer();
    void revealAnswer();
    void countAsCorrect();
    void finishSession();
    void updateScore();
    QVector<GermanSentenceCard> cards_;
    QVector<IncorrectCard> incorrect_;
    int index_ = 0;
    int attempted_ = 0;
    int correct_ = 0;
    int skipped_ = 0;
    bool currentWrong_ = false;
    QLabel *progress_ = nullptr;
    QLabel *queue_ = nullptr;
    QLabel *english_ = nullptr;
    QLabel *feedback_ = nullptr;
    QLabel *score_ = nullptr;
    QPlainTextEdit *answer_ = nullptr;
    QWidget *keyboard_ = nullptr;
    QPushButton *check_ = nullptr;
    QPushButton *show_ = nullptr;
    QPushButton *override_ = nullptr;
    QPushButton *next_ = nullptr;
};

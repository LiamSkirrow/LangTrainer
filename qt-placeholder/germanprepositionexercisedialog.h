#pragma once

#include "adjectivedata.h"
#include "germanprepositionoptionsdialog.h"

#include <QDialog>
#include <QVector>

class QLabel;
class QLineEdit;
class QPushButton;
class QWidget;

class GermanPrepositionExerciseDialog : public QDialog {
public:
    GermanPrepositionExerciseDialog(const AdjectiveCatalog &catalog,
                                    const QStringList &selectedNouns,
                                    const QStringList &selectedPrepositions,
                                    const QStringList &selectedAdjectives,
                                    const GermanPrepositionOptions &options,
                                    QWidget *parent = nullptr);

private:
    struct Prompt {
        QString prepositionKey;
        QString preposition;
        QString prepositionMeaning;
        QString noun;
        QString nounHeadword;
        QString nounMeaning;
        QString adjective;
        QString adjectiveMeaning;
        QString articleType;
        QString number;
        QString caseKey;
        QString answer;
    };
    struct IncorrectCard {
        Prompt prompt;
        QString response;
    };

    void showQuestion();
    void checkAnswer();
    void revealAnswer();
    void updateScore();
    void finishSession();

    QVector<Prompt> prompts_;
    QVector<IncorrectCard> incorrectCards_;
    int questionIndex_ = 0;
    int attempted_ = 0;
    int correct_ = 0;
    int skipped_ = 0;
    QLabel *questionNumber_ = nullptr;
    QLabel *queueLabel_ = nullptr;
    QLabel *prepositionLabel_ = nullptr;
    QLabel *nounLabel_ = nullptr;
    QLabel *adjectiveLabel_ = nullptr;
    QLabel *numberLabel_ = nullptr;
    QLabel *articleLabel_ = nullptr;
    QLabel *feedbackLabel_ = nullptr;
    QLabel *scoreLabel_ = nullptr;
    QLineEdit *answerEdit_ = nullptr;
    QWidget *keyboard_ = nullptr;
    QPushButton *checkButton_ = nullptr;
    QPushButton *showButton_ = nullptr;
    QPushButton *nextButton_ = nullptr;
};

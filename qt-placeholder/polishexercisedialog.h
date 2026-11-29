#pragma once

#include "polishadjectivedata.h"
#include "polishoptionsdialog.h"

#include <QDialog>
#include <QVector>

class QLabel;
class QLineEdit;
class QPushButton;
class QWidget;

class PolishExerciseDialog : public QDialog {
public:
    enum class Mode { Adjectives, PrepositionPhrases };
    PolishExerciseDialog(const PolishAdjectiveCatalog &catalog, Mode mode,
                         const QStringList &adjectives, const QStringList &nouns,
                         const QStringList &prepositions, const PolishExerciseOptions &options,
                         QWidget *parent = nullptr);
    int cardCount() const { return prompts_.size(); }

private:
    struct Prompt {
        QString adjective;
        QString adjectiveMeaning;
        QString noun;
        QString nounMeaning;
        QString nounClass;
        QString number;
        QString caseKey;
        QString preposition;
        QString prepositionMeaning;
        QString nounForm;
        QString answer;
    };
    struct IncorrectCard { Prompt prompt; QString response; };

    void showQuestion();
    void resolve(bool reveal);
    void finishSession();
    void updateScore();
    QString promptDescription(const Prompt &prompt) const;

    Mode mode_;
    QVector<Prompt> prompts_;
    QVector<IncorrectCard> incorrectCards_;
    int questionIndex_ = 0;
    int attempted_ = 0;
    int correct_ = 0;
    int skipped_ = 0;
    QLabel *questionNumber_ = nullptr;
    QLabel *queueLabel_ = nullptr;
    QLabel *adjectiveLabel_ = nullptr;
    QLabel *nounLabel_ = nullptr;
    QLabel *targetLabel_ = nullptr;
    QLabel *numberLabel_ = nullptr;
    QLabel *phraseLabel_ = nullptr;
    QLabel *feedbackLabel_ = nullptr;
    QLabel *scoreLabel_ = nullptr;
    QLineEdit *answerEdit_ = nullptr;
    QWidget *keyboard_ = nullptr;
    QPushButton *checkButton_ = nullptr;
    QPushButton *showButton_ = nullptr;
    QPushButton *nextButton_ = nullptr;
};

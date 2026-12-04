#pragma once

#include "packdata.h"
#include "vocabstore.h"
#include "fluency.h"

#include <QDialog>
#include <QHash>
#include <QJsonObject>
#include <QStringList>
#include <QVector>

class QLabel;
class QLineEdit;
class QPushButton;
class QWidget;

struct ParadigmSlot {
    QString id;
    QString formSetId;
    QHash<QString, QString> features;
    QStringList values;
    QString fluencyKey;
};

struct ParadigmSpec {
    LanguagePack pack;
    PackMode mode;
    QString part;
    QString formSetId;
    QStringList formSetIds;
    QStringList dimensions;
    QVector<ParadigmSlot> formSlots;
    QVector<VocabEntry> words;
    QJsonObject prompt;
    QJsonObject answerPolicy;
    QJsonObject modeData;
};

struct ParadigmCard {
    QString key;
    QString lemma;
    QString english;
    QString slotId;
    QString fluencyKey;
    QStringList answers;
    QHash<QString, QString> features;
    QHash<QString, QString> promptValues;
};

bool loadParadigmSpec(const QString &languageId, const QString &modeId,
                      ParadigmSpec &spec, QString &error);
QVector<ParadigmCard> buildParadigmDeck(const ParadigmSpec &spec,
                                      const QStringList &selectedWords,
                                      const QStringList &selectedPrimaryValues);
QVector<ParadigmCard> buildParadigmDeck(const ParadigmSpec &spec,
                                      const QStringList &selectedWords,
                                      const QHash<QString, QStringList> &targets);
FluencySummary summarizeParadigmWord(const ParadigmSpec &spec, const VocabEntry &word,
                                     const FluencyStore &fluency);
QString packWordDisplay(const LanguagePack &pack, const VocabEntry &word);
QString packArticle(const QJsonObject &morphology, const QJsonObject &rule,
                    const QString &caseKey, const QString &referent);
void showParadigmForms(const ParadigmSpec &spec, const QString &wordKey,
                       QWidget *parent = nullptr);

class ParadigmExerciseDialog : public QDialog {
public:
    ParadigmExerciseDialog(const ParadigmSpec &spec, QVector<ParadigmCard> cards,
                           QWidget *parent = nullptr);
    int cardCount() const { return cards_.size(); }

private:
    struct IncorrectCard { ParadigmCard card; QString response; };
    void showQuestion();
    void checkAnswer();
    void revealAnswer();
    void updateScore();
    void finishSession();
    QString normalize(const QString &answer) const;

    ParadigmSpec spec_;
    QVector<ParadigmCard> cards_;
    QVector<IncorrectCard> incorrect_;
    int index_ = 0;
    int attempted_ = 0;
    int correct_ = 0;
    int skipped_ = 0;
    QLabel *questionNumber_ = nullptr;
    QLabel *queueLabel_ = nullptr;
    QHash<QString, QLabel *> fieldLabels_;
    QLabel *feedbackLabel_ = nullptr;
    QLabel *scoreLabel_ = nullptr;
    QLineEdit *answerEdit_ = nullptr;
    QWidget *keyboard_ = nullptr;
    QPushButton *checkButton_ = nullptr;
    QPushButton *showButton_ = nullptr;
    QPushButton *nextButton_ = nullptr;
};

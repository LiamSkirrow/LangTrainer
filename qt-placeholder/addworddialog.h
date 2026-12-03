#pragma once

#include "wordentry.h"

#include <QDialog>
#include <QHash>
#include <QJsonObject>
#include <QVector>

class QComboBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;
class QWidget;

class AddWordDialog : public QDialog {
public:
    explicit AddWordDialog(const QString &defaultLanguage, QWidget *parent = nullptr);

private:
    void updateTypes();
    void updateFields();
    void updateForms();
    void suggestForms();
    void saveWord();
    QJsonObject currentPack() const;
    QJsonObject currentEntry() const;
    QJsonObject metadata() const;

    QComboBox *language_ = nullptr;
    QComboBox *type_ = nullptr;
    QComboBox *source_ = nullptr;
    QLineEdit *lemma_ = nullptr;
    QLineEdit *english_ = nullptr;
    QFormLayout *metadataLayout_ = nullptr;
    QHash<QString, QWidget *> metadataWidgets_;
    QLabel *sourceHint_ = nullptr;
    QLabel *formHint_ = nullptr;
    QTableWidget *forms_ = nullptr;
    QPushButton *suggest_ = nullptr;
    QVector<EntryFormSlot> slots_;
};

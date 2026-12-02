#pragma once

#include "customvocab.h"

#include <QDialog>
#include <QStringList>

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;

class AddWordDialog : public QDialog {
public:
    explicit AddWordDialog(const QString &defaultLanguage, QWidget *parent = nullptr);

private:
    void updateTypes();
    void updateFields();
    void updateForms();
    void suggestForms();
    void saveWord();
    QStringList expectedKeys(QString &error) const;
    QString detail() const;

    QComboBox *language_;
    QComboBox *type_;
    QComboBox *family_;
    QComboBox *gender_;
    QComboBox *nounClass_;
    QComboBox *source_;
    QLineEdit *lemma_;
    QLineEdit *english_;
    QLineEdit *stem_;
    QLabel *familyLabel_;
    QLabel *genderLabel_;
    QLabel *classLabel_;
    QLabel *stemLabel_;
    QLabel *sourceHint_;
    QLabel *formHint_;
    QTableWidget *forms_;
    QPushButton *suggest_;
    QStringList keys_;
};

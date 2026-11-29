#pragma once

#include "polishadjectivedata.h"

#include <QDialog>

class PolishAdjectiveFormsDialog : public QDialog {
public:
    PolishAdjectiveFormsDialog(const PolishAdjectiveCatalog &catalog,
                               const QString &adjective, QWidget *parent = nullptr);
};

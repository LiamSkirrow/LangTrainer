#pragma once
#include "adjectivedata.h"
#include "germansentencedata.h"
#include "verbdata.h"
#include <QHash>

// Creates a fresh, non-repeating deck for each supported main-clause focus.
bool generateGermanMainClauseDecks(const VerbCatalog &verbs, const AdjectiveCatalog &adjectives,
                                  QHash<QString, QVector<GermanSentenceCard>> &decks,
                                  QString &error);

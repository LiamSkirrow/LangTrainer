#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

struct PackMode {
    QString id;
    QString title;
    QString description;
    QString action;
    QString status;
    QString engine;
};

struct LanguagePack {
    QString id;
    QString displayName;
    QString autonym;
    QString locale;
    QString filePath;
    int sortOrder = 100;
    QVector<PackMode> modes;
    QJsonObject definition;
    int formSlotCount = 0;
};

struct PackDiscovery {
    QVector<LanguagePack> packs;
    QStringList errors;
};

// External packs are read afresh at startup. User packs override shipped packs
// with the same ID. LANGTRAINER_PACK_DIR is the highest-priority override root.
PackDiscovery discoverLanguagePacks();
bool loadLanguagePack(const QString &path, LanguagePack &pack, QString &error);

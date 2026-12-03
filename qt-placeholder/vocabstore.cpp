#include "vocabstore.h"

#include "fluency.h"
#include "packdata.h"

#include <QByteArray>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QSet>
#include <QUuid>

namespace {
class Connection {
public:
    Connection(const QString &path, bool readOnly, QString &error)
    {
        if (!readOnly && !QDir().mkpath(QFileInfo(path).absolutePath())) {
            error = QStringLiteral("Could not create the vocabulary database folder.");
            return;
        }
        name_ = QUuid::createUuid().toString(QUuid::WithoutBraces);
        db_ = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), name_);
        db_.setDatabaseName(path);
        if (readOnly) db_.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY"));
        if (!db_.open()) error = QStringLiteral("Could not open %1: %2")
                                    .arg(path, db_.lastError().text());
    }
    ~Connection()
    {
        if (name_.isEmpty()) return;
        db_.close();
        db_ = QSqlDatabase();
        QSqlDatabase::removeDatabase(name_);
    }
    QSqlDatabase db() const { return db_; }
private:
    QSqlDatabase db_;
    QString name_;
};

bool initialize(QSqlDatabase db, QString &error)
{
    QFile schema(QStringLiteral(":/data/vocabulary-schema-v1.sql"));
    if (!schema.open(QIODevice::ReadOnly)) {
        error = QStringLiteral("Bundled vocabulary schema is missing."); return false;
    }
    const QString sql = QString::fromUtf8(schema.readAll());
    for (const QString &statement : sql.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
        if (statement.trimmed().isEmpty()) continue;
        QSqlQuery query(db);
        if (!query.exec(statement)) {
            error = QStringLiteral("Could not initialize vocabulary database: %1")
                        .arg(query.lastError().text());
            return false;
        }
    }
    return true;
}

bool readEntries(QSqlDatabase db, const QString &languageId, const QString &part,
                 QVector<VocabEntry> &entries, QString &error)
{
    QSqlQuery query(db);
    query.prepare(QStringLiteral(
        "SELECT l.id, l.entry_key, l.lemma, l.english, l.features_json, "
        "f.slot_id, f.surface FROM lexemes l LEFT JOIN forms f ON f.lexeme_id = l.id "
        "WHERE l.language_id = ? AND l.part_of_speech = ? "
        "ORDER BY l.display_order, l.entry_key, f.slot_id, f.variant_index"));
    query.addBindValue(languageId);
    query.addBindValue(part);
    if (!query.exec()) { error = query.lastError().text(); return false; }
    QString previousId;
    while (query.next()) {
        const QString id = query.value(0).toString();
        if (id != previousId) {
            VocabEntry entry;
            entry.id = id;
            entry.key = query.value(1).toString();
            entry.lemma = query.value(2).toString();
            entry.english = query.value(3).toString();
            QJsonParseError parseError;
            const QJsonDocument parsed = QJsonDocument::fromJson(
                query.value(4).toByteArray(), &parseError);
            if (parseError.error != QJsonParseError::NoError || !parsed.isObject()) {
                error = QStringLiteral("Invalid metadata for %1.").arg(entry.key);
                return false;
            }
            entry.features = parsed.object();
            entries.append(entry);
            previousId = id;
        }
        if (!query.value(5).isNull())
            entries.last().forms[query.value(5).toString()].append(query.value(6).toString());
    }
    return true;
}

bool insertWord(QSqlDatabase db, const QString &id, const QString &languageId,
                const QString &legacyLanguage, const QString &part,
                const QString &entryKey, const QString &lemma,
                const QString &english, const QJsonObject &features,
                const QHash<QString, QStringList> &forms, int order, QString &error)
{
    QSqlQuery word(db);
    word.prepare(QStringLiteral(
        "INSERT INTO lexemes (id, language_id, part_of_speech, entry_key, lemma, english, "
        "features_json, display_order, legacy_attempt_id) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)"));
    word.addBindValue(id);
    word.addBindValue(languageId);
    word.addBindValue(part);
    word.addBindValue(entryKey);
    word.addBindValue(lemma);
    word.addBindValue(english);
    word.addBindValue(QString::fromUtf8(QJsonDocument(features).toJson(QJsonDocument::Compact)));
    word.addBindValue(order);
    word.addBindValue(VocabularyStore::legacyAttemptId(legacyLanguage, part, entryKey));
    if (!word.exec()) { error = word.lastError().text(); return false; }
    QSqlQuery form(db);
    form.prepare(QStringLiteral(
        "INSERT INTO forms (lexeme_id, slot_id, variant_index, surface) VALUES (?, ?, ?, ?)"));
    for (auto it = forms.cbegin(); it != forms.cend(); ++it) {
        for (int variant = 0; variant < it.value().size(); ++variant) {
            form.bindValue(0, id);
            form.bindValue(1, it.key());
            form.bindValue(2, variant);
            form.bindValue(3, it.value().at(variant));
            if (!form.exec()) { error = form.lastError().text(); return false; }
        }
    }
    return true;
}

bool migrateOldCustomWords(QSqlDatabase userDb, QString &error)
{
    QSqlQuery marker(userDb);
    marker.prepare(QStringLiteral("SELECT 1 FROM migration_state WHERE migration_key = ?"));
    marker.addBindValue(QStringLiteral("legacy_custom_words_v1"));
    if (!marker.exec()) { error = marker.lastError().text(); return false; }
    if (marker.next()) return true;
    marker.finish();
    const QString oldPath = FluencyStore::databasePath();
    if (!userDb.transaction()) { error = userDb.lastError().text(); return false; }
    if (QFileInfo::exists(oldPath)) {
        Connection old(oldPath, true, error);
        if (!error.isEmpty()) { userDb.rollback(); return false; }
        QSqlQuery exists(old.db());
        if (!exists.exec(QStringLiteral(
                "SELECT 1 FROM sqlite_master WHERE type = 'table' AND name = 'custom_words'"))) {
            error = exists.lastError().text(); userDb.rollback(); return false;
        }
        if (exists.next()) {
            QSqlQuery rows(old.db());
            if (!rows.exec(QStringLiteral(
                    "SELECT language, part, lemma, english, detail, forms_json "
                    "FROM custom_words ORDER BY created_at_utc, lemma"))) {
                error = rows.lastError().text(); userDb.rollback(); return false;
            }
            int order = 0;
            while (rows.next()) {
                const QString language = rows.value(0).toString();
                const QString part = rows.value(1).toString();
                const QString key = rows.value(2).toString();
                const QString detail = rows.value(4).toString();
                const QString languageId = VocabularyStore::packId(language);
                if (languageId.isEmpty()) {
                    error = QStringLiteral("Unknown legacy custom-word language: %1").arg(language);
                    userDb.rollback(); return false;
                }
                QJsonParseError parseError;
                const QJsonDocument parsed = QJsonDocument::fromJson(rows.value(5).toByteArray(), &parseError);
                if (parseError.error != QJsonParseError::NoError || !parsed.isObject()) {
                    error = QStringLiteral("Invalid legacy custom forms for %1.").arg(key);
                    userDb.rollback(); return false;
                }
                QJsonObject features;
                if (part == QLatin1String("noun")) {
                    features.insert(QStringLiteral("gender"), detail.section(QLatin1Char('|'), 0, 0));
                    if (language == QLatin1String("Polish"))
                        features.insert(QStringLiteral("noun_class"), detail.section(QLatin1Char('|'), 1, 1));
                } else if (part == QLatin1String("pronoun")) {
                    features.insert(QStringLiteral("kind"), detail);
                } else if (part == QLatin1String("adjective") && language == QLatin1String("German")) {
                    features.insert(QStringLiteral("stem"), detail);
                }
                QHash<QString, QStringList> forms;
                const QJsonObject oldForms = parsed.object();
                for (auto it = oldForms.begin(); it != oldForms.end(); ++it) {
                    const QString slot = VocabularyStore::slotForLegacyForm(language, part, it.key());
                    if (slot.isEmpty() || !it.value().isString()) {
                        error = QStringLiteral("Cannot migrate %1 form %2.").arg(key, it.key());
                        userDb.rollback(); return false;
                    }
                    forms[slot].append(it.value().toString());
                }
                if (!insertWord(userDb, QUuid::createUuid().toString(QUuid::WithoutBraces),
                                languageId, language, part, key, key, rows.value(3).toString(),
                                features, forms, order++, error)) {
                    userDb.rollback(); return false;
                }
            }
        }
    }
    QSqlQuery saveMarker(userDb);
    saveMarker.prepare(QStringLiteral(
        "INSERT INTO migration_state (migration_key, completed_at_utc) VALUES (?, ?)"));
    saveMarker.addBindValue(QStringLiteral("legacy_custom_words_v1"));
    saveMarker.addBindValue(QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));
    if (!saveMarker.exec() || !userDb.commit()) {
        error = saveMarker.lastError().text(); userDb.rollback(); return false;
    }
    return true;
}

bool openUser(Connection &connection, QString &error)
{
    return error.isEmpty() && initialize(connection.db(), error) &&
           migrateOldCustomWords(connection.db(), error);
}
}

QString VocabularyStore::packId(const QString &legacyLanguage)
{
    if (legacyLanguage == QLatin1String("Spanish")) return QStringLiteral("es-MX");
    if (legacyLanguage == QLatin1String("Russian")) return QStringLiteral("ru-RU");
    if (legacyLanguage == QLatin1String("German")) return QStringLiteral("de-DE");
    if (legacyLanguage == QLatin1String("Polish")) return QStringLiteral("pl-PL");
    return {};
}

QString VocabularyStore::slotForLegacyForm(const QString &language, const QString &part,
                                           const QString &key)
{
    if (part == QLatin1String("verb") && key.startsWith(QLatin1String("Verbs-")))
        return QStringLiteral("verb.%1").arg(QString(key.mid(6)).replace(QLatin1Char('-'), QLatin1Char('.')));
    if (part == QLatin1String("noun"))
        return QStringLiteral("noun.%1").arg(QString(key).replace(QLatin1Char('-'), QLatin1Char('.')));
    if (part == QLatin1String("pronoun")) {
        if (key.startsWith(QLatin1String("personal-")))
            return QStringLiteral("personal_pronoun.%1").arg(key.mid(9));
        return QStringLiteral("possessive_pronoun.%1")
            .arg(QString(key).replace(QLatin1Char('-'), QLatin1Char('.')));
    }
    if (part == QLatin1String("adjective") &&
        (language == QLatin1String("German") || language == QLatin1String("Polish")))
        return QStringLiteral("adjective.%1")
            .arg(QString(key).replace(QLatin1Char('-'), QLatin1Char('.')));
    return {};
}

QString VocabularyStore::legacyLanguage(const QString &id)
{
    if (id == QLatin1String("es-MX")) return QStringLiteral("Spanish");
    if (id == QLatin1String("ru-RU")) return QStringLiteral("Russian");
    if (id == QLatin1String("de-DE")) return QStringLiteral("German");
    if (id == QLatin1String("pl-PL")) return QStringLiteral("Polish");
    return {};
}

QString VocabularyStore::legacyAttemptId(const QString &language, const QString &part,
                                         const QString &key)
{
    QByteArray packed;
    for (const QString &piece : {language, part, key}) {
        const QByteArray bytes = piece.toUtf8();
        packed += QByteArray::number(bytes.size()) + ':' + bytes;
    }
    return QStringLiteral("builtin:%1").arg(QString::fromLatin1(packed.toBase64(
        QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals)));
}

QString VocabularyStore::userDatabasePath()
{
    return QFileInfo(FluencyStore::databasePath()).dir().filePath(QStringLiteral("vocabulary.sqlite"));
}

bool VocabularyStore::definition(const QString &language, QJsonObject &result, QString &error)
{
    const QString id = packId(language);
    if (id.isEmpty()) { error = QStringLiteral("Unknown language: %1").arg(language); return false; }
    const PackDiscovery discovery = discoverLanguagePacks();
    for (const LanguagePack &pack : discovery.packs)
        if (pack.id == id) { result = pack.definition; error.clear(); return true; }
    error = QStringLiteral("No valid %1 language pack was found.").arg(id);
    return false;
}

bool VocabularyStore::load(const QString &language, const QString &part,
                           QVector<VocabEntry> &entries, QString &error)
{
    error.clear();
    const QString id = packId(language);
    if (id.isEmpty()) { error = QStringLiteral("Unknown language: %1").arg(language); return false; }
    const PackDiscovery discovery = discoverLanguagePacks();
    QString packFile;
    for (const LanguagePack &pack : discovery.packs)
        if (pack.id == id) { packFile = pack.filePath; break; }
    if (packFile.isEmpty()) {
        error = QStringLiteral("No valid %1 language pack was found.").arg(id);
        return false;
    }
    const QString seedPath = QFileInfo(packFile).dir().filePath(QStringLiteral("vocabulary.sqlite"));
    if (!QFileInfo::exists(seedPath)) {
        error = QStringLiteral("Vocabulary database is missing: %1").arg(seedPath);
        return false;
    }
    {
        Connection seed(seedPath, true, error);
        if (!error.isEmpty() || !readEntries(seed.db(), id, part, entries, error)) return false;
    }
    Connection user(userDatabasePath(), false, error);
    if (!openUser(user, error) || !readEntries(user.db(), id, part, entries, error)) return false;
    QSet<QString> seen;
    for (const VocabEntry &entry : entries) {
        if (seen.contains(entry.key)) {
            error = QStringLiteral("Duplicate vocabulary key %1 in %2.").arg(entry.key, id);
            return false;
        }
        seen.insert(entry.key);
    }
    error.clear();
    return true;
}

bool VocabularyStore::saveUser(const QString &language, const QString &part,
                               const QString &key, const QString &lemma,
                               const QString &english, const QJsonObject &features,
                               const QHash<QString, QStringList> &forms, QString &error)
{
    error.clear();
    const QString id = packId(language);
    if (id.isEmpty()) { error = QStringLiteral("Unknown language: %1").arg(language); return false; }
    Connection user(userDatabasePath(), false, error);
    if (!openUser(user, error)) return false;
    QSqlDatabase db = user.db();
    QSqlQuery order(db);
    order.prepare(QStringLiteral(
        "SELECT COALESCE(MAX(display_order), -1) + 1 FROM lexemes WHERE language_id = ?"));
    order.addBindValue(id);
    if (!order.exec() || !order.next()) { error = order.lastError().text(); return false; }
    if (!db.transaction()) { error = db.lastError().text(); return false; }
    if (!insertWord(db, QUuid::createUuid().toString(QUuid::WithoutBraces), id,
                    language, part, key, lemma, english, features, forms,
                    order.value(0).toInt(), error) || !db.commit()) {
        if (error.isEmpty()) error = db.lastError().text();
        db.rollback(); return false;
    }
    error.clear();
    return true;
}

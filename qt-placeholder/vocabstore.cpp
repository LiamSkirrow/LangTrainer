#include "vocabstore.h"

#include "fluency.h"
#include "packdata.h"
#include "wordentry.h"

#include <QByteArray>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSaveFile>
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
        "SELECT l.id, l.part_of_speech, l.entry_key, l.lemma, l.english, l.features_json, "
        "f.slot_id, f.surface FROM lexemes l LEFT JOIN forms f ON f.lexeme_id = l.id "
        "WHERE l.language_id = ? AND (? = '' OR l.part_of_speech = ?) "
        "ORDER BY l.display_order, l.entry_key, f.slot_id, f.variant_index"));
    query.addBindValue(languageId);
    query.addBindValue(part.isEmpty() ? QStringLiteral("") : part);
    query.addBindValue(part.isEmpty() ? QStringLiteral("") : part);
    if (!query.exec()) { error = query.lastError().text(); return false; }
    QString previousId;
    while (query.next()) {
        const QString id = query.value(0).toString();
        if (id != previousId) {
            VocabEntry entry;
            entry.id = id;
            entry.part = query.value(1).toString();
            entry.key = query.value(2).toString();
            entry.lemma = query.value(3).toString();
            entry.english = query.value(4).toString();
            QJsonParseError parseError;
            const QJsonDocument parsed = QJsonDocument::fromJson(
                query.value(5).toByteArray(), &parseError);
            if (parseError.error != QJsonParseError::NoError || !parsed.isObject()) {
                error = QStringLiteral("Invalid metadata for %1.").arg(entry.key);
                return false;
            }
            entry.features = parsed.object();
            entries.append(entry);
            previousId = id;
        }
        if (!query.value(6).isNull())
            entries.last().forms[query.value(6).toString()].append(query.value(7).toString());
    }
    return true;
}

bool insertWord(QSqlDatabase db, const QString &id, const QString &languageId,
                const QString &part,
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
    word.addBindValue(VocabularyStore::legacyAttemptId(languageId, part, entryKey));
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
                    if (languageId == QLatin1String("pl-PL"))
                        features.insert(QStringLiteral("noun_class"), detail.section(QLatin1Char('|'), 1, 1));
                } else if (part == QLatin1String("pronoun")) {
                    features.insert(QStringLiteral("kind"), detail);
                } else if (part == QLatin1String("adjective") && languageId == QLatin1String("de-DE")) {
                    features.insert(QStringLiteral("stem"), detail);
                }
                QHash<QString, QStringList> forms;
                const QJsonObject oldForms = parsed.object();
                for (auto it = oldForms.begin(); it != oldForms.end(); ++it) {
                    const QString slot = VocabularyStore::slotForLegacyForm(part, it.key());
                    if (slot.isEmpty() || !it.value().isString()) {
                        error = QStringLiteral("Cannot migrate %1 form %2.").arg(key, it.key());
                        userDb.rollback(); return false;
                    }
                    forms[slot].append(it.value().toString());
                }
                if (!insertWord(userDb, QUuid::createUuid().toString(QUuid::WithoutBraces),
                                languageId, part, key, key, rows.value(3).toString(),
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

QByteArray csvRow(const QStringList &fields)
{
    QStringList escaped;
    for (QString field : fields) {
        field.replace(QLatin1Char('"'), QStringLiteral("\"\""));
        escaped.append(QLatin1Char('"') + field + QLatin1Char('"'));
    }
    return (escaped.join(QLatin1Char(',')) + QLatin1Char('\n')).toUtf8();
}

bool parseCsv(const QByteArray &bytes, QVector<QStringList> &rows, QString &error)
{
    const QByteArray normalized = bytes.startsWith("\xef\xbb\xbf") ? bytes.mid(3) : bytes;
    const QString input = QString::fromUtf8(normalized);
    if (input.toUtf8() != normalized) {
        error = QStringLiteral("CSV must be UTF-8."); return false;
    }
    QString field;
    QStringList row;
    bool quoted = false, closed = false;
    for (int i = 0; i < input.size(); ++i) {
        const QChar c = input.at(i);
        if (quoted) {
            if (c == QLatin1Char('"')) {
                if (i + 1 < input.size() && input.at(i + 1) == QLatin1Char('"')) {
                    field += c; ++i;
                } else quoted = false, closed = true;
            } else field += c;
        } else if (c == QLatin1Char('"')) {
            if (!field.isEmpty() || closed) {
                error = QStringLiteral("Unexpected quote in CSV row %1.").arg(rows.size() + 1);
                return false;
            }
            quoted = true;
        } else if (c == QLatin1Char(',')) {
            row.append(field); field.clear(); closed = false;
        } else if (c == QLatin1Char('\n') || c == QLatin1Char('\r')) {
            row.append(field); field.clear(); closed = false;
            if (!(row.size() == 1 && row.first().isEmpty())) rows.append(row);
            row.clear();
            if (c == QLatin1Char('\r') && i + 1 < input.size() &&
                input.at(i + 1) == QLatin1Char('\n')) ++i;
        } else {
            if (closed) {
                error = QStringLiteral("Unexpected text after quoted CSV field in row %1.")
                            .arg(rows.size() + 1);
                return false;
            }
            field += c;
        }
    }
    if (quoted) { error = QStringLiteral("Unclosed quoted CSV field."); return false; }
    if (!field.isEmpty() || !row.isEmpty() || closed) {
        row.append(field);
        rows.append(row);
    }
    return true;
}

QSet<QString> requiredSlots(const QJsonObject &pack, const VocabEntry &entry)
{
    QSet<QString> required;
    if (!WordEntry::definition(pack, entry.part).isEmpty()) {
        QString error;
        for (const EntryFormSlot &slot : WordEntry::requiredSlots(pack, entry.part,
                                                           entry.features, error))
            required.insert(slot.id);
        return required;
    }
    const QJsonObject sets = pack.value(QStringLiteral("form_sets")).toObject();
    for (auto it = sets.begin(); it != sets.end(); ++it) {
        const QJsonObject set = it.value().toObject();
        if (set.value(QStringLiteral("part_of_speech")).toString() != entry.part) continue;
        if (entry.part == QLatin1String("pronoun")) {
            const QString kind = entry.features.value(QStringLiteral("kind")).toString();
            if (it.key() != kind + QLatin1String("_pronoun")) continue;
        }
        const QJsonArray dimensions = set.value(QStringLiteral("dimensions")).toArray();
        for (const QJsonValue &groupValue : set.value(QStringLiteral("groups")).toArray()) {
            const QJsonObject group = groupValue.toObject();
            QStringList combinations{it.key()};
            for (const QJsonValue &dimension : dimensions) {
                QStringList next;
                for (const QString &prefix : combinations)
                    for (const QJsonValue &value : group.value(dimension.toString()).toArray())
                        next.append(prefix + QLatin1Char('.') + value.toString());
                combinations = next;
            }
            for (const QString &slot : combinations) required.insert(slot);
        }
    }
    return required;
}

bool sameWord(const VocabEntry &left, const VocabEntry &right)
{
    return left.id == right.id && left.part == right.part && left.key == right.key &&
           left.lemma == right.lemma && left.english == right.english &&
           left.features == right.features && left.forms == right.forms;
}

struct LanguageAliases {
    QHash<QString, QString> ids;
    QHash<QString, QString> oldNames;
};

LanguageAliases &languageAliases()
{
    static LanguageAliases aliases = [] {
        LanguageAliases result;
        for (const LanguagePack &pack : discoverLanguagePacks().packs) {
            const QString oldName = pack.definition.value(QStringLiteral("language")).toObject()
                                        .value(QStringLiteral("legacy_attempt_name")).toString();
            result.ids.insert(pack.id, pack.id);
            result.oldNames.insert(pack.id, oldName.isEmpty() ? pack.id : oldName);
            if (!oldName.isEmpty()) result.ids.insert(oldName, pack.id);
        }
        return result;
    }();
    return aliases;
}
}

QString VocabularyStore::packId(const QString &language)
{
    return languageAliases().ids.value(language);
}

QString VocabularyStore::slotForLegacyForm(const QString &part, const QString &key)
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
    if (part == QLatin1String("adjective"))
        return QStringLiteral("adjective.%1")
            .arg(QString(key).replace(QLatin1Char('-'), QLatin1Char('.')));
    return {};
}

QString VocabularyStore::legacyLanguage(const QString &id)
{
    return languageAliases().oldNames.value(id);
}

QString VocabularyStore::legacyAttemptId(const QString &language, const QString &part,
                                         const QString &key)
{
    QByteArray packed;
    const QString oldName = legacyLanguage(packId(language));
    for (const QString &piece : {oldName.isEmpty() ? language : oldName, part, key}) {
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
        const QString identity = entry.part + QLatin1Char(':') + entry.key;
        if (seen.contains(identity)) {
            error = QStringLiteral("Duplicate vocabulary key %1 in %2.").arg(entry.key, id);
            return false;
        }
        seen.insert(identity);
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
                    part, key, lemma, english, features, forms,
                    order.value(0).toInt(), error) || !db.commit()) {
        if (error.isEmpty()) error = db.lastError().text();
        db.rollback(); return false;
    }
    error.clear();
    return true;
}

bool VocabularyStore::exportLanguageCsv(const QString &language, bool includePackWords,
                                        const QString &destination, QString &error)
{
    error.clear();
    if (!destination.endsWith(QLatin1String(".csv"), Qt::CaseInsensitive)) {
        error = QStringLiteral("Choose a .csv destination file."); return false;
    }
    const QString id = packId(language);
    if (id.isEmpty()) { error = QStringLiteral("Unknown language: %1").arg(language); return false; }
    QVector<VocabEntry> entries;
    if (includePackWords) {
        if (!load(language, QString(), entries, error)) return false;
    } else {
        Connection user(userDatabasePath(), false, error);
        if (!openUser(user, error) || !readEntries(user.db(), id, QString(), entries, error))
            return false;
    }
    QSaveFile output(destination);
    if (!output.open(QIODevice::WriteOnly)) {
        error = QStringLiteral("Could not create export: %1").arg(output.errorString());
        return false;
    }
    const auto write = [&](const QStringList &fields) {
        const QByteArray line = csvRow(fields);
        return output.write(line) == line.size();
    };
    if (!write({QStringLiteral("language_id"), QStringLiteral("word_id"),
                QStringLiteral("part_of_speech"), QStringLiteral("entry_key"),
                QStringLiteral("lemma"), QStringLiteral("english"),
                QStringLiteral("features_json"), QStringLiteral("forms_json")})) {
        error = output.errorString(); return false;
    }
    for (const VocabEntry &entry : entries) {
        QJsonObject forms;
        for (auto it = entry.forms.cbegin(); it != entry.forms.cend(); ++it) {
            QJsonArray answers;
            for (const QString &answer : it.value()) answers.append(answer);
            forms.insert(it.key(), answers);
        }
        if (!write({id, entry.id, entry.part, entry.key, entry.lemma, entry.english,
                    QString::fromUtf8(QJsonDocument(entry.features).toJson(QJsonDocument::Compact)),
                    QString::fromUtf8(QJsonDocument(forms).toJson(QJsonDocument::Compact))})) {
            error = output.errorString(); return false;
        }
    }
    if (!output.commit()) {
        error = QStringLiteral("Could not finish export: %1").arg(output.errorString());
        return false;
    }
    return true;
}

bool VocabularyStore::importLanguageCsv(const QString &language, const QString &source,
                                        int &added, int &skipped, QString &error)
{
    added = skipped = 0;
    error.clear();
    const QString id = packId(language);
    if (id.isEmpty()) { error = QStringLiteral("Unknown language: %1").arg(language); return false; }
    QJsonObject pack;
    if (!definition(language, pack, error)) return false;
    QFile input(source);
    if (!input.open(QIODevice::ReadOnly)) {
        error = QStringLiteral("Could not open import: %1").arg(input.errorString()); return false;
    }
    QVector<QStringList> rows;
    if (!parseCsv(input.readAll(), rows, error)) return false;
    const QStringList header{QStringLiteral("language_id"), QStringLiteral("word_id"),
                             QStringLiteral("part_of_speech"), QStringLiteral("entry_key"),
                             QStringLiteral("lemma"), QStringLiteral("english"),
                             QStringLiteral("features_json"), QStringLiteral("forms_json")};
    if (rows.isEmpty() || rows.first() != header) {
        error = QStringLiteral("CSV columns do not match a LangTrainer vocabulary export.");
        return false;
    }
    QVector<VocabEntry> incoming;
    QSet<QString> fileIds, fileKeys;
    const QJsonObject parts = pack.value(QStringLiteral("parts_of_speech")).toObject();
    for (int index = 1; index < rows.size(); ++index) {
        const QStringList &row = rows.at(index);
        const int line = index + 1;
        if (row.size() != header.size() || row.at(0) != id) {
            error = QStringLiteral("CSV row %1 has the wrong language or column count.").arg(line);
            return false;
        }
        VocabEntry entry;
        entry.id = row.at(1);
        entry.part = row.at(2);
        entry.key = row.at(3);
        entry.lemma = row.at(4);
        entry.english = row.at(5);
        if (QUuid::fromString(entry.id).isNull() || !parts.contains(entry.part) ||
            entry.key.trimmed().isEmpty() || entry.lemma.trimmed().isEmpty() ||
            fileIds.contains(entry.id) ||
            fileKeys.contains(entry.part + QLatin1Char(':') + entry.key)) {
            error = QStringLiteral("CSV row %1 has an invalid or duplicate word identity: %2 / %3 / %4.")
                        .arg(line).arg(entry.id, entry.part, entry.key);
            return false;
        }
        QJsonParseError parseError;
        const QJsonDocument features = QJsonDocument::fromJson(row.at(6).toUtf8(), &parseError);
        if (parseError.error != QJsonParseError::NoError || !features.isObject()) {
            error = QStringLiteral("CSV row %1 has invalid feature metadata.").arg(line);
            return false;
        }
        entry.features = features.object();
        const QJsonDocument forms = QJsonDocument::fromJson(row.at(7).toUtf8(), &parseError);
        if (parseError.error != QJsonParseError::NoError || !forms.isObject()) {
            error = QStringLiteral("CSV row %1 has invalid forms.").arg(line);
            return false;
        }
        const QJsonObject formMap = forms.object();
        for (auto it = formMap.begin(); it != formMap.end(); ++it) {
            if (!it.value().isArray() || it.value().toArray().isEmpty()) {
                error = QStringLiteral("CSV row %1 has an empty form: %2.").arg(line).arg(it.key());
                return false;
            }
            for (const QJsonValue &answer : it.value().toArray()) {
                if (!answer.isString() || answer.toString().trimmed().isEmpty()) {
                    error = QStringLiteral("CSV row %1 has an empty answer.").arg(line);
                    return false;
                }
                entry.forms[it.key()].append(answer.toString());
            }
        }
        QSet<QString> supplied;
        for (auto it = entry.forms.cbegin(); it != entry.forms.cend(); ++it) supplied.insert(it.key());
        if (supplied != requiredSlots(pack, entry)) {
            error = QStringLiteral("CSV row %1 does not have the required form slots.").arg(line);
            return false;
        }
        QString entryError;
        const QJsonObject entrySpec = WordEntry::definition(pack, entry.part);
        if ((!entrySpec.isEmpty() &&
             !WordEntry::validateFeatures(entrySpec, entry.features, entryError)) ||
            (entrySpec.isEmpty() && entry.part == QLatin1String("noun") &&
             entry.features.value(QStringLiteral("gender")).toString().isEmpty()) ||
            (entrySpec.isEmpty() && entry.part == QLatin1String("pronoun") &&
             !QStringList{QStringLiteral("personal"), QStringLiteral("possessive")}
                  .contains(entry.features.value(QStringLiteral("kind")).toString())) ||
            (entry.part == QLatin1String("preposition") &&
             entry.features.value(QStringLiteral("spelling")).toString().isEmpty())) {
            error = QStringLiteral("CSV row %1 is missing required word metadata.").arg(line);
            return false;
        }
        fileIds.insert(entry.id);
        fileKeys.insert(entry.part + QLatin1Char(':') + entry.key);
        incoming.append(entry);
    }
    QVector<VocabEntry> existing;
    if (!load(language, QString(), existing, error)) return false;
    QHash<QString, VocabEntry> byId, byKey;
    for (const VocabEntry &entry : existing) {
        byId.insert(entry.id, entry);
        byKey.insert(entry.part + QLatin1Char(':') + entry.key, entry);
    }
    QVector<VocabEntry> toAdd;
    for (const VocabEntry &entry : incoming) {
        const QString key = entry.part + QLatin1Char(':') + entry.key;
        if (byId.contains(entry.id) || byKey.contains(key)) {
            if (!byId.contains(entry.id) || !byKey.contains(key) ||
                !sameWord(entry, byId.value(entry.id)) || !sameWord(entry, byKey.value(key))) {
                error = QStringLiteral("Conflicting word in import: %1.").arg(entry.key);
                return false;
            }
            ++skipped;
        } else {
            const QJsonObject entrySpec = WordEntry::definition(pack, entry.part);
            if (entry.english.trimmed().isEmpty()) {
                error = QStringLiteral("New word %1 needs an English meaning.").arg(entry.key);
                return false;
            }
            if (entrySpec.isEmpty() && entry.part == QLatin1String("noun")) {
                const QString gender = entry.features.value(QStringLiteral("gender")).toString();
                const QString nounClass = entry.features.value(QStringLiteral("noun_class")).toString();
                if (!QStringList{QStringLiteral("m"), QStringLiteral("f"), QStringLiteral("n")}
                         .contains(gender) ||
                    (id == QLatin1String("pl-PL") &&
                     !QStringList{QStringLiteral("m_personal"), QStringLiteral("m_animate"),
                                  QStringLiteral("m_inanimate"), QStringLiteral("f"),
                                  QStringLiteral("n")}.contains(nounClass))) {
                    error = QStringLiteral("New noun %1 needs a valid gender and class.")
                                .arg(entry.key);
                    return false;
                }
            }
            if (entry.part == QLatin1String("preposition") &&
                pack.value(QStringLiteral("form_sets")).toObject().contains(QStringLiteral("noun"))) {
                const QString governedCase = entry.features.value(QStringLiteral("case")).toString();
                if (governedCase == QLatin1String("nominative") ||
                    !pack.value(QStringLiteral("features")).toObject()
                         .value(QStringLiteral("case")).toObject().contains(governedCase)) {
                    error = QStringLiteral("New preposition %1 needs a governed case.")
                                .arg(entry.key);
                    return false;
                }
            }
            toAdd.append(entry);
        }
    }
    Connection user(userDatabasePath(), false, error);
    if (!openUser(user, error)) return false;
    QSqlDatabase db = user.db();
    if (!db.transaction()) { error = db.lastError().text(); return false; }
    int order = existing.size();
    for (const VocabEntry &entry : toAdd) {
        if (!insertWord(db, entry.id, id, entry.part, entry.key,
                        entry.lemma, entry.english, entry.features, entry.forms, order++, error)) {
            db.rollback(); added = skipped = 0; return false;
        }
        ++added;
    }
    if (!db.commit()) {
        error = db.lastError().text(); db.rollback(); added = skipped = 0; return false;
    }
    return true;
}

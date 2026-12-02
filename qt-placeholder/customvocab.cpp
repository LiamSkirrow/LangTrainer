#include "customvocab.h"

#include "adjectivedata.h"
#include "fluency.h"
#include "noundata.h"
#include "polishadjectivedata.h"
#include "pronoundata.h"
#include "verbdata.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QSet>
#include <QUuid>

namespace {
class Connection {
public:
    explicit Connection(QString &error)
    {
        const QString path = FluencyStore::databasePath();
        if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
            error = QStringLiteral("Could not create the vocabulary folder.");
            return;
        }
        name_ = QUuid::createUuid().toString(QUuid::WithoutBraces);
        db_ = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), name_);
        db_.setDatabaseName(path);
        if (!db_.open()) {
            error = db_.lastError().text();
            return;
        }
        QSqlQuery query(db_);
        if (!query.exec(QStringLiteral(
                "CREATE TABLE IF NOT EXISTS custom_words ("
                "id TEXT PRIMARY KEY, language TEXT NOT NULL, part TEXT NOT NULL, "
                "lemma TEXT NOT NULL, english TEXT NOT NULL, detail TEXT NOT NULL, "
                "forms_json TEXT NOT NULL, created_at_utc TEXT NOT NULL, "
                "UNIQUE(language, part, lemma))")))
            error = query.lastError().text();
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

QString wordId(const CustomWord &word)
{
    const QByteArray encoded = (word.language + QLatin1Char('\0') + word.part +
                                QLatin1Char('\0') + word.lemma).toUtf8().toBase64(
        QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
    return QStringLiteral("custom:%1").arg(QString::fromLatin1(encoded));
}
}

bool CustomVocabulary::save(const CustomWord &word, QString &error)
{
    if (word.language.trimmed().isEmpty() || word.part.trimmed().isEmpty() ||
        word.lemma.trimmed().isEmpty() || word.english.trimmed().isEmpty() ||
        word.forms.isEmpty()) {
        error = QStringLiteral("The word, translation, and all required forms must be filled in.");
        return false;
    }
    for (auto it = word.forms.cbegin(); it != word.forms.cend(); ++it) {
        if (it.key().isEmpty() || it.value().trimmed().isEmpty()) {
            error = QStringLiteral("Every form needs an answer.");
            return false;
        }
    }
    QSet<QString> required;
    bool duplicate = false;
    if (word.part == QLatin1String("verb")) {
        VerbCatalog catalog;
        if (!loadVerbCatalog(word.language, catalog, error)) return false;
        duplicate = catalog.verbs.contains(word.lemma);
        for (const QString &tense : catalog.tenses)
            for (const QString &subject : catalog.subjectsForTense(tense))
                required.insert(QStringLiteral("Verbs-%1-%2").arg(tense, subject));
    } else if (word.part == QLatin1String("noun")) {
        NounCatalog catalog;
        if (!loadNounCatalog(word.language, catalog, error)) return false;
        duplicate = catalog.nouns.contains(word.lemma);
        for (const QString &number : catalog.numbers)
            for (const QString &caseKey : catalog.cases)
                required.insert(number + QLatin1Char('-') + caseKey);
        const QString gender = word.detail.section(QLatin1Char('|'), 0, 0);
        if (!QStringList{QStringLiteral("m"), QStringLiteral("f"), QStringLiteral("n")}.contains(gender) ||
            (word.language == QLatin1String("Polish") &&
             !QStringList{QStringLiteral("m_personal"), QStringLiteral("m_animate"),
                          QStringLiteral("m_inanimate"), QStringLiteral("f"),
                          QStringLiteral("n")}.contains(word.detail.section(QLatin1Char('|'), 1, 1)))) {
            error = QStringLiteral("Choose a valid noun gender and class.");
            return false;
        }
    } else if (word.part == QLatin1String("pronoun") &&
               word.language == QLatin1String("German")) {
        PronounCatalog catalog;
        if (!loadGermanPronounCatalog(catalog, error)) return false;
        duplicate = catalog.pronouns.contains(word.lemma) ||
                    catalog.lemma.values().contains(word.lemma);
        if (word.detail == QLatin1String("personal")) {
            for (const QString &caseKey : catalog.cases)
                required.insert(QStringLiteral("personal-%1").arg(caseKey));
        } else if (word.detail == QLatin1String("possessive")) {
            for (const QString &use : {QStringLiteral("before"), QStringLiteral("alone")})
                for (const QString &referent : {QStringLiteral("m"), QStringLiteral("f"),
                                                QStringLiteral("n"), QStringLiteral("pl")})
                    for (const QString &caseKey : catalog.cases)
                        required.insert(QStringLiteral("%1-%2-%3").arg(use, referent, caseKey));
        }
    } else if (word.part == QLatin1String("adjective") &&
               word.language == QLatin1String("German")) {
        AdjectiveCatalog catalog;
        if (!loadGermanAdjectiveCatalog(catalog, error)) return false;
        duplicate = catalog.adjectives.contains(word.lemma);
        if (word.detail.isEmpty()) {
            error = QStringLiteral("Enter the German adjective stem.");
            return false;
        }
        for (const QString &pattern : adjectivePatterns())
            for (const QString &caseKey : catalog.nouns.cases)
                for (const QString &referent : adjectiveReferents())
                    required.insert(pattern + QLatin1Char('-') + caseKey + QLatin1Char('-') + referent);
    } else if (word.part == QLatin1String("adjective") &&
               word.language == QLatin1String("Polish")) {
        PolishAdjectiveCatalog catalog;
        if (!loadPolishAdjectiveCatalog(catalog, error)) return false;
        duplicate = catalog.adjectives.contains(word.lemma);
        for (auto it = catalog.forms.cbegin(); it != catalog.forms.cend(); ++it)
            required.insert(it.key());
    } else {
        error = QStringLiteral("This language and word type is not supported.");
        return false;
    }
    if (duplicate) {
        error = QStringLiteral("This dictionary form is already in the vocabulary.");
        return false;
    }
    QSet<QString> supplied;
    for (auto it = word.forms.cbegin(); it != word.forms.cend(); ++it) supplied.insert(it.key());
    if (required.isEmpty() || supplied != required) {
        error = QStringLiteral("The word needs exactly the complete set of required forms.");
        return false;
    }
    Connection connection(error);
    if (!error.isEmpty()) return false;
    QJsonObject forms;
    for (auto it = word.forms.cbegin(); it != word.forms.cend(); ++it)
        forms.insert(it.key(), it.value().trimmed());
    QSqlQuery query(connection.db());
    query.prepare(QStringLiteral(
        "INSERT INTO custom_words (id, language, part, lemma, english, detail, forms_json, created_at_utc) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?)"));
    query.addBindValue(wordId(word));
    query.addBindValue(word.language);
    query.addBindValue(word.part);
    query.addBindValue(word.lemma.trimmed());
    query.addBindValue(word.english.trimmed());
    query.addBindValue(word.detail.isEmpty() ? QStringLiteral("") : word.detail.trimmed());
    query.addBindValue(QString::fromUtf8(QJsonDocument(forms).toJson(QJsonDocument::Compact)));
    query.addBindValue(QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));
    if (query.exec()) { error.clear(); return true; }
    error = query.lastError().text();
    return false;
}

bool CustomVocabulary::load(const QString &language, const QString &part,
                            QVector<CustomWord> &words, QString &error)
{
    Connection connection(error);
    if (!error.isEmpty()) return false;
    QSqlQuery query(connection.db());
    query.prepare(QStringLiteral(
        "SELECT lemma, english, detail, forms_json FROM custom_words "
        "WHERE language = ? AND part = ? ORDER BY created_at_utc, lemma"));
    query.addBindValue(language);
    query.addBindValue(part);
    if (!query.exec()) { error = query.lastError().text(); return false; }
    while (query.next()) {
        CustomWord word;
        word.language = language;
        word.part = part;
        word.lemma = query.value(0).toString();
        word.english = query.value(1).toString();
        word.detail = query.value(2).toString();
        QJsonParseError jsonError;
        const QJsonDocument parsed = QJsonDocument::fromJson(query.value(3).toByteArray(), &jsonError);
        if (jsonError.error != QJsonParseError::NoError || !parsed.isObject()) {
            error = QStringLiteral("Saved forms for %1 could not be read.").arg(word.lemma);
            return false;
        }
        const QJsonObject forms = parsed.object();
        for (auto it = forms.begin(); it != forms.end(); ++it)
            word.forms.insert(it.key(), it.value().toString());
        words.append(word);
    }
    error.clear();
    return true;
}

bool CustomVocabulary::append(VerbCatalog &catalog, QString &error)
{
    QVector<CustomWord> words;
    if (!load(catalog.language, QStringLiteral("verb"), words, error)) return false;
    for (const CustomWord &word : words) {
        if (catalog.verbs.contains(word.lemma)) continue;
        catalog.verbs.append(word.lemma);
        catalog.english.insert(word.lemma, word.english);
        catalog.forms[QStringLiteral("Verbs-en-inf")].insert(word.lemma, word.english);
        for (auto it = word.forms.cbegin(); it != word.forms.cend(); ++it)
            catalog.forms[it.key()].insert(word.lemma, it.value());
    }
    return true;
}

bool CustomVocabulary::append(NounCatalog &catalog, QString &error)
{
    QVector<CustomWord> words;
    if (!load(catalog.language, QStringLiteral("noun"), words, error)) return false;
    for (const CustomWord &word : words) {
        if (catalog.nouns.contains(word.lemma)) continue;
        catalog.nouns.append(word.lemma);
        catalog.english.insert(word.lemma, word.english);
        catalog.gender.insert(word.lemma, word.detail.section(QLatin1Char('|'), 0, 0));
        if (catalog.language == QLatin1String("Polish"))
            catalog.nounClass.insert(word.lemma, word.detail.section(QLatin1Char('|'), 1, 1));
        for (auto it = word.forms.cbegin(); it != word.forms.cend(); ++it)
            catalog.forms[it.key()].insert(word.lemma, it.value());
    }
    return true;
}

bool CustomVocabulary::append(PronounCatalog &catalog, QString &error)
{
    QVector<CustomWord> words;
    if (!load(QStringLiteral("German"), QStringLiteral("pronoun"), words, error)) return false;
    for (const CustomWord &word : words) {
        if (catalog.pronouns.contains(word.lemma)) continue;
        catalog.pronouns.append(word.lemma);
        catalog.kind.insert(word.lemma, word.detail);
        catalog.lemma.insert(word.lemma, word.lemma);
        catalog.english.insert(word.lemma, word.english);
        for (auto it = word.forms.cbegin(); it != word.forms.cend(); ++it)
            catalog.forms[it.key()].insert(word.lemma, {it.value()});
    }
    return true;
}

bool CustomVocabulary::append(AdjectiveCatalog &catalog, QString &error)
{
    QVector<CustomWord> words;
    if (!load(QStringLiteral("German"), QStringLiteral("adjective"), words, error)) return false;
    for (const CustomWord &word : words) {
        if (catalog.adjectives.contains(word.lemma)) continue;
        catalog.adjectives.append(word.lemma);
        catalog.english.insert(word.lemma, word.english);
        catalog.stems.insert(word.lemma, word.detail);
        for (auto it = word.forms.cbegin(); it != word.forms.cend(); ++it)
            catalog.customForms[it.key()].insert(word.lemma, it.value());
    }
    return true;
}

bool CustomVocabulary::append(PolishAdjectiveCatalog &catalog, QString &error)
{
    QVector<CustomWord> words;
    if (!load(QStringLiteral("Polish"), QStringLiteral("adjective"), words, error)) return false;
    for (const CustomWord &word : words) {
        if (catalog.adjectives.contains(word.lemma)) continue;
        catalog.adjectives.append(word.lemma);
        catalog.english.insert(word.lemma, word.english);
        for (auto it = word.forms.cbegin(); it != word.forms.cend(); ++it)
            catalog.forms[it.key()].insert(word.lemma, it.value());
    }
    return true;
}

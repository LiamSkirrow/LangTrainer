#include "packdata.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <algorithm>

namespace {
QHash<QString, QJsonObject> &loadedDefinitions()
{
    static QHash<QString, QJsonObject> definitions;
    return definitions;
}

struct Line {
    int number = 0;
    int indent = 0;
    QString text;
};

// Pack v1 uses the human-readable YAML mapping/list/scalar subset documented
// in language-pack-v1.md. This parser has no runtime Python or YAML dependency.
class PackYamlReader {
public:
    bool read(const QString &source, QJsonObject &result, QString &error)
    {
        const QStringList raw = source.split(QLatin1Char('\n'));
        for (int index = 0; index < raw.size(); ++index) {
            QString row = raw.at(index);
            int indent = 0;
            while (indent < row.size() && row.at(indent) == QLatin1Char(' ')) ++indent;
            if (indent < row.size() && row.at(indent) == QLatin1Char('\t')) {
                error = QStringLiteral("line %1: use spaces for indentation").arg(index + 1);
                return false;
            }
            row = withoutComment(row.mid(indent)).trimmed();
            if (row.isEmpty()) continue;
            lines_.append({index + 1, indent, row});
        }
        if (lines_.isEmpty()) {
            error = QStringLiteral("empty pack file");
            return false;
        }
        QJsonValue root;
        int position = 0;
        if (lines_.first().indent != 0 ||
            !node(position, 0, root, error) || position != lines_.size()) {
            if (error.isEmpty()) error = QStringLiteral("unexpected content after the root mapping");
            return false;
        }
        if (!root.isObject()) {
            error = QStringLiteral("the pack root must be a mapping");
            return false;
        }
        result = root.toObject();
        return true;
    }

private:
    QVector<Line> lines_;

    static QString withoutComment(const QString &value)
    {
        QChar quote;
        int bracketDepth = 0;
        for (int index = 0; index < value.size(); ++index) {
            const QChar ch = value.at(index);
            if (!quote.isNull()) {
                if (ch == quote) {
                    if (quote == QLatin1Char('\'') && index + 1 < value.size() &&
                        value.at(index + 1) == quote) { ++index; continue; }
                    quote = QChar();
                } else if (quote == QLatin1Char('"') && ch == QLatin1Char('\\')) {
                    ++index;
                }
            } else if (ch == QLatin1Char('"') || ch == QLatin1Char('\'')) {
                quote = ch;
            } else if (ch == QLatin1Char('[')) {
                ++bracketDepth;
            } else if (ch == QLatin1Char(']')) {
                --bracketDepth;
            } else if (ch == QLatin1Char('#') && bracketDepth == 0 &&
                       (index == 0 || value.at(index - 1).isSpace())) {
                return value.left(index);
            }
        }
        return value;
    }

    static int separator(const QString &value)
    {
        QChar quote;
        int brackets = 0;
        for (int index = 0; index < value.size(); ++index) {
            const QChar ch = value.at(index);
            if (!quote.isNull()) {
                if (ch == quote) quote = QChar();
                else if (quote == QLatin1Char('"') && ch == QLatin1Char('\\')) ++index;
            } else if (ch == QLatin1Char('"') || ch == QLatin1Char('\'')) {
                quote = ch;
            } else if (ch == QLatin1Char('[')) {
                ++brackets;
            } else if (ch == QLatin1Char(']')) {
                --brackets;
            } else if (ch == QLatin1Char(':') && brackets == 0 &&
                       (index + 1 == value.size() || value.at(index + 1).isSpace())) {
                return index;
            }
        }
        return -1;
    }

    bool scalar(const QString &source, int line, QJsonValue &value, QString &error)
    {
        const QString text = source.trimmed();
        if (text == QLatin1String("{}")) { value = QJsonObject(); return true; }
        if (text == QLatin1String("[]")) { value = QJsonArray(); return true; }
        if (text.startsWith(QLatin1Char('['))) {
            if (!text.endsWith(QLatin1Char(']'))) {
                error = QStringLiteral("line %1: unfinished inline list").arg(line);
                return false;
            }
            const QString inner = text.mid(1, text.size() - 2).trimmed();
            QJsonArray array;
            if (!inner.isEmpty()) {
                QString part;
                QChar quote;
                int depth = 0;
                for (int i = 0; i <= inner.size(); ++i) {
                    const QChar ch = i == inner.size() ? QLatin1Char(',') : inner.at(i);
                    if (ch == QLatin1Char(',') && quote.isNull() && depth == 0) {
                        QJsonValue item;
                        if (!scalar(part, line, item, error)) return false;
                        array.append(item);
                        part.clear();
                        continue;
                    }
                    part.append(ch);
                    if (!quote.isNull()) {
                        if (ch == quote) quote = QChar();
                        else if (quote == QLatin1Char('"') && ch == QLatin1Char('\\') && i + 1 < inner.size())
                            part.append(inner.at(++i));
                    } else if (ch == QLatin1Char('"') || ch == QLatin1Char('\'')) {
                        quote = ch;
                    } else if (ch == QLatin1Char('[')) {
                        ++depth;
                    } else if (ch == QLatin1Char(']')) {
                        --depth;
                    }
                }
            }
            value = array;
            return true;
        }
        if (text.startsWith(QLatin1Char('"'))) {
            QJsonParseError parseError;
            const auto parsed = QJsonDocument::fromJson(
                (QStringLiteral("[") + text + QLatin1Char(']')).toUtf8(), &parseError);
            if (parseError.error != QJsonParseError::NoError || !parsed.isArray() ||
                parsed.array().size() != 1 || !parsed.array().first().isString()) {
                error = QStringLiteral("line %1: invalid quoted string").arg(line);
                return false;
            }
            value = parsed.array().first();
            return true;
        }
        if (text.startsWith(QLatin1Char('\''))) {
            if (!text.endsWith(QLatin1Char('\'')) || text.size() < 2) {
                error = QStringLiteral("line %1: invalid quoted string").arg(line);
                return false;
            }
            QString literal = text.mid(1, text.size() - 2);
            value = literal.replace(QStringLiteral("''"), QStringLiteral("'"));
            return true;
        }
        if (text.isEmpty() || text == QLatin1String("null") || text == QLatin1String("~")) {
            value = QJsonValue(); return true;
        }
        if (text == QLatin1String("true")) { value = true; return true; }
        if (text == QLatin1String("false")) { value = false; return true; }
        if (text == QLatin1String("on") || text == QLatin1String("yes")) { value = true; return true; }
        if (text == QLatin1String("off") || text == QLatin1String("no")) { value = false; return true; }
        static const QRegularExpression integer(QStringLiteral("^-?[0-9]+$"));
        if (integer.match(text).hasMatch()) { value = text.toInt(); return true; }
        if (text.startsWith(QLatin1Char('{')) || text.startsWith(QLatin1Char(']')) ||
            text.endsWith(QLatin1Char(']'))) {
            error = QStringLiteral("line %1: unsupported inline YAML value").arg(line);
            return false;
        }
        value = text;
        return true;
    }

    bool entry(const QString &text, int line, int &position, int parentIndent,
               QJsonObject &object, QString &error)
    {
        const int colon = separator(text);
        if (colon < 1) {
            error = QStringLiteral("line %1: expected key: value").arg(line);
            return false;
        }
        const QString key = text.left(colon).trimmed();
        if (key.isEmpty() || object.contains(key)) {
            error = QStringLiteral("line %1: empty or duplicate key %2").arg(line).arg(key);
            return false;
        }
        const QString inlineValue = text.mid(colon + 1).trimmed();
        QJsonValue value;
        if (inlineValue.isEmpty() && position < lines_.size() &&
            lines_.at(position).indent > parentIndent) {
            if (!node(position, lines_.at(position).indent, value, error)) return false;
        } else if (!scalar(inlineValue, line, value, error)) {
            return false;
        }
        object.insert(key, value);
        return true;
    }

    bool node(int &position, int indent, QJsonValue &value, QString &error)
    {
        if (position >= lines_.size() || lines_.at(position).indent != indent) {
            error = QStringLiteral("line %1: inconsistent indentation")
                        .arg(position < lines_.size() ? lines_.at(position).number : 0);
            return false;
        }
        const bool list = lines_.at(position).text.startsWith(QLatin1String("- "));
        if (list) {
            QJsonArray array;
            while (position < lines_.size() && lines_.at(position).indent == indent &&
                   lines_.at(position).text.startsWith(QLatin1String("- "))) {
                const Line line = lines_.at(position++);
                const QString rest = line.text.mid(2).trimmed();
                QJsonValue item;
                if (separator(rest) >= 0) {
                    QJsonObject object;
                    if (!entry(rest, line.number, position, indent + 2, object, error)) return false;
                    if (position < lines_.size() && lines_.at(position).indent > indent) {
                        QJsonValue continuation;
                        if (!node(position, lines_.at(position).indent, continuation, error) ||
                            !continuation.isObject()) {
                            if (error.isEmpty()) error = QStringLiteral("line %1: expected mapping continuation").arg(line.number);
                            return false;
                        }
                        const QJsonObject extra = continuation.toObject();
                        for (auto it = extra.begin(); it != extra.end(); ++it) {
                            if (object.contains(it.key())) {
                                error = QStringLiteral("line %1: duplicate key %2").arg(line.number).arg(it.key());
                                return false;
                            }
                            object.insert(it.key(), it.value());
                        }
                    }
                    item = object;
                } else if (rest.isEmpty() && position < lines_.size() &&
                           lines_.at(position).indent > indent) {
                    if (!node(position, lines_.at(position).indent, item, error)) return false;
                } else if (!scalar(rest, line.number, item, error)) {
                    return false;
                }
                array.append(item);
            }
            value = array;
        } else {
            QJsonObject object;
            while (position < lines_.size() && lines_.at(position).indent == indent &&
                   !lines_.at(position).text.startsWith(QLatin1String("- "))) {
                const Line line = lines_.at(position++);
                if (!entry(line.text, line.number, position, indent, object, error)) return false;
            }
            value = object;
        }
        if (position < lines_.size() && lines_.at(position).indent > indent) {
            error = QStringLiteral("line %1: unexpected indentation").arg(lines_.at(position).number);
            return false;
        }
        return true;
    }
};

bool nonemptyString(const QJsonObject &object, const QString &key, const QString &where,
                    QString &result, QString &error)
{
    const QJsonValue value = object.value(key);
    if (!value.isString() || value.toString().trimmed().isEmpty()) {
        error = QStringLiteral("%1.%2: expected a nonempty string").arg(where, key);
        return false;
    }
    result = value.toString();
    return true;
}

bool stringArray(const QJsonValue &value, const QString &where,
                 QStringList &result, QString &error, bool allowEmpty = false)
{
    if (!value.isArray() || (!allowEmpty && value.toArray().isEmpty())) {
        error = QStringLiteral("%1: expected %2list").arg(where, allowEmpty ? QString() : QStringLiteral("nonempty "));
        return false;
    }
    QSet<QString> seen;
    for (const QJsonValue &entry : value.toArray()) {
        if (!entry.isString() || entry.toString().isEmpty() || seen.contains(entry.toString())) {
            error = QStringLiteral("%1: expected distinct nonempty strings").arg(where);
            return false;
        }
        result.append(entry.toString());
        seen.insert(entry.toString());
    }
    return true;
}

bool expectedKeys(const QJsonObject &object, const QString &where,
                  const QStringList &required, const QStringList &optional,
                  QString &error)
{
    for (const QString &key : required)
        if (!object.contains(key)) {
            error = where + QStringLiteral(": missing ") + key;
            return false;
        }
    for (auto it = object.begin(); it != object.end(); ++it)
        if (!required.contains(it.key()) && !optional.contains(it.key())) {
            error = where + QStringLiteral(": unknown field ") + it.key();
            return false;
        }
    return true;
}

bool validateMorphology(const QJsonValue &value, const QString &where, QString &error)
{
    if (value.isString()) return true;
    if (value.isArray()) {
        if (value.toArray().isEmpty()) {
            error = where + QStringLiteral(": expected nonempty string list"); return false;
        }
        for (const QJsonValue &item : value.toArray())
            if (!item.isString()) {
                error = where + QStringLiteral(": expected string list"); return false;
            }
        return true;
    }
    if (value.isObject() && !value.toObject().isEmpty()) {
        const QJsonObject object = value.toObject();
        for (auto it = object.begin(); it != object.end(); ++it)
            if (it.key().isEmpty() ||
                !validateMorphology(it.value(), where + QLatin1Char('.') + it.key(), error))
                return false;
        return true;
    }
    error = where + QStringLiteral(": expected nested mapping, string, or string list");
    return false;
}

bool validateAnswer(const QJsonObject &answer, const QString &where,
                    bool partial, QString &error)
{
    const QStringList keys = {QStringLiteral("unicode_normalization"),
        QStringLiteral("trim_whitespace"), QStringLiteral("collapse_whitespace"),
        QStringLiteral("case_sensitive"), QStringLiteral("diacritics_required"),
        QStringLiteral("final_period_optional")};
    if (!expectedKeys(answer, where, partial ? QStringList() : keys,
                      partial ? keys : QStringList(), error)) return false;
    if (answer.contains(QStringLiteral("unicode_normalization")) &&
        answer.value(QStringLiteral("unicode_normalization")).toString() != QLatin1String("NFC")) {
        error = where + QStringLiteral(".unicode_normalization: expected NFC"); return false;
    }
    for (const QString &key : keys.mid(1))
        if (answer.contains(key) && !answer.value(key).isBool()) {
            error = where + QLatin1Char('.') + key + QStringLiteral(": expected true or false");
            return false;
        }
    return true;
}

bool validateWordEntries(const QJsonObject &entries, const QJsonObject &parts,
                         const QJsonObject &sets, QString &error)
{
    for (auto it = entries.begin(); it != entries.end(); ++it) {
        const QString where = QStringLiteral("word_entry.%1").arg(it.key());
        const QJsonObject entry = it.value().toObject();
        if (!parts.contains(it.key()) || entry.isEmpty() ||
            !expectedKeys(entry, where, {}, {QStringLiteral("form_sets"),
                QStringLiteral("form_sets_by"), QStringLiteral("fields"),
                QStringLiteral("hints"), QStringLiteral("suggestions"),
                QStringLiteral("display_form")}, error)) {
            if (error.isEmpty()) error = where + QStringLiteral(": unknown word type or empty entry");
            return false;
        }
        if (entry.contains(QStringLiteral("display_form")) &&
            entry.value(QStringLiteral("display_form")).toString().isEmpty()) {
            error = where + QStringLiteral(".display_form: expected form slot"); return false;
        }
        QStringList selected;
        if (entry.contains(QStringLiteral("form_sets")) &&
            !stringArray(entry.value(QStringLiteral("form_sets")), where + QStringLiteral(".form_sets"),
                         selected, error)) return false;
        if (entry.contains(QStringLiteral("form_sets_by")) &&
            !entry.value(QStringLiteral("form_sets_by")).isObject()) {
            error = where + QStringLiteral(": form_sets_by must be a mapping"); return false;
        }
        const QJsonObject by = entry.value(QStringLiteral("form_sets_by")).toObject();
        if (!by.isEmpty()) {
            if (!expectedKeys(by, where + QStringLiteral(".form_sets_by"),
                {QStringLiteral("feature"), QStringLiteral("values")}, {}, error) ||
                !by.value(QStringLiteral("feature")).isString() ||
                by.value(QStringLiteral("values")).toObject().isEmpty()) return false;
            const QJsonObject variants = by.value(QStringLiteral("values")).toObject();
            for (auto choice = variants.begin(); choice != variants.end(); ++choice) {
                if (choice.key().isEmpty() || !choice.value().isString() ||
                    choice.value().toString().isEmpty()) {
                    error = where + QStringLiteral(": invalid form-set choice"); return false;
                }
                selected.append(choice.value().toString());
            }
        }
        if (selected.isEmpty()) { error = where + QStringLiteral(": no form sets"); return false; }
        for (const QString &set : selected)
            if (sets.value(set).toObject().value(QStringLiteral("part_of_speech")).toString() != it.key()) {
                error = where + QStringLiteral(": invalid form set ") + set; return false;
            }
        if (entry.contains(QStringLiteral("fields")) &&
            !entry.value(QStringLiteral("fields")).isObject()) {
            error = where + QStringLiteral(": fields must be a mapping"); return false;
        }
        const QJsonObject fields = entry.value(QStringLiteral("fields")).toObject();
        for (auto field = fields.begin(); field != fields.end(); ++field) {
            const QString path = where + QStringLiteral(".fields.") + field.key();
            const QJsonObject details = field.value().toObject();
            if (!expectedKeys(details, path, {QStringLiteral("label")},
                {QStringLiteral("options"), QStringLiteral("type"), QStringLiteral("default"),
                 QStringLiteral("derive_from"), QStringLiteral("values")}, error) ||
                details.value(QStringLiteral("label")).toString().isEmpty()) return false;
            const bool options = !details.value(QStringLiteral("options")).toObject().isEmpty();
            const bool derived = !details.value(QStringLiteral("derive_from")).toString().isEmpty();
            const bool text = details.value(QStringLiteral("type")).toString() == QLatin1String("text");
            if (int(options) + int(derived) + int(text) != 1) {
                error = path + QStringLiteral(": choose options, derived value, or text"); return false;
            }
            if (details.contains(QStringLiteral("options"))) {
                const QJsonObject choices = details.value(QStringLiteral("options")).toObject();
                for (auto option = choices.begin(); option != choices.end(); ++option)
                    if (option.key().isEmpty() || option.value().toString().isEmpty()) {
                        error = path + QStringLiteral(": invalid option label"); return false;
                    }
            }
            if (derived && (!fields.contains(details.value(QStringLiteral("derive_from")).toString()) ||
                            details.value(QStringLiteral("values")).toObject().isEmpty())) {
                error = path + QStringLiteral(": invalid derived field"); return false;
            }
            if (details.contains(QStringLiteral("default")) &&
                details.value(QStringLiteral("default")).toString() != QLatin1String("lemma")) {
                error = path + QStringLiteral(": only lemma is supported as a default"); return false;
            }
        }
        if (!by.isEmpty() && !fields.contains(by.value(QStringLiteral("feature")).toString())) {
            error = where + QStringLiteral(": form-set selector must be an entry field"); return false;
        }
        if (entry.contains(QStringLiteral("hints")) && !entry.value(QStringLiteral("hints")).isString()) {
            error = where + QStringLiteral(": hints must be text"); return false;
        }
        if (entry.contains(QStringLiteral("suggestions")) &&
            !entry.value(QStringLiteral("suggestions")).isArray()) {
            error = where + QStringLiteral(": suggestions must be a list"); return false;
        }
        for (const QJsonValue &rule : entry.value(QStringLiteral("suggestions")).toArray()) {
            const QJsonObject object = rule.toObject();
            if (!expectedKeys(object, where + QStringLiteral(".suggestions"),
                              {QStringLiteral("when"), QStringLiteral("template")}, {}, error) ||
                !object.value(QStringLiteral("when")).isObject() ||
                object.value(QStringLiteral("template")).toString().isEmpty()) return false;
        }
    }
    return true;
}

bool validatePack(const QJsonObject &root, const QString &directory,
                  LanguagePack &pack, QString &error)
{
    if (!expectedKeys(root, QStringLiteral("pack"),
        {QStringLiteral("schema_version"), QStringLiteral("language"),
         QStringLiteral("parts_of_speech"), QStringLiteral("features"),
         QStringLiteral("form_sets"), QStringLiteral("modes"),
         QStringLiteral("keyboard"), QStringLiteral("answer")},
        {QStringLiteral("morphology"), QStringLiteral("word_entry"),
         QStringLiteral("sentence_extension")}, error)) return false;
    if (root.value(QStringLiteral("schema_version")).toInt(-1) != 1) {
        error = QStringLiteral("schema_version: expected version 1"); return false;
    }
    if (root.contains(QStringLiteral("sentence_extension"))) {
        const QString name = root.value(QStringLiteral("sentence_extension")).toString();
        static const QRegularExpression filename(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9._-]*\\.yaml$"));
        if (!filename.match(name).hasMatch()) {
            error = QStringLiteral("sentence_extension: expected a YAML filename in the pack directory");
            return false;
        }
    }
    const QJsonObject language = root.value(QStringLiteral("language")).toObject();
    if (!expectedKeys(language, QStringLiteral("language"),
        {QStringLiteral("id"), QStringLiteral("display_name"),
         QStringLiteral("autonym"), QStringLiteral("locale")},
        {QStringLiteral("sort_order"), QStringLiteral("legacy_attempt_name")}, error)) return false;
    if (!nonemptyString(language, QStringLiteral("id"), QStringLiteral("language"), pack.id, error) ||
        !nonemptyString(language, QStringLiteral("display_name"), QStringLiteral("language"), pack.displayName, error) ||
        !nonemptyString(language, QStringLiteral("autonym"), QStringLiteral("language"), pack.autonym, error) ||
        !nonemptyString(language, QStringLiteral("locale"), QStringLiteral("language"), pack.locale, error))
        return false;
    static const QRegularExpression languageId(QStringLiteral("^[a-z]{2,3}(?:-[A-Z][A-Za-z0-9]{1,7})*$"));
    static const QRegularExpression id(QStringLiteral("^[a-z0-9][a-z0-9_]*$"));
    if (!languageId.match(pack.id).hasMatch() || pack.id != directory ||
        !languageId.match(pack.locale).hasMatch()) {
        error = QStringLiteral("language.id or locale: expected a valid ID matching the pack directory");
        return false;
    }
    if (language.contains(QStringLiteral("sort_order"))) {
        const int order = language.value(QStringLiteral("sort_order")).toInt(-1);
        if (order < 0) {
            error = QStringLiteral("language.sort_order: expected a nonnegative integer");
            return false;
        }
        pack.sortOrder = order;
    }
    if (language.contains(QStringLiteral("legacy_attempt_name"))) {
        QString legacy;
        if (!nonemptyString(language, QStringLiteral("legacy_attempt_name"),
                            QStringLiteral("language"), legacy, error)) return false;
    }
    const QJsonObject parts = root.value(QStringLiteral("parts_of_speech")).toObject();
    const QJsonObject features = root.value(QStringLiteral("features")).toObject();
    const QJsonObject formSets = root.value(QStringLiteral("form_sets")).toObject();
    const QJsonArray modes = root.value(QStringLiteral("modes")).toArray();
    const QJsonObject keyboard = root.value(QStringLiteral("keyboard")).toObject();
    const QJsonObject answer = root.value(QStringLiteral("answer")).toObject();
    if (parts.isEmpty() || features.isEmpty() || formSets.isEmpty() || modes.isEmpty() ||
        !keyboard.value(QStringLiteral("rows")).isArray() || answer.isEmpty()) {
        error = QStringLiteral("pack: parts_of_speech, features, form_sets, modes, keyboard, or answer is missing");
        return false;
    }
    if (root.contains(QStringLiteral("morphology")) &&
        !validateMorphology(root.value(QStringLiteral("morphology")),
                            QStringLiteral("morphology"), error)) return false;
    QStringList rows;
    if (!stringArray(keyboard.value(QStringLiteral("rows")), QStringLiteral("keyboard.rows"), rows, error))
        return false;
    if (!expectedKeys(keyboard, QStringLiteral("keyboard"), {QStringLiteral("rows")}, {}, error) ||
        !validateAnswer(answer, QStringLiteral("answer"), false, error)) return false;
    for (auto it = parts.begin(); it != parts.end(); ++it)
        if (!id.match(it.key()).hasMatch() || !it.value().isString() || it.value().toString().isEmpty()) {
            error = QStringLiteral("parts_of_speech.%1: invalid ID or label").arg(it.key()); return false;
        }
    for (auto it = features.begin(); it != features.end(); ++it) {
        const QJsonObject choices = it.value().toObject();
        if (!id.match(it.key()).hasMatch() || choices.isEmpty()) {
            error = QStringLiteral("features.%1: invalid or empty feature").arg(it.key()); return false;
        }
        for (auto choice = choices.begin(); choice != choices.end(); ++choice)
            if (!id.match(choice.key()).hasMatch() || !choice.value().isString() ||
                choice.value().toString().isEmpty()) {
                error = QStringLiteral("features.%1.%2: invalid ID or label").arg(it.key(), choice.key());
                return false;
            }
    }
    QSet<QString> generatedSlots;
    for (auto it = formSets.begin(); it != formSets.end(); ++it) {
        const QString where = QStringLiteral("form_sets.%1").arg(it.key());
        const QJsonObject definition = it.value().toObject();
        if (!expectedKeys(definition, where,
            {QStringLiteral("part_of_speech"), QStringLiteral("dimensions"),
             QStringLiteral("groups")}, {QStringLiteral("fluency_dimensions")}, error)) return false;
        if (!id.match(it.key()).hasMatch() ||
            !parts.contains(definition.value(QStringLiteral("part_of_speech")).toString())) {
            error = where + QStringLiteral(": invalid ID or word type"); return false;
        }
        QStringList dimensions;
        if (!stringArray(definition.value(QStringLiteral("dimensions")), where + QStringLiteral(".dimensions"),
                         dimensions, error)) return false;
        for (const QString &axis : dimensions)
            if (!features.contains(axis)) {
                error = where + QStringLiteral(".dimensions: unknown feature ") + axis; return false;
            }
        if (definition.contains(QStringLiteral("fluency_dimensions"))) {
            QStringList ratingAxes;
            if (!stringArray(definition.value(QStringLiteral("fluency_dimensions")),
                    where + QStringLiteral(".fluency_dimensions"), ratingAxes, error)) return false;
            for (const QString &axis : ratingAxes)
                if (!features.contains(axis)) {
                    error = where + QStringLiteral(".fluency_dimensions: unknown feature ") + axis;
                    return false;
                }
        }
        const QJsonArray groups = definition.value(QStringLiteral("groups")).toArray();
        if (groups.isEmpty()) { error = where + QStringLiteral(".groups: expected groups"); return false; }
        for (int groupIndex = 0; groupIndex < groups.size(); ++groupIndex) {
            const QString groupPath = QStringLiteral("%1.groups[%2]").arg(where).arg(groupIndex);
            const QJsonObject group = groups.at(groupIndex).toObject();
            QStringList products{QString()};
            for (const QString &axis : dimensions) {
                QStringList choices;
                if (!stringArray(group.value(axis), groupPath + QLatin1Char('.') + axis,
                                 choices, error)) return false;
                QStringList next;
                for (const QString &prefix : products)
                    for (const QString &choice : choices) {
                        if (!features.value(axis).toObject().contains(choice)) {
                            error = groupPath + QLatin1Char('.') + axis +
                                QStringLiteral(": unknown value ") + choice; return false;
                        }
                        next.append(prefix.isEmpty() ? choice : prefix + QLatin1Char('.') + choice);
                    }
                products = next;
            }
            if (group.size() != dimensions.size()) {
                error = groupPath + QStringLiteral(": group must contain exactly its dimensions");
                return false;
            }
            for (const QString &product : products) {
                const QString slot = it.key() + QLatin1Char('.') + product;
                if (generatedSlots.contains(slot)) {
                    error = groupPath + QStringLiteral(": duplicate form slot ") + slot;
                    return false;
                }
                generatedSlots.insert(slot);
                if (generatedSlots.size() > 10000) { error = where + QStringLiteral(": too many slots"); return false; }
            }
        }
    }
    pack.formSlotCount = generatedSlots.size();
    if (root.contains(QStringLiteral("word_entry"))) {
        if (!root.value(QStringLiteral("word_entry")).isObject() ||
            root.value(QStringLiteral("word_entry")).toObject().isEmpty()) {
            error = QStringLiteral("word_entry: expected a nonempty mapping"); return false;
        }
        if (!validateWordEntries(root.value(QStringLiteral("word_entry")).toObject(),
                                 parts, formSets, error)) return false;
        const QJsonObject entries = root.value(QStringLiteral("word_entry")).toObject();
        for (auto it = entries.begin(); it != entries.end(); ++it) {
            const QJsonObject entry = it.value().toObject();
            if (entry.contains(QStringLiteral("display_form")) &&
                !generatedSlots.contains(entry.value(QStringLiteral("display_form")).toString())) {
                error = QStringLiteral("word_entry.%1.display_form: unknown form slot").arg(it.key());
                return false;
            }
        }
    }
    QSet<QString> modeIds;
    for (int index = 0; index < modes.size(); ++index) {
        const QString where = QStringLiteral("modes[%1]").arg(index);
        const QJsonObject object = modes.at(index).toObject();
        if (!expectedKeys(object, where,
            {QStringLiteral("id"), QStringLiteral("title"), QStringLiteral("description"),
             QStringLiteral("action"), QStringLiteral("status"), QStringLiteral("engine"),
             QStringLiteral("vocabulary"), QStringLiteral("form_sets"),
             QStringLiteral("prompt")}, {QStringLiteral("answer"), QStringLiteral("context"),
             QStringLiteral("phrase")}, error)) return false;
        PackMode mode;
        if (!nonemptyString(object, QStringLiteral("id"), where, mode.id, error) ||
            !nonemptyString(object, QStringLiteral("title"), where, mode.title, error) ||
            !nonemptyString(object, QStringLiteral("description"), where, mode.description, error) ||
            !nonemptyString(object, QStringLiteral("action"), where, mode.action, error) ||
            !nonemptyString(object, QStringLiteral("status"), where, mode.status, error) ||
            !nonemptyString(object, QStringLiteral("engine"), where, mode.engine, error)) return false;
        if (!id.match(mode.id).hasMatch() || modeIds.contains(mode.id) ||
            (mode.status != QLatin1String("ready") && mode.status != QLatin1String("planned")) ||
            !QStringList{QStringLiteral("paradigm"), QStringLiteral("governed_phrase"),
                         QStringLiteral("sentence"), QStringLiteral("audio")}.contains(mode.engine)) {
            error = where + QStringLiteral(": invalid or duplicate mode ID, status, or engine"); return false;
        }
        modeIds.insert(mode.id);
        QStringList vocabulary, referencedSets;
        if (!stringArray(object.value(QStringLiteral("vocabulary")), where + QStringLiteral(".vocabulary"),
                         vocabulary, error, true) ||
            !stringArray(object.value(QStringLiteral("form_sets")), where + QStringLiteral(".form_sets"),
                         referencedSets, error, true)) return false;
        for (const QString &part : vocabulary)
            if (!parts.contains(part)) {
                error = where + QStringLiteral(".vocabulary: unknown word type ") + part; return false;
            }
        for (const QString &set : referencedSets)
            if (!formSets.contains(set) ||
                !vocabulary.contains(formSets.value(set).toObject().value(QStringLiteral("part_of_speech")).toString())) {
                error = where + QStringLiteral(".form_sets: unknown or incompatible form set ") + set; return false;
            }
        if (mode.status == QLatin1String("ready") &&
            ((mode.engine == QLatin1String("paradigm") && referencedSets.isEmpty()) ||
             (mode.engine == QLatin1String("governed_phrase") && vocabulary.size() < 2))) {
            error = where + QStringLiteral(": ready mode lacks required vocabulary or form slots");
            return false;
        }
        const QJsonObject prompt = object.value(QStringLiteral("prompt")).toObject();
        if (!expectedKeys(prompt, where + QStringLiteral(".prompt"),
            {QStringLiteral("title"), QStringLiteral("fields")}, {}, error)) return false;
        QString promptTitle;
        if (!nonemptyString(prompt, QStringLiteral("title"), where + QStringLiteral(".prompt"),
                            promptTitle, error) ||
            !prompt.value(QStringLiteral("fields")).isObject()) {
            if (error.isEmpty()) error = where + QStringLiteral(".prompt.fields: expected mapping");
            return false;
        }
        const QJsonObject fields = prompt.value(QStringLiteral("fields")).toObject();
        for (auto field = fields.begin(); field != fields.end(); ++field) {
            if (!id.match(field.key()).hasMatch() ||
                !field.value().isString() || field.value().toString().isEmpty() ||
                !(features.contains(field.key()) || parts.contains(field.key()) ||
                  QStringList{QStringLiteral("lemma"), QStringLiteral("meaning"),
                              QStringLiteral("sentence"), QStringLiteral("preposition"),
                              QStringLiteral("context")}.contains(field.key()))) {
                error = where + QStringLiteral(".prompt.fields: unknown field ") + field.key();
                return false;
            }
        }
        if (object.contains(QStringLiteral("context"))) {
            const QJsonObject context = object.value(QStringLiteral("context")).toObject();
            if (mode.engine != QLatin1String("paradigm") ||
                context.value(QStringLiteral("type")).toString() != QLatin1String("noun_phrase") ||
                !vocabulary.contains(QStringLiteral("noun")) ||
                !context.value(QStringLiteral("noun_class_feature")).isString() ||
                !QStringList{QStringLiteral("bare_noun"), QStringLiteral("article_and_noun")}
                    .contains(context.value(QStringLiteral("noun_form_layout")).toString())) {
                error = where + QStringLiteral(".context: invalid noun phrase context"); return false;
            }
        }
        if (mode.engine == QLatin1String("governed_phrase") && mode.status == QLatin1String("ready")) {
            const QJsonObject phrase = object.value(QStringLiteral("phrase")).toObject();
            QStringList numbers;
            if (phrase.isEmpty() || !stringArray(phrase.value(QStringLiteral("numbers")),
                    where + QStringLiteral(".phrase.numbers"), numbers, error) ||
                !vocabulary.contains(QStringLiteral("preposition")) ||
                !vocabulary.contains(QStringLiteral("noun")) ||
                !QStringList{QStringLiteral("intact"), QStringLiteral("drop_first_word")}
                    .contains(phrase.value(QStringLiteral("noun_form_layout")).toString())) {
                if (error.isEmpty()) error = where + QStringLiteral(".phrase: invalid phrase rules");
                return false;
            }
            const QJsonObject numberLabels = features.value(QStringLiteral("number")).toObject();
            for (const QString &number : numbers)
                if (!numberLabels.contains(number)) {
                    error = where + QStringLiteral(".phrase.numbers: unknown number ") + number;
                    return false;
                }
        }
        if (object.contains(QStringLiteral("answer"))) {
            if (!object.value(QStringLiteral("answer")).isObject() ||
                !validateAnswer(object.value(QStringLiteral("answer")).toObject(),
                                where + QStringLiteral(".answer"), true, error)) return false;
        }
        pack.modes.append(mode);
    }
    pack.definition = root;
    return true;
}
}

bool loadLanguagePack(const QString &path, LanguagePack &pack, QString &error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        error = QStringLiteral("could not open file: %1").arg(file.errorString());
        return false;
    }
    if (file.size() > 1000000) { error = QStringLiteral("manifest exceeds 1 MB"); return false; }
    PackYamlReader reader;
    QJsonObject root;
    if (!reader.read(QString::fromUtf8(file.readAll()), root, error) ||
        !validatePack(root, QFileInfo(path).dir().dirName(), pack, error)) return false;
    const QString extensionName = root.value(QStringLiteral("sentence_extension")).toString();
    if (!extensionName.isEmpty()) {
        const QString extensionPath = QFileInfo(path).dir().filePath(extensionName);
        const QString packDirectory = QFileInfo(path).dir().canonicalPath();
        const QString resolvedExtension = QFileInfo(extensionPath).canonicalFilePath();
        if (resolvedExtension.isEmpty() ||
            !resolvedExtension.startsWith(packDirectory + QDir::separator())) {
            error = QStringLiteral("sentence_extension: file must be inside the pack directory");
            return false;
        }
        QFile extensionFile(extensionPath);
        if (!extensionFile.open(QIODevice::ReadOnly)) {
            error = QStringLiteral("sentence_extension: could not open %1: %2")
                        .arg(extensionName, extensionFile.errorString());
            return false;
        }
        if (extensionFile.size() > 1000000) {
            error = QStringLiteral("sentence_extension: file exceeds 1 MB"); return false;
        }
        PackYamlReader extensionReader;
        QJsonObject extension;
        if (!extensionReader.read(QString::fromUtf8(extensionFile.readAll()), extension, error)) {
            error = QStringLiteral("sentence_extension %1: %2").arg(extensionName, error);
            return false;
        }
        if (!expectedKeys(extension, QStringLiteral("sentence_extension"),
                          {QStringLiteral("schema_version"), QStringLiteral("templates")}, {}, error))
            return false;
        if (extension.value(QStringLiteral("schema_version")).toInt(-1) != 1 ||
            !extension.value(QStringLiteral("templates")).isArray() ||
            !extension.value(QStringLiteral("templates")).toArray().isEmpty()) {
            error = QStringLiteral("sentence_extension: version 1 currently requires an empty templates list");
            return false;
        }
        pack.sentenceExtensionPath = QFileInfo(extensionPath).absoluteFilePath();
        pack.sentenceExtension = extension;
    }
    pack.filePath = QFileInfo(path).absoluteFilePath();
    loadedDefinitions().insert(pack.id, pack.definition);
    return true;
}

QString packFeatureLabel(const QString &languageId, const QString &featureId,
                         const QString &valueId)
{
    if (!loadedDefinitions().contains(languageId)) discoverLanguagePacks();
    const QString label = loadedDefinitions().value(languageId)
        .value(QStringLiteral("features")).toObject().value(featureId).toObject()
        .value(valueId).toString();
    return label.isEmpty() ? valueId : label;
}

QString packDisplayName(const QString &languageId)
{
    if (!loadedDefinitions().contains(languageId)) discoverLanguagePacks();
    const QString name = loadedDefinitions().value(languageId)
        .value(QStringLiteral("language")).toObject()
        .value(QStringLiteral("display_name")).toString();
    return name.isEmpty() ? languageId : name;
}

QStringList packFormValues(const QString &languageId, const QString &formSetId,
                           const QString &featureId)
{
    if (!loadedDefinitions().contains(languageId)) discoverLanguagePacks();
    const QJsonObject set = loadedDefinitions().value(languageId)
        .value(QStringLiteral("form_sets")).toObject().value(formSetId).toObject();
    QStringList values;
    for (const QJsonValue &groupValue : set.value(QStringLiteral("groups")).toArray())
        for (const QJsonValue &value : groupValue.toObject().value(featureId).toArray())
            if (!values.contains(value.toString())) values.append(value.toString());
    return values;
}

QJsonValue morphologyValue(const QString &languageId, const QStringList &path)
{
    if (!loadedDefinitions().contains(languageId)) discoverLanguagePacks();
    QJsonValue value = loadedDefinitions().value(languageId).value(QStringLiteral("morphology"));
    for (const QString &part : path) value = value.toObject().value(part);
    return value;
}

QString packMorphologyValue(const QString &languageId, const QStringList &path)
{
    return morphologyValue(languageId, path).toString();
}

QStringList packMorphologyList(const QString &languageId, const QStringList &path)
{
    QStringList result;
    for (const QJsonValue &value : morphologyValue(languageId, path).toArray())
        result.append(value.toString());
    return result;
}

PackDiscovery discoverLanguagePacks()
{
    PackDiscovery result;
    QStringList roots;
    const QString overrideRoot = qEnvironmentVariable("LANGTRAINER_PACK_DIR");
    if (!overrideRoot.isEmpty()) roots.append(overrideRoot);
    const QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (!appData.isEmpty()) roots.append(QDir(appData).filePath(QStringLiteral("language-packs")));
#ifdef LANGTRAINER_SOURCE_PACK_DIR
    roots.append(QString::fromUtf8(LANGTRAINER_SOURCE_PACK_DIR));
#endif
    roots.append(QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("language-packs")));
    QSet<QString> seenRoots, seenLanguages;
    for (const QString &root : roots) {
        const QDir directory(root);
        if (!directory.exists()) {
            if (root == overrideRoot)
                result.errors.append(QStringLiteral("LANGTRAINER_PACK_DIR does not exist: %1").arg(root));
            continue;
        }
        const QString canonical = directory.canonicalPath();
        if (seenRoots.contains(canonical)) continue;
        seenRoots.insert(canonical);
        for (const QString &folder : directory.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
            if (seenLanguages.contains(folder)) continue;
            seenLanguages.insert(folder);
            const QString path = directory.filePath(folder + QStringLiteral("/pack.yaml"));
            LanguagePack pack;
            QString error;
            if (!loadLanguagePack(path, pack, error))
                result.errors.append(QStringLiteral("%1: %2").arg(path, error));
            else
                result.packs.append(pack);
        }
    }
    std::sort(result.packs.begin(), result.packs.end(),
              [](const LanguagePack &left, const LanguagePack &right) {
                  return left.sortOrder == right.sortOrder ? left.id < right.id
                                                           : left.sortOrder < right.sortOrder;
              });
    return result;
}

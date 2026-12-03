#include "wordentry.h"

#include <QJsonArray>
#include <QRegularExpression>

namespace {
QString resolvedValue(const QString &token, const QJsonObject &features,
                      const QHash<QString, QString> &dimensions, const QString &lemma,
                      bool allowLiteral)
{
    if (token == QLatin1String("lemma")) return lemma;
    if (token == QLatin1String("lemma_drop_2")) return lemma.size() > 2 ? lemma.left(lemma.size() - 2) : QString();
    if (token == QLatin1String("lemma_last_2")) return lemma.size() > 2 ? lemma.right(2) : QString();
    if (dimensions.contains(token)) return dimensions.value(token);
    if (features.contains(token)) return features.value(token).toString();
    return allowLiteral ? token : QString();
}

QString expand(const QString &pattern, const QJsonObject &pack, const QJsonObject &features,
               const QHash<QString, QString> &dimensions, const QString &lemma)
{
    static const QRegularExpression token(QStringLiteral("\\{([^{}]+)\\}"));
    QString result;
    int from = 0;
    auto matches = token.globalMatch(pattern);
    while (matches.hasNext()) {
        const auto match = matches.next();
        result += pattern.mid(from, match.capturedStart() - from);
        const QString expression = match.captured(1);
        if (expression.startsWith(QLatin1String("lookup:"))) {
            const QStringList pieces = expression.split(QLatin1Char(':'));
            if (pieces.size() < 3) return {};
            QJsonValue value = pack.value(QStringLiteral("morphology"))
                                   .toObject().value(pieces.at(1));
            for (int i = 2; i < pieces.size(); ++i)
                value = value.toObject().value(resolvedValue(pieces.at(i), features,
                                                             dimensions, lemma, true));
            if (!value.isString()) return {};
            result += value.toString();
        } else {
            const QString value = resolvedValue(expression, features, dimensions, lemma, false);
            if (value.isEmpty()) return {};
            result += value;
        }
        from = match.capturedEnd();
    }
    return result + pattern.mid(from);
}
}

QJsonObject WordEntry::definition(const QJsonObject &pack, const QString &part)
{
    return pack.value(QStringLiteral("word_entry")).toObject().value(part).toObject();
}

bool WordEntry::validateFeatures(const QJsonObject &entry, const QJsonObject &features,
                                 QString &error)
{
    error.clear();
    const QJsonObject fields = entry.value(QStringLiteral("fields")).toObject();
    for (auto it = fields.begin(); it != fields.end(); ++it) {
        const QJsonObject field = it.value().toObject();
        const QString value = features.value(it.key()).toString();
        if (value.trimmed().isEmpty()) {
            error = QStringLiteral("Enter %1.").arg(field.value(QStringLiteral("label")).toString(it.key()));
            return false;
        }
        const QJsonObject options = field.value(QStringLiteral("options")).toObject();
        if (!options.isEmpty() && !options.contains(value)) {
            error = QStringLiteral("Invalid value for %1.").arg(it.key());
            return false;
        }
        const QString source = field.value(QStringLiteral("derive_from")).toString();
        if (!source.isEmpty() && field.value(QStringLiteral("values")).toObject()
                                     .value(features.value(source).toString()).toString() != value) {
            error = QStringLiteral("%1 does not match %2.").arg(it.key(), source);
            return false;
        }
    }
    return true;
}

QVector<EntryFormSlot> WordEntry::requiredSlots(const QJsonObject &pack, const QString &part,
                                        const QJsonObject &features, QString &error)
{
    QVector<EntryFormSlot> result;
    const QJsonObject entry = definition(pack, part);
    if (entry.isEmpty() || !validateFeatures(entry, features, error)) {
        if (entry.isEmpty()) error = QStringLiteral("This word type cannot be added from this pack.");
        return result;
    }
    QStringList sets;
    for (const QJsonValue &value : entry.value(QStringLiteral("form_sets")).toArray())
        sets.append(value.toString());
    const QJsonObject selected = entry.value(QStringLiteral("form_sets_by")).toObject();
    if (!selected.isEmpty()) {
        const QString feature = selected.value(QStringLiteral("feature")).toString();
        const QString set = selected.value(QStringLiteral("values")).toObject()
                                .value(features.value(feature).toString()).toString();
        if (set.isEmpty()) {
            error = QStringLiteral("No form set matches %1.").arg(feature);
            return {};
        }
        sets.append(set);
    }
    const QJsonObject allSets = pack.value(QStringLiteral("form_sets")).toObject();
    const QJsonObject labels = pack.value(QStringLiteral("features")).toObject();
    for (const QString &setName : sets) {
        const QJsonObject set = allSets.value(setName).toObject();
        if (set.value(QStringLiteral("part_of_speech")).toString() != part) {
            error = QStringLiteral("Invalid form set %1 for %2.").arg(setName, part);
            return {};
        }
        QStringList axes;
        for (const QJsonValue &axis : set.value(QStringLiteral("dimensions")).toArray())
            axes.append(axis.toString());
        for (const QJsonValue &groupValue : set.value(QStringLiteral("groups")).toArray()) {
            QVector<EntryFormSlot> products(1);
            products[0].id = setName;
            for (const QString &axis : axes) {
                QVector<EntryFormSlot> next;
                for (const EntryFormSlot &prefix : products)
                    for (const QJsonValue &option : groupValue.toObject().value(axis).toArray()) {
                        EntryFormSlot slot = prefix;
                        const QString id = option.toString();
                        slot.id += QLatin1Char('.') + id;
                        slot.dimensions.insert(axis, id);
                        const QString title = labels.value(axis).toObject().value(id).toString(id);
                        if (!slot.label.isEmpty()) slot.label += QStringLiteral(" · ");
                        slot.label += title;
                        next.append(slot);
                    }
                products = next;
            }
            for (EntryFormSlot &slot : products) {
                if (sets.size() > 1) slot.label.prepend(setName + QStringLiteral(" · "));
                result.append(slot);
            }
        }
    }
    if (result.isEmpty()) error = QStringLiteral("The pack defines no required forms for %1.").arg(part);
    return result;
}

QString WordEntry::suggestion(const QJsonObject &pack, const QJsonObject &entry,
                              const QJsonObject &features, const QString &lemma,
                              const EntryFormSlot &slot)
{
    for (const QJsonValue &ruleValue : entry.value(QStringLiteral("suggestions")).toArray()) {
        const QJsonObject rule = ruleValue.toObject();
        bool matches = true;
        const QJsonObject when = rule.value(QStringLiteral("when")).toObject();
        for (auto it = when.begin(); it != when.end(); ++it) {
            const QString actual = slot.dimensions.contains(it.key())
                ? slot.dimensions.value(it.key()) : features.value(it.key()).toString();
            if (actual != it.value().toString()) { matches = false; break; }
        }
        if (matches) {
            const QString result = expand(rule.value(QStringLiteral("template")).toString(),
                                          pack, features, slot.dimensions, lemma);
            if (!result.isEmpty()) return result;
        }
    }
    return {};
}

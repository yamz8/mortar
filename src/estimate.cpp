#include "estimate.h"

#include "csi.h"
#include "csv.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMap>
#include <QSaveFile>
#include <QSet>
#include <QUuid>
#include <algorithm>
#include <cmath>
#include <numeric>

namespace {
QString tr(const char *text) { return QCoreApplication::translate("Estimate", text); }

Cents cents(const QJsonValue &value) { return Cents(std::llround(value.toDouble())); }
QString sourceKind(const QString &source) { return source.section(':', 0, 0); }
QString sourceId(const QString &source) { return source.section(':', 1); }
}

QString newId() { return QUuid::createUuid().toString(QUuid::Id128).left(12); }

QString takeoffKey(const QString &name) { return name.simplified().toLower(); }

QString PriceItem::division() const {
    // The first run of digits: "09 21 16", "092116", and "09-210" are all
    // division 09, and a lone "3" is 03.
    QString digits;
    for (const QChar c : code) {
        if (c.isDigit())
            digits += c;
        else if (!digits.isEmpty())
            break;
    }
    if (digits.isEmpty())
        return {};
    return digits.size() == 1 ? "0" + digits : digits.left(2);
}

QJsonObject PriceItem::toJson() const {
    return {{"id", id},       {"code", code},         {"description", description},
            {"unit", unit},   {"material", material}, {"labor", labor},
            {"equipment", equipment}, {"waste", waste}};
}

PriceItem PriceItem::fromJson(const QJsonObject &o) {
    PriceItem item;
    item.id = o.value("id").toString();
    item.code = o.value("code").toString();
    item.description = o.value("description").toString();
    item.unit = o.value("unit").toString();
    item.material = cents(o.value("material"));
    item.labor = cents(o.value("labor"));
    item.equipment = cents(o.value("equipment"));
    item.waste = o.value("waste").toDouble();
    if (item.id.isEmpty())
        item.id = newId();
    return item;
}

QJsonObject Assembly::toJson() const {
    QJsonArray parts;
    for (const auto &c : components)
        parts.append(QJsonObject{{"item", c.itemId}, {"factor", c.factor}});
    return {{"id", id}, {"code", code}, {"name", name}, {"unit", unit}, {"components", parts}};
}

Assembly Assembly::fromJson(const QJsonObject &o) {
    Assembly a;
    a.id = o.value("id").toString();
    a.code = o.value("code").toString();
    a.name = o.value("name").toString();
    a.unit = o.value("unit").toString();
    for (const auto &value : o.value("components").toArray()) {
        const QJsonObject c = value.toObject();
        a.components.append({c.value("item").toString(), c.value("factor").toDouble(1)});
    }
    if (a.id.isEmpty())
        a.id = newId();
    return a;
}

const PriceItem *PriceBook::item(const QString &id) const {
    for (const auto &i : items)
        if (i.id == id)
            return &i;
    return nullptr;
}

PriceItem *PriceBook::item(const QString &id) {
    for (auto &i : items)
        if (i.id == id)
            return &i;
    return nullptr;
}

const Assembly *PriceBook::assembly(const QString &id) const {
    for (const auto &a : assemblies)
        if (a.id == id)
            return &a;
    return nullptr;
}

Assembly *PriceBook::assembly(const QString &id) {
    for (auto &a : assemblies)
        if (a.id == id)
            return &a;
    return nullptr;
}

const PriceItem *PriceBook::findItem(const QString &text) const {
    const QString key = text.simplified();
    if (key.isEmpty())
        return nullptr;
    for (const auto &i : items)
        if (!i.code.isEmpty() && i.code.simplified().compare(key, Qt::CaseInsensitive) == 0)
            return &i;
    for (const auto &i : items)
        if (i.description.simplified().compare(key, Qt::CaseInsensitive) == 0)
            return &i;
    return nullptr;
}

const Assembly *PriceBook::findAssembly(const QString &text) const {
    const QString key = text.simplified();
    if (key.isEmpty())
        return nullptr;
    for (const auto &a : assemblies)
        if (a.name.simplified().compare(key, Qt::CaseInsensitive) == 0)
            return &a;
    for (const auto &a : assemblies)
        if (!a.code.isEmpty() && a.code.simplified().compare(key, Qt::CaseInsensitive) == 0)
            return &a;
    return nullptr;
}

bool PriceBook::hasSource(const QString &source) const {
    const QString kind = sourceKind(source), id = sourceId(source);
    return kind == "item" ? item(id) != nullptr : kind == "assembly" ? assembly(id) != nullptr : false;
}

QString PriceBook::sourceName(const QString &source) const {
    const QString kind = sourceKind(source), id = sourceId(source);
    if (kind == "item")
        if (const PriceItem *i = item(id))
            return i->description;
    if (kind == "assembly")
        if (const Assembly *a = assembly(id))
            return a->name;
    return {};
}

QString PriceBook::sourceUnit(const QString &source) const {
    const QString kind = sourceKind(source), id = sourceId(source);
    if (kind == "item")
        if (const PriceItem *i = item(id))
            return i->unit;
    if (kind == "assembly")
        if (const Assembly *a = assembly(id))
            return a->unit;
    return {};
}

Cents PriceBook::assemblyUnitCost(const Assembly &assembly) const {
    // Round each part the way one unit of a line does, then add. Rounding the
    // sum of the unrounded parts disagrees with that by a cent, and the price
    // book would show a different "per unit" than the estimate charges.
    Cents total = 0;
    for (const auto &c : assembly.components)
        if (const PriceItem *i = item(c.itemId))
            total += std::llround(c.factor * double(i->material)) + std::llround(c.factor * double(i->labor)) +
                     std::llround(c.factor * double(i->equipment));
    return total;
}

QJsonObject PriceBook::toJson() const {
    QJsonArray itemArray, assemblyArray;
    for (const auto &i : items)
        itemArray.append(i.toJson());
    for (const auto &a : assemblies)
        assemblyArray.append(a.toJson());
    QJsonObject names;
    for (auto it = takeoffNames.cbegin(); it != takeoffNames.cend(); ++it)
        names.insert(it.key(), it.value());
    QJsonObject o{{"format", "mortar-pricebook"}, {"version", 1}, {"items", itemArray}, {"assemblies", assemblyArray}};
    if (!names.isEmpty())
        o.insert("takeoffNames", names);
    return o;
}

PriceBook PriceBook::fromJson(const QJsonObject &o) {
    PriceBook book;
    for (const auto &value : o.value("items").toArray())
        book.items.append(PriceItem::fromJson(value.toObject()));
    for (const auto &value : o.value("assemblies").toArray())
        book.assemblies.append(Assembly::fromJson(value.toObject()));
    const QJsonObject names = o.value("takeoffNames").toObject();
    for (auto it = names.begin(); it != names.end(); ++it)
        book.takeoffNames.insert(it.key(), it.value().toString());
    return book;
}

EstimateLine *Estimate::line(int id) {
    for (auto &l : lines)
        if (l.id == id)
            return &l;
    return nullptr;
}

const EstimateLine *Estimate::line(int id) const {
    for (const auto &l : lines)
        if (l.id == id)
            return &l;
    return nullptr;
}

Allowance *Estimate::allowance(int id) {
    for (auto &a : allowances)
        if (a.id == id)
            return &a;
    return nullptr;
}

Alternate *Estimate::alternate(int id) {
    for (auto &a : alternates)
        if (a.id == id)
            return &a;
    return nullptr;
}

QJsonObject Estimate::toJson() const {
    QJsonArray lineArray;
    for (const auto &l : lines) {
        QJsonObject o{{"id", l.id}, {"description", l.description}, {"quantity", l.quantity}, {"unit", l.unit}};
        if (!l.source.isEmpty())
            o.insert("source", l.source);
        if (l.waste >= 0)
            o.insert("waste", l.waste);
        if (l.fromTakeoff)
            o.insert("fromTakeoff", true);
        lineArray.append(o);
    }
    QJsonArray allowanceArray, alternateArray;
    for (const auto &a : allowances) {
        QJsonObject o{{"id", a.id}, {"description", a.description}, {"amount", double(a.amount)}};
        if (!a.division.isEmpty())
            o.insert("division", a.division);
        allowanceArray.append(o);
    }
    for (const auto &a : alternates) {
        QJsonObject o{{"id", a.id}, {"description", a.description}, {"amount", double(a.amount)}};
        if (a.accepted)
            o.insert("accepted", true);
        alternateArray.append(o);
    }
    QJsonObject prices = this->prices.toJson();
    prices.remove("format");
    prices.remove("version");
    prices.remove("takeoffNames");
    QJsonObject o{{"format", "mortar-estimate"},
            {"version", 1},
            {"name", info.name},
            {"location", info.location},
            {"client", info.client},
            {"contractor", info.contractor},
            {"estimator", info.estimator},
            {"bidDate", info.bidDate.isValid() ? info.bidDate.toString(Qt::ISODate) : QString()},
            {"currency", info.currency},
            {"notes", info.notes},
            {"overhead", overhead},
            {"profit", profit},
            {"showMarkups", showMarkups},
            {"lines", lineArray},
            {"prices", prices},
            {"nextId", nextId},
            {"exportedTotal", double(exportedTotal)}};
    if (!exportedDigest.isEmpty())
        o.insert("exportedDigest", exportedDigest);
    if (!allowanceArray.isEmpty())
        o.insert("allowances", allowanceArray);
    if (!alternateArray.isEmpty())
        o.insert("alternates", alternateArray);
    return o;
}

Estimate Estimate::fromJson(const QJsonObject &o) {
    Estimate e;
    e.info.name = o.value("name").toString();
    e.info.location = o.value("location").toString();
    e.info.client = o.value("client").toString();
    e.info.contractor = o.value("contractor").toString();
    e.info.estimator = o.value("estimator").toString();
    e.info.bidDate = QDate::fromString(o.value("bidDate").toString(), Qt::ISODate);
    e.info.currency = o.value("currency").toString("$");
    e.info.notes = o.value("notes").toString();
    e.overhead = o.value("overhead").toDouble(10);
    e.profit = o.value("profit").toDouble(10);
    e.showMarkups = o.value("showMarkups").toBool();
    e.prices = PriceBook::fromJson(o.value("prices").toObject());
    int highest = 0;
    for (const auto &value : o.value("lines").toArray()) {
        const QJsonObject lo = value.toObject();
        EstimateLine l;
        l.id = lo.value("id").toInt();
        l.description = lo.value("description").toString();
        l.quantity = lo.value("quantity").toDouble();
        l.unit = lo.value("unit").toString();
        l.source = lo.value("source").toString();
        l.waste = lo.value("waste").toDouble(-1);
        l.fromTakeoff = lo.value("fromTakeoff").toBool();
        if (l.id <= 0)
            l.id = highest + 1;
        highest = std::max(highest, l.id);
        e.lines.append(l);
    }
    // Allowances and alternates share the lines' numbering, so ids stay
    // unique across the three.
    auto takeId = [&](int id) {
        if (id <= 0)
            id = highest + 1;
        highest = std::max(highest, id);
        return id;
    };
    for (const auto &value : o.value("allowances").toArray()) {
        const QJsonObject ao = value.toObject();
        e.allowances.append({takeId(ao.value("id").toInt()), ao.value("description").toString(),
                             ao.value("division").toString(), Cents(ao.value("amount").toDouble())});
    }
    for (const auto &value : o.value("alternates").toArray()) {
        const QJsonObject ao = value.toObject();
        e.alternates.append({takeId(ao.value("id").toInt()), ao.value("description").toString(),
                             Cents(ao.value("amount").toDouble()), ao.value("accepted").toBool()});
    }
    e.nextId = std::max(o.value("nextId").toInt(1), highest + 1);
    e.exportedTotal = Cents(o.value("exportedTotal").toDouble(-1));
    e.exportedDigest = o.value("exportedDigest").toString();
    return e;
}

void snapshotSource(Estimate &estimate, const PriceBook &book, const QString &source) {
    auto copyItem = [&](const QString &id) {
        const PriceItem *from = book.item(id);
        if (!from)
            return;
        if (PriceItem *into = estimate.prices.item(id))
            *into = *from;
        else
            estimate.prices.items.append(*from);
    };
    const QString kind = sourceKind(source), id = sourceId(source);
    if (kind == "item") {
        copyItem(id);
    } else if (kind == "assembly") {
        const Assembly *from = book.assembly(id);
        if (!from)
            return;
        for (const auto &c : from->components)
            copyItem(c.itemId);
        if (Assembly *into = estimate.prices.assembly(id))
            *into = *from;
        else
            estimate.prices.assemblies.append(*from);
    }
}

QStringList staleSources(const Estimate &estimate, const PriceBook &book) {
    QStringList stale;
    QSet<QString> seen;
    for (const auto &l : estimate.lines) {
        if (l.source.isEmpty() || seen.contains(l.source) || !book.hasSource(l.source))
            continue;
        seen.insert(l.source);
        const QString kind = sourceKind(l.source), id = sourceId(l.source);
        bool differs = false;
        if (kind == "item") {
            const PriceItem *mine = estimate.prices.item(id);
            differs = !mine || !(*mine == *book.item(id));
        } else {
            const Assembly *mine = estimate.prices.assembly(id), *theirs = book.assembly(id);
            differs = !mine || mine->toJson() != theirs->toJson();
            for (int i = 0; !differs && i < theirs->components.size(); ++i) {
                const PriceItem *a = estimate.prices.item(theirs->components[i].itemId);
                const PriceItem *b = book.item(theirs->components[i].itemId);
                differs = b && (!a || !(*a == *b));
            }
        }
        if (differs)
            stale << l.source;
    }
    return stale;
}

void refreshPrices(Estimate &estimate, const PriceBook &book) {
    for (const auto &l : estimate.lines)
        if (!l.source.isEmpty())
            snapshotSource(estimate, book, l.source);
    pruneUnusedPrices(estimate);
}

void pruneUnusedPrices(Estimate &estimate) {
    QSet<QString> used;
    for (const auto &l : estimate.lines)
        if (!l.source.isEmpty())
            used.insert(l.source);
    // The file holds only the copies its lines need.
    QSet<QString> keepItems, keepAssemblies;
    for (const QString &source : used) {
        if (sourceKind(source) == "item") {
            keepItems.insert(sourceId(source));
        } else if (const Assembly *a = estimate.prices.assembly(sourceId(source))) {
            keepAssemblies.insert(a->id);
            for (const auto &c : a->components)
                keepItems.insert(c.itemId);
        }
    }
    estimate.prices.items.erase(std::remove_if(estimate.prices.items.begin(), estimate.prices.items.end(),
                                               [&](const PriceItem &i) { return !keepItems.contains(i.id); }),
                                estimate.prices.items.end());
    estimate.prices.assemblies.erase(
        std::remove_if(estimate.prices.assemblies.begin(), estimate.prices.assemblies.end(),
                       [&](const Assembly &a) { return !keepAssemblies.contains(a.id); }),
        estimate.prices.assemblies.end());
}

QString normalUnit(const QString &unit) {
    QString u;
    for (const QChar c : unit.toLower())
        if (c.isLetterOrNumber() || c == QChar(0x00B2) || c == QChar(0x00B3))
            u += c;
    u.replace(QChar(0x00B2), '2').replace(QChar(0x00B3), '3');
    static const QHash<QString, QString> same = {
        {"ft", "lf"},   {"lf", "lf"},   {"lnft", "lf"},  {"linft", "lf"}, {"linearft", "lf"}, {"feet", "lf"},
        {"sqft", "sf"}, {"sf", "sf"},   {"ft2", "sf"},   {"sqf", "sf"},   {"squarefeet", "sf"},
        {"ea", "ea"},   {"each", "ea"}, {"pc", "ea"},    {"pcs", "ea"},   {"no", "ea"},        {"nr", "ea"},
        {"stk", "ea"},  {"m", "m"},     {"lm", "m"},     {"m2", "m2"},    {"sqm", "m2"},       {"cy", "cy"},
        {"yd3", "cy"},  {"cuyd", "cy"}, {"m3", "m3"},    {"cum", "m3"},   {"ls", "ls"},        {"lumpsum", "ls"},
        {"sy", "sy"},   {"yd2", "sy"},  {"sqyd", "sy"},
    };
    return same.value(u, u);
}

bool unitsDiffer(const QString &a, const QString &b) {
    return !a.trimmed().isEmpty() && !b.trimmed().isEmpty() && normalUnit(a) != normalUnit(b);
}

CostParts &CostParts::operator+=(const CostParts &other) {
    material += other.material;
    labor += other.labor;
    equipment += other.equipment;
    waste += other.waste;
    return *this;
}

Costing costEstimate(const Estimate &estimate) {
    Costing costing;
    QMap<QString, CostParts> divisions;
    const PriceBook &prices = estimate.prices;
    for (const auto &line : estimate.lines) {
        LineCost lc;
        lc.lineId = line.id;
        QList<QPair<const PriceItem *, double>> parts;
        const QString kind = sourceKind(line.source), id = sourceId(line.source);
        if (kind == "item") {
            if (const PriceItem *i = prices.item(id))
                parts.append({i, 1.0});
        } else if (kind == "assembly") {
            if (const Assembly *a = prices.assembly(id))
                for (const auto &c : a->components)
                    if (const PriceItem *i = prices.item(c.itemId))
                        parts.append({i, c.factor});
        }
        lc.priced = prices.hasSource(line.source);
        if (lc.priced && unitsDiffer(line.unit, prices.sourceUnit(line.source)))
            lc.unitMismatch = prices.sourceUnit(line.source);
        for (const auto &[item, factor] : parts) {
            const double base = line.quantity * factor;
            const double waste = line.waste >= 0 ? line.waste : item->waste;
            CostParts c;
            const Cents bare = std::llround(base * double(item->material));
            c.material = std::llround(base * (1 + waste / 100) * double(item->material));
            c.waste = c.material - bare;
            c.labor = std::llround(base * double(item->labor));
            c.equipment = std::llround(base * double(item->equipment));
            lc.cost += c;
            divisions[item->division()] += c;
        }
        if (!lc.priced)
            costing.unpriced++;
        costing.direct += lc.cost;
        costing.lines.append(lc);
    }
    // Numbered divisions in order; costs with no division last.
    for (auto it = divisions.cbegin(); it != divisions.cend(); ++it)
        if (!it.key().isEmpty())
            costing.divisions.append({it.key(), it.value()});
    if (divisions.contains(QString()))
        costing.divisions.append({QString(), divisions.value(QString())});

    const Cents direct = costing.direct.total();
    costing.overhead = std::llround(double(direct) * estimate.overhead / 100);
    costing.profit = std::llround(double(direct + costing.overhead) * estimate.profit / 100);
    costing.marked = direct + costing.overhead + costing.profit;
    for (const auto &a : estimate.allowances)
        costing.allowances += a.amount;
    costing.total = costing.marked + costing.allowances;
    for (const auto &a : estimate.alternates)
        if (a.accepted)
            costing.accepted += a.amount;
    costing.contract = costing.total + costing.accepted;
    return costing;
}

QString exportFingerprint(const Estimate &estimate, const Costing &costing) {
    const EstimateInfo &info = estimate.info;
    QJsonArray divisions, sov, allowances, alternates;
    for (const auto &d : costing.divisions)
        divisions.append(QJsonArray{d.division, double(d.cost.total())});
    for (const auto &line : scheduleOfValues(estimate, costing))
        sov.append(QJsonArray{line.code, line.description, double(line.amount)});
    for (const auto &a : estimate.allowances)
        allowances.append(QJsonArray{a.description, a.division, double(a.amount)});
    for (const auto &a : estimate.alternates)
        alternates.append(QJsonArray{a.description, double(a.amount), a.accepted});
    const QJsonObject object{{"name", info.name},
                             {"location", info.location},
                             {"client", info.client},
                             {"contractor", info.contractor},
                             {"estimator", info.estimator},
                             {"bidDate", info.bidDate.isValid() ? info.bidDate.toString(Qt::ISODate) : QString()},
                             {"currency", info.currency},
                             {"notes", info.notes},
                             {"overhead", estimate.overhead},
                             {"profit", estimate.profit},
                             {"showMarkups", estimate.showMarkups},
                             {"total", double(costing.total)},
                             {"contract", double(costing.contract)},
                             {"unpriced", costing.unpriced},
                             {"divisions", divisions},
                             {"schedule", sov},
                             {"allowances", allowances},
                             {"alternates", alternates}};
    return QString::fromLatin1(
        QCryptographicHash::hash(QJsonDocument(object).toJson(QJsonDocument::Compact), QCryptographicHash::Sha256).toHex());
}

QString allowanceCode(const Estimate &estimate, int id) {
    for (int i = 0; i < estimate.allowances.size(); ++i)
        if (estimate.allowances[i].id == id)
            return "AL" + QString::number(i + 1);
    return {};
}

QString alternateCode(const Estimate &estimate, int id) {
    for (int i = 0; i < estimate.alternates.size(); ++i)
        if (estimate.alternates[i].id == id)
            return "ALT" + QString::number(i + 1);
    return {};
}

QList<SovLine> scheduleOfValues(const Estimate &estimate, const Costing &costing) {
    QList<SovLine> lines = divisionValues(costing);
    for (const auto &a : estimate.allowances)
        lines.append({allowanceCode(estimate, a.id),
                      tr("Allowance: %1").arg(a.description.isEmpty() ? tr("untitled") : a.description), a.amount});
    for (const auto &a : estimate.alternates)
        if (a.accepted)
            lines.append({alternateCode(estimate, a.id),
                          tr("Alternate %1: %2")
                              .arg(alternateCode(estimate, a.id).mid(3), a.description.isEmpty() ? tr("untitled") : a.description),
                          a.amount});
    return lines;
}

QList<SovLine> divisionValues(const Costing &costing) {
    QList<SovLine> lines;
    const Cents direct = costing.direct.total();
    if (direct <= 0)
        return lines;
    // Each division gets its share of the bid rounded down, and the cents
    // left over go to the largest remainders, so the sum is the bid.
    QList<long double> remainders;
    Cents assigned = 0;
    for (const auto &d : costing.divisions) {
        const long double exact = (long double)costing.marked * d.cost.total() / direct;
        const Cents whole = Cents(std::floor(exact));
        lines.append({d.division, divisionTitle(d.division), whole});
        remainders.append(exact - whole);
        assigned += whole;
    }
    QList<int> order(lines.size());
    std::iota(order.begin(), order.end(), 0);
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return remainders[a] > remainders[b]; });
    for (int i = 0; assigned < costing.marked && !order.isEmpty(); ++i, ++assigned)
        lines[order[i % order.size()]].amount++;
    return lines;
}

QString scheduleOfValuesCsv(const QList<SovLine> &lines) {
    QStringList out{"Code,Description,Quantity,Unit,Unit price,Amount"};
    for (const auto &l : lines) {
        const QString amount = QString::number(double(l.amount) / 100, 'f', 2);
        out << QStringList{csvField(l.code), csvField(l.description), "1", "ls", amount, amount}.join(',');
    }
    return out.join("\r\n") + "\r\n";
}

bool readJsonFile(const QString &path, QJsonObject *object, QString *error) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        *error = tr("Could not read %1: %2").arg(path, file.errorString());
        return false;
    }
    QJsonParseError parse;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parse);
    if (parse.error != QJsonParseError::NoError || !doc.isObject()) {
        *error = tr("%1 is not a file Mortar can read: %2").arg(path, parse.errorString());
        return false;
    }
    *object = doc.object();
    return true;
}

bool writeTextFile(const QString &path, const QByteArray &contents, QString *error) {
    QSaveFile file(path);
    // A directory that cannot hold a temp file must fail the save, not
    // truncate the estimate and rewrite it in place.
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly) || file.write(contents) != contents.size() || !file.commit()) {
        if (error)
            *error = tr("Could not write %1: %2").arg(path, file.errorString());
        return false;
    }
    return true;
}

bool writeJsonFile(const QString &path, const QJsonObject &object, QString *error) {
    return writeTextFile(path, QJsonDocument(object).toJson(QJsonDocument::Indented), error);
}

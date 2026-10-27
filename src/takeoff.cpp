#include "takeoff.h"

#include "csv.h"

#include <QCoreApplication>
#include <QFile>
#include <QHash>
#include <QSet>
#include <cmath>

namespace {
QString tr(const char *text) { return QCoreApplication::translate("Import", text); }

enum Field { Name, Sheet, Quantity, Unit, Code, Material, Labor, Equipment, Waste };

using Columns = QHash<Field, int>;

Columns findColumns(const QStringList &headings, const QHash<QString, Field> &known) {
    Columns found;
    for (int c = 0; c < headings.size(); ++c) {
        const QString key = normalizeHeading(headings[c]);
        if (known.contains(key) && !found.contains(known.value(key)))
            found.insert(known.value(key), c);
    }
    return found;
}

// The heading row is the first that has every required column; anything
// above it (a title, a comment) is skipped. Returns the row after it.
int headingRow(const QList<CsvRecord> &records, const QHash<QString, Field> &known, const QList<Field> &required,
               Columns *columns) {
    for (int r = 0; r < records.size(); ++r) {
        const Columns found = findColumns(records[r].fields, known);
        bool all = true;
        for (const Field f : required)
            all = all && found.contains(f);
        if (all) {
            *columns = found;
            return r + 1;
        }
    }
    return -1;
}

const QHash<QString, Field> &takeoffHeadings() {
    static const QHash<QString, Field> map = [] {
        QHash<QString, Field> m;
        for (const char *h : {"item", "name", "description", "element", "condition", "assembly", "itemname"})
            m.insert(h, Name);
        for (const char *h : {"sheet", "page", "drawing", "sheetname"})
            m.insert(h, Sheet);
        for (const char *h : {"quantity", "qty", "totalquantity", "totalqty", "takeoff", "measured"})
            m.insert(h, Quantity);
        for (const char *h : {"unit", "units", "uom", "unitofmeasure"})
            m.insert(h, Unit);
        return m;
    }();
    return map;
}

const QHash<QString, Field> &priceHeadings() {
    static const QHash<QString, Field> map = [] {
        QHash<QString, Field> m;
        for (const char *h : {"code", "costcode", "csi", "csicode", "masterformat", "itemno", "number", "no"})
            m.insert(h, Code);
        for (const char *h : {"description", "name", "item", "itemdescription"})
            m.insert(h, Name);
        for (const char *h : {"unit", "units", "uom", "unitofmeasure"})
            m.insert(h, Unit);
        for (const char *h : {"material", "materialcost", "materialunitcost", "mat", "materials", "materialprice"})
            m.insert(h, Material);
        for (const char *h : {"labor", "labour", "laborcost", "labourcost", "laborunitcost", "installation", "install"})
            m.insert(h, Labor);
        for (const char *h : {"equipment", "equipmentcost", "equip", "eqpt", "plant"})
            m.insert(h, Equipment);
        for (const char *h : {"waste", "wastepercent", "waste%", "wastefactor", "overage"})
            m.insert(h, Waste);
        return m;
    }();
    return map;
}

bool isTotalLabel(const QString &text) {
    const QString label = text.simplified().toLower();
    return label == "total" || label == "totals" || label == "grand total" || label == "subtotal";
}
}

Takeoff parseTakeoff(const QByteArray &csv) {
    Takeoff takeoff;
    const QList<CsvRecord> records = parseCsv(QString::fromUtf8(csv));
    Columns columns;
    int first = headingRow(records, takeoffHeadings(), {Name, Quantity}, &columns);
    // Plumb writes its headings in the desktop's language. Its six columns
    // in their order read the same in any language.
    if (first < 0 && !records.isEmpty() && records.first().fields.size() == 6) {
        columns = {{Name, 0}, {Sheet, 2}, {Quantity, 4}, {Unit, 5}};
        first = 1;
    }
    if (first < 0) {
        takeoff.error = tr("No heading row found. A takeoff needs an Item (or Description) column and a Quantity "
                           "column, as Plumb exports it.");
        return takeoff;
    }
    auto cell = [&](const CsvRecord &record, Field f) {
        return columns.contains(f) ? record.fields.value(columns.value(f)).trimmed() : QString();
    };
    QStringList numbers;
    for (int r = first; r < records.size(); ++r)
        numbers << cell(records[r], Quantity);
    const Decimals decimals = detectDecimals(numbers);
    const bool bySheet = columns.contains(Sheet);

    QHash<QString, int> index;
    for (int r = first; r < records.size(); ++r) {
        const CsvRecord &record = records[r];
        const QString name = cell(record, Name).simplified();
        if (record.fields.join("").trimmed().isEmpty() || name.startsWith('#') || isTotalLabel(name))
            continue;
        if (name.isEmpty()) {
            takeoff.warnings << tr("Line %1 has no item name.").arg(record.line);
            continue;
        }
        const QString text = cell(record, Quantity);
        double quantity = 0;
        const bool measured = !text.isEmpty() && parseNumber(text, &quantity, decimals);
        if (!text.isEmpty() && !measured) {
            takeoff.warnings << tr("Line %1: “%2” is not a quantity.").arg(record.line).arg(text);
            continue;
        }
        const QString unit = cell(record, Unit);
        const QString key = bySheet ? takeoffKey(name) : takeoffKey(name) + "|" + normalUnit(unit);
        if (!index.contains(key)) {
            index.insert(key, takeoff.rows.size());
            takeoff.rows.append({name, 0, {}, record.line, false});
        }
        TakeoffQuantity &row = takeoff.rows[index.value(key)];
        // A sheet with no scale has no quantity, and Plumb names that in the
        // unit column instead.
        if (!measured) {
            row.unscaled = true;
            continue;
        }
        if (bySheet) {
            // Rows come per sheet and then the total, so the latest row read
            // for an item is the one that counts.
            row.quantity = quantity;
            row.unit = unit;
        } else {
            row.quantity += quantity;
            row.unit = unit;
        }
    }
    for (const auto &row : takeoff.rows)
        if (row.unscaled)
            takeoff.warnings << tr("%1 was measured on a sheet with no scale in Plumb; that sheet is not in its "
                                   "quantity.").arg(row.name);
    if (takeoff.rows.isEmpty())
        takeoff.error = tr("The file has headings but no items.");
    return takeoff;
}

Takeoff readTakeoff(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        Takeoff takeoff;
        takeoff.error = tr("Could not read %1: %2").arg(path, file.errorString());
        return takeoff;
    }
    return parseTakeoff(file.readAll());
}

ImportPlan planImport(const Estimate &estimate, const PriceBook &book, const Takeoff &takeoff) {
    ImportPlan plan;
    QHash<QString, const EstimateLine *> existing;
    for (const auto &line : estimate.lines)
        if (line.fromTakeoff)
            existing.insert(takeoffKey(line.description) + "|" + normalUnit(line.unit), &line);

    QSet<int> seen;
    for (const auto &row : takeoff.rows) {
        ImportRow change;
        change.row = row;
        const EstimateLine *match = existing.value(takeoffKey(row.name) + "|" + normalUnit(row.unit));
        if (match) {
            seen.insert(match->id);
            change.lineId = match->id;
            change.previous = match->quantity;
            change.source = match->source;
            change.action = std::fabs(match->quantity - row.quantity) < 1e-9 ? ImportRow::Same : ImportRow::Update;
            change.sourceName = estimate.prices.sourceName(match->source);
        } else {
            change.action = ImportRow::Add;
            const QString remembered = book.takeoffNames.value(takeoffKey(row.name));
            if (book.hasSource(remembered))
                change.source = remembered;
            else if (const Assembly *a = book.findAssembly(row.name))
                change.source = "assembly:" + a->id;
            else if (const PriceItem *i = book.findItem(row.name))
                change.source = "item:" + i->id;
            change.sourceName = book.sourceName(change.source);
        }
        switch (change.action) {
        case ImportRow::Add: plan.additions++; break;
        case ImportRow::Update: plan.updates++; break;
        case ImportRow::Same: plan.unchanged++; break;
        }
        if (!change.source.isEmpty())
            plan.priced++;
        plan.rows << change;
    }
    for (const auto &line : estimate.lines)
        if (line.fromTakeoff && !seen.contains(line.id))
            plan.missing << line.description;
    return plan;
}

void applyImport(Estimate &estimate, const PriceBook &book, const ImportPlan &plan) {
    for (const auto &change : plan.rows) {
        if (change.action == ImportRow::Update) {
            if (EstimateLine *line = estimate.line(change.lineId))
                line->quantity = change.row.quantity;
        } else if (change.action == ImportRow::Add) {
            EstimateLine line;
            line.id = estimate.nextId++;
            line.description = change.row.name;
            line.quantity = change.row.quantity;
            line.unit = change.row.unit;
            line.source = change.source;
            line.fromTakeoff = true;
            estimate.lines.append(line);
            if (!line.source.isEmpty())
                snapshotSource(estimate, book, line.source);
        }
    }
}

PriceListImport importPriceList(PriceBook &book, const QByteArray &csv) {
    PriceListImport result;
    const QList<CsvRecord> records = parseCsv(QString::fromUtf8(csv));
    Columns columns;
    const int first = headingRow(records, priceHeadings(), {Name}, &columns);
    if (first < 0 || !(columns.contains(Material) || columns.contains(Labor) || columns.contains(Equipment))) {
        result.error = tr("No heading row found. A price list needs a Description column and at least one of "
                          "Material, Labor, and Equipment.");
        return result;
    }
    auto cell = [&](const CsvRecord &record, Field f) {
        return columns.contains(f) ? record.fields.value(columns.value(f)).trimmed() : QString();
    };
    QStringList numbers;
    for (int r = first; r < records.size(); ++r)
        for (const Field f : {Material, Labor, Equipment, Waste})
            numbers << cell(records[r], f);
    const Decimals decimals = detectDecimals(numbers);

    for (int r = first; r < records.size(); ++r) {
        const CsvRecord &record = records[r];
        const QString description = cell(record, Name).simplified(), code = cell(record, Code).simplified();
        if (record.fields.join("").trimmed().isEmpty() || description.startsWith('#'))
            continue;
        if (description.isEmpty()) {
            result.warnings << tr("Line %1 has no description.").arg(record.line);
            continue;
        }
        PriceItem parsed;
        bool ok = true;
        auto money = [&](Field f, Cents *into) {
            const QString text = cell(record, f);
            double value = 0;
            if (text.isEmpty())
                return;
            if (!parseNumber(text, &value, decimals) || value < 0) {
                result.warnings << tr("Line %1: “%2” is not a cost.").arg(record.line).arg(text);
                ok = false;
                return;
            }
            *into = std::llround(value * 100);
        };
        money(Material, &parsed.material);
        money(Labor, &parsed.labor);
        money(Equipment, &parsed.equipment);
        if (!cell(record, Waste).isEmpty() && !parseNumber(cell(record, Waste), &parsed.waste, decimals)) {
            result.warnings << tr("Line %1: “%2” is not a waste percent.").arg(record.line).arg(cell(record, Waste));
            ok = false;
        }
        if (!ok)
            continue;

        PriceItem *item = nullptr;
        for (auto &i : book.items)
            if (!code.isEmpty() && i.code.simplified().compare(code, Qt::CaseInsensitive) == 0 &&
                i.description.simplified().compare(description, Qt::CaseInsensitive) == 0)
                item = &i;
        if (!item)
            for (auto &i : book.items)
                if (i.description.simplified().compare(description, Qt::CaseInsensitive) == 0 &&
                    (code.isEmpty() || i.code.isEmpty()))
                    item = &i;
        if (!item) {
            book.items.append(PriceItem{});
            item = &book.items.last();
            item->id = newId();
            result.added++;
        } else {
            result.updated++;
        }
        item->description = description;
        if (!code.isEmpty())
            item->code = code;
        if (columns.contains(Unit))
            item->unit = cell(record, Unit);
        if (columns.contains(Material))
            item->material = parsed.material;
        if (columns.contains(Labor))
            item->labor = parsed.labor;
        if (columns.contains(Equipment))
            item->equipment = parsed.equipment;
        if (columns.contains(Waste))
            item->waste = parsed.waste;
    }
    if (result.added + result.updated == 0 && result.error.isEmpty())
        result.error = tr("The file has headings but no items.");
    return result;
}

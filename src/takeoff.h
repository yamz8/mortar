#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

#include "estimate.h"

// One item of a takeoff with its quantity across every sheet.
struct TakeoffQuantity {
    QString name;
    double quantity = 0;
    QString unit;
    int sourceLine = 0;
    // Some sheet measured the item without a scale, so Plumb left that
    // sheet's quantity out of the total.
    bool unscaled = false;
};

struct Takeoff {
    QList<TakeoffQuantity> rows;
    // Rows that could not be read, said in words.
    QStringList warnings;
    QString error;
};

// Reads a CSV exported from Plumb: one row per item and sheet, then the
// item's total, with the columns Item, Kind, Sheet, Measurements, Quantity,
// Unit. A row whose sheet is Plumb's "All sheets" (in any language Plumb
// writes it) is that item's total and is taken as it is; other sheet rows
// are added up, so a spreadsheet that lists each sheet and has no total is
// not reduced to its last page. Files without a Sheet column add up per
// item and unit, so a tidied spreadsheet with Description, Quantity, and
// Unit reads too.
Takeoff parseTakeoff(const QByteArray &csv);
Takeoff readTakeoff(const QString &path);

// What importing a takeoff would do to each line, worked out before anything
// changes so the person can look first.
struct ImportRow {
    enum Action { Add, Update, Same };
    Action action = Add;
    TakeoffQuantity row;
    int lineId = 0;
    double previous = 0;
    // The price entry a new line is priced as: the one this takeoff name was
    // priced as before, or an assembly or item of the same name.
    QString source;
    QString sourceName;
};

struct ImportPlan {
    QList<ImportRow> rows;
    int additions = 0;
    int updates = 0;
    int unchanged = 0;
    int priced = 0;
    // Takeoff lines already in the estimate that this file doesn't have.
    // They are kept, and named so nothing disappears silently.
    QStringList missing;
};

ImportPlan planImport(const Estimate &estimate, const PriceBook &book, const Takeoff &takeoff);
void applyImport(Estimate &estimate, const PriceBook &book, const ImportPlan &plan);

// A price list from a spreadsheet: Code, Description, Unit, Material, Labor,
// Equipment, and Waste columns, by their headings. Items are matched by code,
// then description, and updated; the rest are added.
struct PriceListImport {
    int added = 0;
    int updated = 0;
    // Items this file added or changed, so an open estimate can take those
    // prices without also taking every other stale price in the book.
    QStringList changedIds;
    QStringList warnings;
    QString error;
};

PriceListImport importPriceList(PriceBook &book, const QByteArray &csv);

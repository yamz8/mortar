#pragma once

#include <QDate>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QString>

// Money is kept in whole cents, so totals add up to the cent everywhere.
using Cents = qint64;

// One priced thing in the price book, costed per unit. Waste is a percent
// added to the material quantity only: offcuts and breakage cost material,
// not extra labor.
struct PriceItem {
    QString id;
    // MasterFormat number, like "09 21 16"; its first two digits are the
    // CSI division the cost falls under.
    QString code;
    QString description;
    QString unit;
    Cents material = 0;
    Cents labor = 0;
    Cents equipment = 0;
    double waste = 0;

    Cents unitCost() const { return material + labor + equipment; }
    QString division() const;
    QJsonObject toJson() const;
    static PriceItem fromJson(const QJsonObject &object);
    bool operator==(const PriceItem &other) const { return toJson() == other.toJson(); }
};

// So much of an item per unit of the assembly: 2.1 SF of drywall per LF of
// partition, say.
struct Component {
    QString itemId;
    double factor = 1;
};

// A reusable recipe of items, priced per one of its own unit, so a whole
// wall type or footing is priced from one takeoff quantity.
struct Assembly {
    QString id;
    QString code;
    QString name;
    QString unit;
    QList<Component> components;

    QJsonObject toJson() const;
    static Assembly fromJson(const QJsonObject &object);
};

struct PriceBook {
    QList<PriceItem> items;
    QList<Assembly> assemblies;
    // Takeoff item names (normalized) and the price entry they were last
    // priced as, so the next takeoff with a "Drywall" item prices itself.
    QHash<QString, QString> takeoffNames;

    const PriceItem *item(const QString &id) const;
    PriceItem *item(const QString &id);
    const Assembly *assembly(const QString &id) const;
    Assembly *assembly(const QString &id);
    // By code, then by description, ignoring case.
    const PriceItem *findItem(const QString &codeOrDescription) const;
    // By name, then by code, ignoring case.
    const Assembly *findAssembly(const QString &nameOrCode) const;
    // A source is "item:<id>" or "assembly:<id>".
    bool hasSource(const QString &source) const;
    QString sourceName(const QString &source) const;
    QString sourceUnit(const QString &source) const;
    // The cost of one unit of an assembly, before waste, rounded the same way
    // one unit is costed on a line.
    Cents assemblyUnitCost(const Assembly &assembly) const;

    QJsonObject toJson() const;
    static PriceBook fromJson(const QJsonObject &object);
};

QString newId();
QString takeoffKey(const QString &name);

struct EstimateInfo {
    QString name;
    QString location;
    QString client;
    QString contractor;
    QString estimator;
    QDate bidDate;
    QString currency = "$";
    // Inclusions, exclusions, and terms, printed on the bid as written.
    QString notes;
};

struct EstimateLine {
    int id = 0;
    QString description;
    double quantity = 0;
    QString unit;
    // "item:<id>", "assembly:<id>", or empty while it is not priced.
    QString source;
    // A percent for every item on the line; below zero, each item's own.
    double waste = -1;
    // Lines from a takeoff are matched by description and unit when the
    // takeoff is imported again.
    bool fromTakeoff = false;
};

// A fixed sum carried in the bid for work not yet chosen, like door
// hardware. Overhead and profit aren't added to it, as AIA A201 has it: the
// allowance is the cost, and the contract is adjusted by what it really
// comes to.
struct Allowance {
    int id = 0;
    QString description;
    // The CSI division it belongs to, if any; only for reading.
    QString division;
    Cents amount = 0;
};

// A price to add or take away from the bid (a deduct is below zero) if the
// owner takes it. It is the price to the owner, markups and all. Accepted
// alternates join the contract and the schedule of values; the bid shows
// them all under the base bid either way.
struct Alternate {
    int id = 0;
    QString description;
    Cents amount = 0;
    bool accepted = false;
};

struct Estimate {
    EstimateInfo info;
    double overhead = 10;
    double profit = 10;
    // Whether the bid shows direct cost, overhead, and profit, or only the
    // marked-up amount per division.
    bool showMarkups = false;
    QList<EstimateLine> lines;
    QList<Allowance> allowances;
    QList<Alternate> alternates;
    // The price entries the lines use, as they were when they were priced,
    // so an estimate keeps its prices when the price book changes later.
    PriceBook prices;
    int nextId = 1;
    // The bid total when it was last exported, kept so an older file still
    // knows whether that number has gone out. exportedDigest covers the rest
    // of what a bid and a schedule of values contain (notes, parties,
    // accepted alternates), which the total alone cannot.
    Cents exportedTotal = -1;
    QString exportedDigest;

    EstimateLine *line(int id);
    const EstimateLine *line(int id) const;
    Allowance *allowance(int id);
    Alternate *alternate(int id);
    QJsonObject toJson() const;
    static Estimate fromJson(const QJsonObject &object);
};

// Copies a price entry (and an assembly's items) into the estimate.
void snapshotSource(Estimate &estimate, const PriceBook &book, const QString &source);
// Every source the estimate uses whose copy differs from the price book.
QStringList staleSources(const Estimate &estimate, const PriceBook &book);
// Takes the price book's current prices for every source still in it, and
// drops copies no line uses.
void refreshPrices(Estimate &estimate, const PriceBook &book);
// Drops the copies of price entries no line uses any more.
void pruneUnusedPrices(Estimate &estimate);

// Units compared loosely, as takeoffs and price books write them: ft and LF,
// sq ft and SF, ea and each are the same.
QString normalUnit(const QString &unit);
bool unitsDiffer(const QString &a, const QString &b);

struct CostParts {
    Cents material = 0;
    Cents labor = 0;
    Cents equipment = 0;
    // The material cost of waste, already in material.
    Cents waste = 0;
    Cents total() const { return material + labor + equipment; }
    CostParts &operator+=(const CostParts &other);
};

struct LineCost {
    int lineId = 0;
    CostParts cost;
    bool priced = false;
    // The source's unit, when it isn't the unit the line was measured in.
    QString unitMismatch;
};

struct DivisionCost {
    QString division;
    CostParts cost;
};

struct Costing {
    QList<LineCost> lines;
    QList<DivisionCost> divisions;
    CostParts direct;
    Cents overhead = 0;
    Cents profit = 0;
    // Direct cost, overhead, and profit: what the divisions add up to.
    Cents marked = 0;
    Cents allowances = 0;
    // The base bid: the marked-up work and the allowances.
    Cents total = 0;
    // Accepted alternates, and the contract with them.
    Cents accepted = 0;
    Cents contract = 0;
    int unpriced = 0;
};

// Overhead is a percent of direct cost; profit a percent of direct cost and
// overhead together. Allowances are added after both.
Costing costEstimate(const Estimate &estimate);
// Everything a bid PDF and a schedule of values show, so a change that does
// not move the base total (an accepted alternate, a note, the client) is
// still a change to what went out.
QString exportFingerprint(const Estimate &estimate, const Costing &costing);

struct SovLine {
    QString code;
    QString description;
    Cents amount = 0;
};

// One line per CSI division, with overhead and profit spread over the
// divisions by their share of direct cost, to the cent, so they add up to
// the marked-up work exactly.
QList<SovLine> divisionValues(const Costing &costing);
// The divisions, then each allowance (AL1, AL2, ...) and each accepted
// alternate (ALT1, ...), adding up to the contract.
QList<SovLine> scheduleOfValues(const Estimate &estimate, const Costing &costing);
// "AL2" or "ALT1": the number Spire knows the line by.
QString allowanceCode(const Estimate &estimate, int id);
QString alternateCode(const Estimate &estimate, int id);
// The schedule as the CSV Spire imports: Code, Description, Quantity, Unit,
// Unit price, Amount, each division one lump sum.
QString scheduleOfValuesCsv(const QList<SovLine> &lines);

bool readJsonFile(const QString &path, QJsonObject *object, QString *error);
// Writes beside the target and renames over it, so the file is whole or
// unchanged.
bool writeJsonFile(const QString &path, const QJsonObject &object, QString *error);
bool writeTextFile(const QString &path, const QByteArray &contents, QString *error);

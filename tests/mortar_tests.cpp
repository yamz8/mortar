#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QLocalServer>
#include <QLocalSocket>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "cli.h"
#include "csi.h"
#include "csv.h"
#include "estimate.h"
#include "fakepicker.h"
#include "money.h"
#include "takeoff.h"
#include "theme.h"
#include "translator.h"

namespace {
void write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(contents);
}

QByteArray read(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

PriceItem item(const QString &id, const QString &code, const QString &description, const QString &unit,
               Cents material, Cents labor, Cents equipment, double waste) {
    PriceItem i;
    i.id = id;
    i.code = code;
    i.description = description;
    i.unit = unit;
    i.material = material;
    i.labor = labor;
    i.equipment = equipment;
    i.waste = waste;
    return i;
}

// Drywall and studs make a partition; a slab is priced on its own.
PriceBook sampleBook() {
    PriceBook book;
    book.items << item("board", "09 21 16", "Gypsum board 5/8", "SF", 62, 95, 0, 10)
               << item("stud", "09 22 16", "Metal stud 3-5/8", "LF", 85, 60, 0, 5)
               << item("slab", "03 30 00", "Slab on grade 5\"", "SF", 450, 300, 50, 0);
    Assembly partition;
    partition.id = "partition";
    partition.code = "09 21 16";
    partition.name = "Interior partition";
    partition.unit = "LF";
    partition.components = {{"board", 18}, {"stud", 3}};
    book.assemblies << partition;
    return book;
}

Estimate sampleEstimate(const PriceBook &book) {
    Estimate e;
    e.overhead = 10;
    e.profit = 8;
    auto add = [&](const QString &description, double quantity, const QString &unit, const QString &source) {
        EstimateLine line;
        line.id = e.nextId++;
        line.description = description;
        line.quantity = quantity;
        line.unit = unit;
        line.source = source;
        e.lines << line;
        if (!source.isEmpty())
            snapshotSource(e, book, source);
    };
    add("Partitions", 100, "LF", "assembly:partition");
    add("Slab", 1000, "SF", "item:slab");
    add("Doors", 5, "EA", "");
    return e;
}

const QByteArray PlumbCsv = "Item,Kind,Sheet,Measurements,Quantity,Unit\r\n"
                            "Interior partition,Length,A-101,12,84.50,ft\r\n"
                            "Interior partition,Length,A-102,3,,No scale\r\n"
                            "Interior partition,Length,All sheets,15,84.50,ft\r\n"
                            "Doors,Count,A-101,5,5,ea\r\n"
                            "Doors,Count,All sheets,5,5,ea\r\n"
                            "\"Slab, ground floor\",Area,A-101,1,1250.00,sq ft\r\n"
                            "\"Slab, ground floor\",Area,All sheets,1,1250.00,sq ft\r\n";
}

class MortarTests : public QObject {
    Q_OBJECT

private slots:
    void init() { QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates)); }

    void divisionsComeFromTheCode()
    {
        QCOMPARE(item("", "09 21 16", "", "", 0, 0, 0, 0).division(), QString("09"));
        QCOMPARE(item("", "092116", "", "", 0, 0, 0, 0).division(), QString("09"));
        QCOMPARE(item("", "03-300", "", "", 0, 0, 0, 0).division(), QString("03"));
        QCOMPARE(item("", "3", "", "", 0, 0, 0, 0).division(), QString("03"));
        QCOMPARE(item("", "", "", "", 0, 0, 0, 0).division(), QString());
        QCOMPARE(divisionName("09"), QString("Finishes"));
        QCOMPARE(divisionTitle("26"), QString("26 Electrical"));
        QCOMPARE(divisionName("19"), QString("Division 19"));
        QCOMPARE(divisionName(""), QString("Unassigned"));
    }

    void unitsCompareLoosely()
    {
        QVERIFY(!unitsDiffer("ft", "LF"));
        QVERIFY(!unitsDiffer("sq ft", "SF"));
        QVERIFY(!unitsDiffer("ea", "Each"));
        QVERIFY(!unitsDiffer("m²", "m2"));
        QVERIFY(!unitsDiffer("", "SF"));
        QVERIFY(unitsDiffer("SF", "LF"));
    }

    void numbersReadAsWritten()
    {
        double v = 0;
        QVERIFY(parseNumber("1,234.50", &v));
        QCOMPARE(v, 1234.5);
        QVERIFY(parseNumber("1.234,50", &v));
        QCOMPARE(v, 1234.5);
        QVERIFY(parseNumber("$ 12", &v));
        QCOMPARE(v, 12.0);
        QVERIFY(parseNumber("(250)", &v));
        QCOMPARE(v, -250.0);
        QVERIFY(!parseNumber("abc", &v));
        QCOMPARE(formatQuantity(84.5), QString("84.5"));
        QCOMPARE(formatQuantity(1250), QString("1,250"));
        QCOMPARE(formatPercent(12.5), QString("12.5%"));
    }

    void costsAddWasteToMaterialOnly()
    {
        const PriceBook book = sampleBook();
        const Costing c = costEstimate(sampleEstimate(book));
        // Partitions, 100 LF: 1,800 SF of board with 10% waste and 300 LF of
        // stud with 5%; labor on the measured quantity only.
        const LineCost &partitions = c.lines[0];
        QVERIFY(partitions.priced);
        QCOMPARE(partitions.cost.material, Cents(122760 + 26775));
        QCOMPARE(partitions.cost.waste, Cents(11160 + 1275));
        QCOMPARE(partitions.cost.labor, Cents(171000 + 18000));
        QCOMPARE(partitions.cost.total(), Cents(338535));
        QCOMPARE(c.lines[1].cost.total(), Cents(800000));
        QVERIFY(!c.lines[2].priced);
        QCOMPARE(c.unpriced, 1);

        QCOMPARE(c.divisions.size(), 2);
        QCOMPARE(c.divisions[0].division, QString("03"));
        QCOMPARE(c.divisions[0].cost.total(), Cents(800000));
        QCOMPARE(c.divisions[1].division, QString("09"));
        QCOMPARE(c.divisions[1].cost.total(), Cents(338535));

        // Overhead on direct cost, profit on direct cost and overhead.
        QCOMPARE(c.direct.total(), Cents(1138535));
        QCOMPARE(c.overhead, Cents(113854));
        QCOMPARE(c.profit, Cents(100191));
        QCOMPARE(c.total, Cents(1352580));
    }

    void lineWasteOverridesEachItems()
    {
        const PriceBook book = sampleBook();
        Estimate e = sampleEstimate(book);
        e.lines[0].waste = 0;
        const Costing c = costEstimate(e);
        QCOMPARE(c.lines[0].cost.waste, Cents(0));
        QCOMPARE(c.lines[0].cost.material, Cents(111600 + 25500));
    }

    void scheduleOfValuesAddsUpToTheBid()
    {
        const PriceBook book = sampleBook();
        const Costing c = costEstimate(sampleEstimate(book));
        const QList<SovLine> sov = divisionValues(c);
        QCOMPARE(sov.size(), 2);
        QCOMPARE(sov[0].code, QString("03"));
        QCOMPARE(sov[0].description, QString("03 Concrete"));
        QCOMPARE(sov[0].amount, Cents(950400));
        QCOMPARE(sov[1].amount, Cents(402180));
        QCOMPARE(sov[0].amount + sov[1].amount, c.total);

        const QString csv = scheduleOfValuesCsv(sov);
        QVERIFY(csv.startsWith("Code,Description,Quantity,Unit,Unit price,Amount\r\n"));
        QVERIFY(csv.contains("03,03 Concrete,1,ls,9504.00,9504.00\r\n"));
    }

    void scheduleOfValuesSpreadsTheCentsLeftOver()
    {
        // Three equal divisions and a total that doesn't split evenly.
        Costing c;
        for (const char *d : {"03", "05", "09"}) {
            DivisionCost division;
            division.division = d;
            division.cost.material = 100;
            c.divisions << division;
            c.direct.material += 100;
        }
        c.marked = 1000;
        const QList<SovLine> sov = divisionValues(c);
        Cents sum = 0;
        for (const auto &l : sov) {
            QVERIFY(l.amount == 333 || l.amount == 334);
            sum += l.amount;
        }
        QCOMPARE(sum, Cents(1000));
    }

    void allowancesAndAlternatesJoinTheBidAndTheSchedule()
    {
        const PriceBook book = sampleBook();
        Estimate e = sampleEstimate(book);
        e.allowances << Allowance{10, "Door hardware", "08", 500000} << Allowance{11, "Signage", {}, 120000};
        e.alternates << Alternate{12, "Solid-core doors", 240000, false} << Alternate{13, "Omit ceiling", -85000, true};
        e.nextId = 14;
        const Costing c = costEstimate(e);
        // No overhead or profit on allowances; alternates only once accepted.
        QCOMPARE(c.marked, Cents(1352580));
        QCOMPARE(c.allowances, Cents(620000));
        QCOMPARE(c.total, Cents(1972580));
        QCOMPARE(c.accepted, Cents(-85000));
        QCOMPARE(c.contract, Cents(1887580));

        const QList<SovLine> sov = scheduleOfValues(e, c);
        QCOMPARE(sov.size(), 5);
        QCOMPARE(sov[2].code, QString("AL1"));
        QCOMPARE(sov[2].description, QString("Allowance: Door hardware"));
        QCOMPARE(sov[3].code, QString("AL2"));
        QCOMPARE(sov[4].code, QString("ALT2"));
        QCOMPARE(sov[4].description, QString("Alternate 2: Omit ceiling"));
        QCOMPARE(sov[4].amount, Cents(-85000));
        Cents sum = 0;
        for (const auto &l : sov)
            sum += l.amount;
        QCOMPARE(sum, c.contract);

        const Estimate back = Estimate::fromJson(e.toJson());
        QCOMPARE(back.toJson(), e.toJson());
        QCOMPARE(back.nextId, 14);
    }

    void estimateRoundTripsThroughJson()
    {
        const PriceBook book = sampleBook();
        Estimate e = sampleEstimate(book);
        e.info.name = "Harbor Street";
        e.info.bidDate = QDate(2026, 11, 2);
        e.info.notes = "Excludes permits.\nValid 30 days.";
        e.showMarkups = true;
        e.lines[1].waste = 3;
        const Estimate back = Estimate::fromJson(e.toJson());
        QCOMPARE(back.toJson(), e.toJson());
        QCOMPARE(costEstimate(back).total, costEstimate(e).total);
        QCOMPARE(back.nextId, 4);
    }

    void snapshotsKeepOldPricesUntilRefreshed()
    {
        PriceBook book = sampleBook();
        Estimate e = sampleEstimate(book);
        const Cents before = costEstimate(e).total;
        book.item("stud")->labor = 90;
        QCOMPARE(costEstimate(e).total, before);
        QCOMPARE(staleSources(e, book), QStringList{"assembly:partition"});
        refreshPrices(e, book);
        QVERIFY(costEstimate(e).total > before);
        QVERIFY(staleSources(e, book).isEmpty());
        // Copies no line uses are dropped.
        e.lines.removeAt(1);
        pruneUnusedPrices(e);
        QVERIFY(!e.prices.item("slab"));
        QVERIFY(e.prices.item("board"));
    }

    void plumbTakeoffUsesEachItemsTotal()
    {
        const Takeoff t = parseTakeoff(PlumbCsv);
        QVERIFY2(t.error.isEmpty(), qPrintable(t.error));
        QCOMPARE(t.rows.size(), 3);
        QCOMPARE(t.rows[0].name, QString("Interior partition"));
        QCOMPARE(t.rows[0].quantity, 84.5);
        QCOMPARE(t.rows[0].unit, QString("ft"));
        QVERIFY(t.rows[0].unscaled);
        QCOMPARE(t.rows[1].quantity, 5.0);
        QCOMPARE(t.rows[2].name, QString("Slab, ground floor"));
        QCOMPARE(t.rows[2].quantity, 1250.0);
        QCOMPARE(t.rows[2].unit, QString("sq ft"));
        QCOMPARE(t.warnings.size(), 1);
    }

    void plumbTakeoffReadsInAnyLanguage()
    {
        const Takeoff t = parseTakeoff("Post,Type,Ark,Målinger,Mængde,Enhed\n"
                                       "Gulv,Areal,A-101,2,40.00,m2\n"
                                       "Gulv,Areal,Alle ark,2,40.00,m2\n");
        QVERIFY2(t.error.isEmpty(), qPrintable(t.error));
        QCOMPARE(t.rows.size(), 1);
        QCOMPARE(t.rows[0].name, QString("Gulv"));
        QCOMPARE(t.rows[0].quantity, 40.0);
    }

    void tidiedTakeoffsAddUpTheirRows()
    {
        const Takeoff t = parseTakeoff("Takeoff for Harbor Street\nDescription;Qty;UoM\nCarpet;100;SF\nCarpet;50,5;SF\nTotal;150,5;\n");
        QVERIFY2(t.error.isEmpty(), qPrintable(t.error));
        QCOMPARE(t.rows.size(), 1);
        QCOMPARE(t.rows[0].quantity, 150.5);
        QVERIFY(!parseTakeoff("just,some,words\n").error.isEmpty());
    }

    void importingMatchesAndPrices()
    {
        PriceBook book = sampleBook();
        book.takeoffNames.insert(takeoffKey("Slab, ground floor"), "item:slab");
        Estimate e;
        ImportPlan plan = planImport(e, book, parseTakeoff(PlumbCsv));
        QCOMPARE(plan.additions, 3);
        // The partition by its assembly's name, the slab by what it was
        // priced as last time; doors aren't in the book.
        QCOMPARE(plan.priced, 2);
        applyImport(e, book, plan);
        QCOMPARE(e.lines.size(), 3);
        QCOMPARE(e.lines[0].source, QString("assembly:partition"));
        QCOMPARE(e.lines[2].source, QString("item:slab"));
        QVERIFY(e.lines[1].source.isEmpty());
        QVERIFY(e.prices.assembly("partition"));

        // The takeoff again, with more partition and no doors.
        e.lines[1].source = "item:board";
        QByteArray revised = PlumbCsv;
        revised.replace("84.50", "90.25");
        revised.replace("Doors,Count,A-101,5,5,ea\r\nDoors,Count,All sheets,5,5,ea\r\n", "");
        plan = planImport(e, book, parseTakeoff(revised));
        QCOMPARE(plan.additions, 0);
        QCOMPARE(plan.updates, 1);
        QCOMPARE(plan.unchanged, 1);
        QCOMPARE(plan.missing, QStringList{"Doors"});
        applyImport(e, book, plan);
        QCOMPARE(e.lines.size(), 3);
        QCOMPARE(e.lines[0].quantity, 90.25);
        QCOMPARE(e.lines[0].source, QString("assembly:partition"));
        QCOMPARE(e.lines[1].source, QString("item:board"));
    }

    void priceListsAddAndUpdateItems()
    {
        PriceBook book = sampleBook();
        const PriceListImport result = importPriceList(
            book, "Code,Description,Unit,Material,Labor,Equipment,Waste %\n"
                  "09 21 16,Gypsum board 5/8,SF,0.70,1.00,,12\n"
                  "08 14 16,\"Door, flush wood\",EA,\"$1,250.00\",180,0,0\n"
                  "08 11 13,Hollow metal frame,EA,abc,1,1,0\n");
        QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
        QCOMPARE(result.updated, 1);
        QCOMPARE(result.added, 1);
        QCOMPARE(result.warnings.size(), 1);
        QCOMPARE(book.item("board")->material, Cents(70));
        QCOMPARE(book.item("board")->waste, 12.0);
        QCOMPARE(book.items.size(), 4);
        const PriceItem *door = book.findItem("Door, flush wood");
        QVERIFY(door);
        QCOMPARE(door->material, Cents(125000));
        QCOMPARE(door->division(), QString("08"));
    }

    void priceListsMatchByCodeAndKeepBlankCells()
    {
        PriceBook book = sampleBook();
        const PriceListImport renamed = importPriceList(
            book, "Code,Description,Unit,Material,Labor,Waste\n"
                  "09 21 16,Gypsum board type X,SF,0.70,1.00,12\n");
        QCOMPARE(renamed.updated, 1);
        QCOMPARE(renamed.added, 0);
        QCOMPARE(book.items.size(), 3);
        QCOMPARE(book.item("board")->description, QString("Gypsum board type X"));
        QCOMPARE(book.item("board")->material, Cents(70));

        const PriceListImport blank = importPriceList(
            book, "Code,Description,Material,Labor,Waste\n"
                  "09 21 16,Gypsum board type X,,2.00,\n");
        QCOMPARE(blank.updated, 1);
        QCOMPARE(book.item("board")->material, Cents(70));
        QCOMPARE(book.item("board")->labor, Cents(200));
        QCOMPARE(book.item("board")->waste, 12.0);

        const PriceListImport negative = importPriceList(
            book, "Code,Description,Material,Waste\n07 21 00,Insulation,1.00,-50\n");
        QCOMPARE(negative.added, 0);
        QCOMPARE(negative.warnings.size(), 1);
        QVERIFY(!book.findItem("Insulation"));
    }

    void sheetRowsAddUpUnlessATotalIsNamed()
    {
        const Takeoff sheets = parseTakeoff("Description,Page,Quantity,Unit\n"
                                            "Interior wall,A-101,100,LF\n"
                                            "Interior wall,A-102,50,LF\n"
                                            "Interior wall,A-103,25,LF\n");
        QVERIFY2(sheets.error.isEmpty(), qPrintable(sheets.error));
        QCOMPARE(sheets.rows.size(), 1);
        QCOMPARE(sheets.rows[0].quantity, 175.0);

        const Takeoff reordered = parseTakeoff("Description,Sheet,Quantity,Unit\n"
                                               "Wall,A-101,100,LF\n"
                                               "Wall,All sheets,175,LF\n"
                                               "Wall,A-102,50,LF\n");
        QCOMPARE(reordered.rows.size(), 1);
        QCOMPARE(reordered.rows[0].quantity, 175.0);
        QCOMPARE(reordered.rows[0].unit, QString("LF"));

        const Takeoff danish = parseTakeoff("Description,Sheet,Quantity,Unit\n"
                                            "Væg,A-101,10,m\n"
                                            "Væg,Alle ark,40,m\n"
                                            "Væg,A-102,12,m\n");
        QCOMPARE(danish.rows[0].quantity, 40.0);
    }

    void removingAnItemKeepsTheOpenEstimate()
    {
        QTemporaryDir dir;
        FakePicker picker;
        Backend backend(&picker, dir.filePath("book.json"));
        const QString stud = backend.addItem();
        backend.setItemField(stud, "description", "Stud");
        backend.setItemField(stud, "material", "1");
        const QString assembly = backend.addAssembly();
        backend.setAssemblyField(assembly, "name", "Partition");
        backend.addComponent(assembly, stud);
        backend.setComponentFactor(assembly, 0, "3");
        QVERIFY(backend.createEstimateAt(dir.filePath("job.mortar"), false));
        const int line = backend.addLine();
        backend.setLineField(line, "quantity", "10");
        backend.setLineSource(line, "assembly:" + assembly);
        QCOMPARE(backend.costing().direct.total(), Cents(3000));
        QVERIFY(backend.removeItem(stud));
        QCOMPARE(backend.costing().direct.total(), Cents(3000));
        QCOMPARE(backend.staleCount(), 1);
        QVERIFY(backend.priceBook().assembly(assembly)->components.isEmpty());
    }

    void importingPricesDoesNotRefreshUnrelatedStaleOnes()
    {
        QTemporaryDir dir;
        FakePicker picker;
        Backend backend(&picker, dir.filePath("book.json"));
        const QString nail = backend.addItem();
        backend.setItemField(nail, "description", "Nail");
        backend.setItemField(nail, "material", "0.10");
        QVERIFY(backend.createEstimateAt(dir.filePath("stale.mortar"), false));
        const int line = backend.addLine();
        backend.setLineField(line, "quantity", "100");
        backend.setLineSource(line, "item:" + nail);
        QCOMPARE(backend.costing().direct.total(), Cents(1000));
        QVERIFY(backend.createEstimateAt(dir.filePath("live.mortar"), false));
        QVERIFY(backend.setItemField(nail, "material", "0.50"));
        QVERIFY(backend.openEstimateAt(dir.filePath("stale.mortar"), false));
        QCOMPARE(backend.staleCount(), 1);
        write(dir.filePath("prices.csv"), "Code,Description,Material\n08 14 16,Flush door,400\n");
        QVERIFY(backend.importPriceListFrom(dir.filePath("prices.csv")));
        QCOMPARE(backend.costing().direct.total(), Cents(1000));
        QCOMPARE(backend.staleCount(), 1);
        QVERIFY(backend.priceBook().findItem("Flush door"));
    }

    void acceptingAnAlternateMarksTheExportStale()
    {
        QTemporaryDir dir;
        FakePicker picker;
        Backend backend(&picker, dir.filePath("book.json"));
        QVERIFY(backend.createEstimateAt(dir.filePath("job.mortar"), false));
        QVERIFY(backend.setInfo("overhead", "0"));
        QVERIFY(backend.setInfo("profit", "0"));
        const QString slab = backend.addItem();
        backend.setItemField(slab, "description", "Slab");
        backend.setItemField(slab, "material", "4.50");
        const int line = backend.addLine();
        backend.setLineField(line, "quantity", "100");
        backend.setLineSource(line, "item:" + slab);
        QVERIFY(backend.exportBidTo(dir.filePath("bid.pdf")));
        QVERIFY(!backend.unexported());
        const int alternate = backend.addAlternate();
        QVERIFY(backend.setAlternateField(alternate, "description", "Omit ceiling"));
        QVERIFY(backend.setAlternateField(alternate, "amount", "-500"));
        QVERIFY(backend.unexported());
        QVERIFY(backend.exportBidTo(dir.filePath("bid.pdf")));
        QVERIFY(!backend.unexported());
        QVERIFY(backend.setAlternateField(alternate, "accepted", "yes"));
        QVERIFY(backend.unexported());
        QCOMPARE(backend.costing().total, Cents(45000));
        QCOMPARE(backend.costing().contract, Cents(-5000));
    }

    void assemblyUnitCostRoundsLikeALine()
    {
        PriceBook book;
        book.items << item("a", "09", "A", "SF", 1, 0, 0, 0) << item("b", "09", "B", "SF", 1, 0, 0, 0);
        Assembly assembly;
        assembly.id = "wall";
        assembly.components = {{"a", 0.6}, {"b", 0.6}};
        book.assemblies << assembly;
        QCOMPARE(book.assemblyUnitCost(assembly), Cents(2));
        Estimate estimate;
        estimate.overhead = 0;
        estimate.profit = 0;
        EstimateLine line;
        line.id = 1;
        line.quantity = 1;
        line.source = "assembly:wall";
        estimate.lines << line;
        snapshotSource(estimate, book, line.source);
        QCOMPARE(costEstimate(estimate).lines[0].cost.total(), Cents(2));
    }

    void backendSavesEveryChangeAndUndoes()
    {
        QTemporaryDir dir;
        FakePicker picker;
        Backend backend(&picker, dir.filePath("book.json"));
        QVERIFY(backend.createEstimateAt(dir.filePath("job"), false));
        QVERIFY(QFile::exists(dir.filePath("job.mortar")));

        const QString board = backend.addItem();
        QVERIFY(backend.setItemField(board, "description", "Gypsum board"));
        QVERIFY(backend.setItemField(board, "code", "09 21 16"));
        QVERIFY(backend.setItemField(board, "unit", "SF"));
        QVERIFY(backend.setItemField(board, "material", "0.62"));
        QVERIFY(backend.setItemField(board, "labor", "$0.95"));
        QVERIFY(!backend.setItemField(board, "labor", "lots"));
        QVERIFY(!backend.error().isEmpty());

        const int line = backend.addLine();
        QVERIFY(backend.setLineField(line, "description", "Walls"));
        QVERIFY(backend.setLineField(line, "quantity", "1,000"));
        QVERIFY(backend.setLineSource(line, "item:" + board));
        QCOMPARE(backend.costing().direct.total(), Cents(157000));
        QVERIFY(backend.setInfo("overhead", "10"));
        QVERIFY(backend.setInfo("profit", "0"));
        QCOMPARE(backend.costing().total, Cents(172700));
        QVERIFY(!backend.setInfo("profit", "a lot"));

        // Both files hold what's on screen.
        Backend reopened(&picker, dir.filePath("book.json"));
        QVERIFY(reopened.openEstimateAt(dir.filePath("job.mortar"), false));
        QCOMPARE(reopened.costing().total, Cents(172700));
        QCOMPARE(reopened.priceBook().items.size(), 1);

        // Overhead was already 10, so setting it made no step to undo.
        backend.undo();
        QCOMPARE(backend.estimate().profit, 10.0);
        backend.undo();
        QVERIFY(backend.estimate().lines[0].source.isEmpty());
        backend.redo();
        QCOMPARE(backend.estimate().lines[0].source, "item:" + board);
        QVERIFY(QJsonDocument::fromJson(read(dir.filePath("job.mortar"))).object().value("lines").toArray()[0]
                    .toObject().contains("source"));
    }

    void priceBookEditsReachOnlyTheOpenEstimate()
    {
        QTemporaryDir dir;
        FakePicker picker;
        Backend backend(&picker, dir.filePath("book.json"));
        const QString stud = backend.addItem();
        backend.setItemField(stud, "description", "Stud");
        backend.setItemField(stud, "material", "1");

        QVERIFY(backend.createEstimateAt(dir.filePath("old.mortar"), false));
        int line = backend.addLine();
        backend.setLineField(line, "quantity", "10");
        backend.setLineSource(line, "item:" + stud);
        QCOMPARE(backend.costing().total, Cents(1210));

        QVERIFY(backend.createEstimateAt(dir.filePath("new.mortar"), false));
        line = backend.addLine();
        backend.setLineField(line, "quantity", "10");
        backend.setLineSource(line, "item:" + stud);
        // Changed with the new estimate open: it follows, the old one doesn't.
        backend.setItemField(stud, "material", "2");
        QCOMPARE(backend.costing().direct.total(), Cents(2000));
        QCOMPARE(backend.staleCount(), 0);

        QVERIFY(backend.openEstimateAt(dir.filePath("old.mortar"), false));
        QCOMPARE(backend.costing().direct.total(), Cents(1000));
        QCOMPARE(backend.staleCount(), 1);
        QVERIFY(backend.refreshPrices());
        QCOMPARE(backend.costing().direct.total(), Cents(2000));
        QCOMPARE(backend.staleCount(), 0);
    }

    void takeoffNamesAreRemembered()
    {
        QTemporaryDir dir;
        FakePicker picker;
        Backend backend(&picker, dir.filePath("book.json"));
        const QString door = backend.addItem();
        backend.setItemField(door, "description", "Flush door");
        backend.setItemField(door, "material", "400");
        write(dir.filePath("takeoff.csv"), PlumbCsv);

        QVERIFY(backend.createEstimateAt(dir.filePath("a.mortar"), false));
        QVERIFY(backend.importTakeoffFrom(dir.filePath("takeoff.csv")));
        QVERIFY(backend.applyImport());
        QCOMPARE(backend.estimate().lines.size(), 3);
        QVERIFY(backend.setLineSource(backend.estimate().lines[1].id, "item:" + door));

        QVERIFY(backend.createEstimateAt(dir.filePath("b.mortar"), false));
        QVERIFY(backend.importTakeoffFrom(dir.filePath("takeoff.csv")));
        QCOMPARE(backend.importPreview().value("priced").toInt(), 1);
        QVERIFY(backend.applyImport());
        QCOMPARE(backend.estimate().lines[1].source, "item:" + door);
        QCOMPARE(backend.costing().direct.total(), Cents(200000));
    }

    void anUnreadablePriceBookIsNeverWrittenOver()
    {
        QTemporaryDir dir;
        write(dir.filePath("book.json"), "{ not json");
        FakePicker picker;
        Backend backend(&picker, dir.filePath("book.json"));
        QVERIFY(!backend.error().isEmpty());
        QVERIFY(backend.addItem().isEmpty());
        QCOMPARE(read(dir.filePath("book.json")), QByteArray("{ not json"));
    }

    void exportsTheBidAndTheScheduleOfValues()
    {
        QTemporaryDir dir;
        FakePicker picker;
        Backend backend(&picker, dir.filePath("book.json"));
        QVERIFY(backend.createEstimateAt(dir.filePath("job.mortar"), false));
        QVERIFY(!backend.exportBidTo(dir.filePath("empty.pdf")));
        const QString slab = backend.addItem();
        backend.setItemField(slab, "code", "03 30 00");
        backend.setItemField(slab, "description", "Slab");
        backend.setItemField(slab, "material", "4.50");
        const int line = backend.addLine();
        backend.setLineField(line, "quantity", "100");
        backend.setLineSource(line, "item:" + slab);
        backend.setInfo("notes", "Excludes permits.\n\nValid 30 days.");
        QVERIFY(backend.unexported());

        QVERIFY2(backend.exportBidTo(dir.filePath("bid.pdf")), qPrintable(backend.error()));
        QVERIFY(read(dir.filePath("bid.pdf")).startsWith("%PDF"));
        QVERIFY(!backend.unexported());

        backend.setInfo("profit", "15");
        QVERIFY(backend.unexported());
        picker.answers = {dir.filePath("sov")};
        backend.exportScheduleOfValues();
        const QByteArray csv = read(dir.filePath("sov.csv"));
        QVERIFY2(csv.startsWith("Code,Description,Quantity,Unit,Unit price,Amount"), csv.constData());
        QVERIFY(csv.contains("03,03 Concrete,1,ls,"));
        QVERIFY(!backend.unexported());
        // What went out is remembered through an undo, which brings back a
        // total that hasn't.
        const Cents sent = backend.estimate().exportedTotal;
        backend.undo();
        QCOMPARE(backend.estimate().exportedTotal, sent);
        QVERIFY(backend.unexported());
    }

    void commandsWorkWithoutAWindow()
    {
        QTemporaryDir dir;
        const QString book = dir.filePath("book.json"), job = dir.filePath("job.mortar");
        write(dir.filePath("takeoff.csv"), PlumbCsv);
        auto run = [&](QStringList args) {
            args.prepend("mortar");
            args << "--pricebook" << book;
            return runCli(args);
        };
        QCOMPARE(run({"new", job, "--name", "Harbor Street", "--overhead", "10", "--profit", "5"}), 0);
        QCOMPARE(run({"add-item", "--code", "09 21 16", "--description", "Gypsum board", "--unit", "SF",
                      "--material", "0.62", "--labor", "0.95", "--waste", "10"}), 0);
        QCOMPARE(run({"add-item", "--code", "09 22 16", "--description", "Metal stud", "--unit", "LF",
                      "--material", "0.85", "--labor", "0.60", "--waste", "5"}), 0);
        QCOMPARE(run({"add-assembly", "--name", "Interior partition", "--unit", "LF"}), 0);
        QCOMPARE(run({"add-component", "Interior partition", "Gypsum board", "--factor", "18"}), 0);
        QCOMPARE(run({"add-component", "Interior partition", "09 22 16", "--factor", "3"}), 0);
        QCOMPARE(run({"import", job, dir.filePath("takeoff.csv"), "--json"}), 0);
        QCOMPARE(run({"price", job, "Doors", "nothing like it"}), 1);
        // Part of a name will do when only one entry has it.
        QCOMPARE(run({"price", job, "Doors", "09"}), 1);
        QCOMPARE(run({"price", job, "Doors", "board"}), 0);
        {
            FakePicker picker;
            Backend backend(&picker, book);
            QVERIFY(backend.openEstimateAt(job, false));
            QCOMPARE(backend.estimate().lines[1].source, "item:" + backend.priceBook().findItem("Gypsum board")->id);
        }
        QCOMPARE(run({"price", job, "Doors", "none"}), 0);
        QCOMPARE(run({"set-line", job, "1", "--quantity", "100"}), 0);
        QCOMPARE(run({"export", job, dir.filePath("bid.pdf")}), 0);
        QCOMPARE(run({"sov", job, dir.filePath("sov.csv")}), 0);
        QCOMPARE(run({"summary", job, "--json"}), 0);
        QCOMPARE(run({"add-allowance", job, "--description", "Hardware", "--amount", "1,000", "--division", "8"}), 0);
        QCOMPARE(run({"add-alternate", job, "--description", "Omit paint", "--amount", "(250)"}), 0);
        // A value refused leaves nothing half made.
        QCOMPARE(run({"add-alternate", job, "--description", "Broken", "--amount", "lots"}), 1);
        QCOMPARE(run({"set-allowance", job, "AL1", "--division", "77"}), 1);
        QCOMPARE(run({"set-alternate", job, "Omit paint", "--accepted", "yes"}), 0);
        QCOMPARE(run({"alternates", job, "--json"}), 0);
        QCOMPARE(run({"add-alternate", job, "--description", "Gone"}), 0);
        QCOMPARE(run({"remove-alternate", job, "ALT2"}), 0);
        QCOMPARE(run({"sov", job, dir.filePath("sov.csv")}), 0);
        QCOMPARE(run({"frobnicate"}), 1);

        FakePicker picker;
        Backend backend(&picker, book);
        QVERIFY(backend.openEstimateAt(job, false));
        QCOMPARE(backend.estimate().info.name, QString("Harbor Street"));
        QCOMPARE(backend.costing().direct.total(), Cents(338535));
        QCOMPARE(backend.costing().unpriced, 2);
        QVERIFY(read(dir.filePath("bid.pdf")).startsWith("%PDF"));
        QVERIFY(read(dir.filePath("sov.csv")).contains("09,09 Finishes,1,ls,"));
        QCOMPARE(backend.estimate().allowances.size(), 1);
        QCOMPARE(backend.estimate().allowances[0].division, QString("08"));
        QCOMPARE(backend.estimate().allowances[0].amount, Cents(100000));
        QCOMPARE(backend.estimate().alternates.size(), 1);
        QVERIFY(backend.estimate().alternates[0].accepted);
        QCOMPARE(backend.costing().contract, backend.costing().total - 25000);
        QVERIFY(read(dir.filePath("sov.csv")).contains("AL1,Allowance: Hardware,1,ls,1000.00,1000.00\r\n"));
        QVERIFY(read(dir.filePath("sov.csv")).contains("ALT1,Alternate 1: Omit paint,1,ls,-250.00,-250.00\r\n"));
    }

    void themeFallsBackToTheDefaultAccent()
    {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QVERIFY(!theme.light());
    }

    void themeReadsBareColorsAndLightMode()
    {
        QTemporaryDir dir;
        QDir().mkpath(dir.filePath("theme"));
        write(dir.filePath("theme/colors.toml"),
              "mode = light\naccent = #112233\nbackground = \"#f4f4f5\" # comment\nforeground = '#111111'\n");
        const Theme::Palette palette = Theme::readThemeColors(dir.filePath("theme/colors.toml"));
        QCOMPARE(palette.colors.value("accent"), QColor("#112233"));
        QCOMPARE(palette.colors.value("background"), QColor("#f4f4f5"));
        QVERIFY(palette.light);
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.background(), QColor("#f4f4f5"));
        QVERIFY(theme.light());
    }

    void roundingFollowsEventsRatherThanPolling()
    {
        QTemporaryDir dir;
        const QString log = dir.filePath("log");
        QFile script(dir.filePath("hyprctl"));
        QVERIFY(script.open(QIODevice::WriteOnly));
        script.write("#!/bin/sh\nprintf '%s\\n' '{\"int\": 4}'\nprintf x >> '" + log.toUtf8() + "'\n");
        script.close();
        QVERIFY(QFile::setPermissions(script.fileName(), QFile::ExeOwner | QFile::ReadOwner | QFile::WriteOwner));
        QLocalServer server;
        QVERIFY(server.listen(dir.filePath("events.sock")));
        Theme theme(dir.filePath("unused"), nullptr, script.fileName(), dir.filePath("events.sock"));
        QTRY_VERIFY(server.hasPendingConnections());
        QLocalSocket *client = server.nextPendingConnection();
        QVERIFY(client);
        QTest::qWait(1500);
        QFile written(log);
        QVERIFY(written.open(QIODevice::ReadOnly));
        const int before = written.readAll().size();
        QVERIFY2(before > 0 && before <= 2, qPrintable(QString::number(before)));
        client->write("configreloaded>>\n");
        client->flush();
        QTRY_VERIFY(QFile(log).size() > before);
    }

    void translatorFollowsTheLanguageFile()
    {
        QTemporaryDir dir;
        write(dir.path() + "/language", "da\n");
        Translator translator(dir.path() + "/language");
        QCOMPARE(translator.language(), QString("da"));
        QCOMPARE(translator.translate("Main", "Price items"), QString("Prisposter"));
        QVERIFY(translator.translate("Main", "No such text").isNull());
    }

    void everyCatalogCoversEveryString()
    {
        QFile en(":/i18n/en.json"), da(":/i18n/da.json");
        QVERIFY(en.open(QIODevice::ReadOnly) && da.open(QIODevice::ReadOnly));
        const QJsonObject english = QJsonDocument::fromJson(en.readAll()).object();
        const QJsonObject danish = QJsonDocument::fromJson(da.readAll()).object();
        QVERIFY(!english.isEmpty());
        QVERIFY(!danish.isEmpty());
        for (auto it = english.begin(); it != english.end(); ++it) {
            QVERIFY2(danish.contains(it.key()), qPrintable("da.json lacks " + it.key()));
            if (it.value().isObject())
                QVERIFY2(it.value().toObject().contains("other"), qPrintable(it.key() + " has no other plural"));
        }

        // en.json is the list translators work from, so it has to be every
        // string the sources translate, not only the counted ones.
        const QString root = QStringLiteral(MORTAR_SOURCE_DIR);
        QStringList sources;
        for (const auto &name : QDir(root + "/src").entryList({"*.qml", "*.cpp"}))
            sources << root + "/src/" + name;
        QVERIFY(sources.size() > 10);
        auto unescape = [](QString text) {
            QString out;
            for (int i = 0; i < text.size(); ++i) {
                if (text[i] == '\\' && i + 1 < text.size()) {
                    const QChar n = text[++i];
                    out += n == 'n' ? '\n' : n == 't' ? '\t' : n == 'r' ? '\r' : n;
                } else {
                    out += text[i];
                }
            }
            return out;
        };
        auto readString = [&](const QString &text, int &j) -> QString {
            while (j < text.size() && text[j].isSpace())
                ++j;
            if (j >= text.size() || text[j] != '"')
                return {};
            ++j;
            QString raw;
            while (j < text.size()) {
                if (text[j] == '\\' && j + 1 < text.size()) {
                    raw += text.mid(j, 2);
                    j += 2;
                    continue;
                }
                if (text[j] == '"') {
                    ++j;
                    return unescape(raw);
                }
                raw += text[j++];
            }
            return {};
        };
        QStringList missing;
        for (const QString &path : sources) {
            QFile file(path);
            QVERIFY(file.open(QIODevice::ReadOnly));
            const QString text = QString::fromUtf8(file.readAll());
            for (int i = 0; i < text.size(); ++i) {
                auto starts = [&](const QString &word) {
                    if (!text.mid(i).startsWith(word) || (i > 0 && (text[i - 1].isLetterOrNumber() || text[i - 1] == '_')))
                        return false;
                    return true;
                };
                int j = -1;
                if (starts("QT_TRANSLATE_NOOP("))
                    j = i + int(strlen("QT_TRANSLATE_NOOP("));
                else if (starts("qsTr("))
                    j = i + 5;
                else if (starts("tr("))
                    j = i + 3;
                else
                    continue;
                if (text.mid(i).startsWith("QT_TRANSLATE_NOOP(")) {
                    readString(text, j);
                    while (j < text.size() && (text[j].isSpace() || text[j] == ','))
                        ++j;
                }
                QString value = readString(text, j);
                if (value.isNull() && value.isEmpty())
                    continue;
                while (j < text.size() && text[j].isSpace()) {
                    // A string split across lines is one translation.
                    int k = j;
                    while (k < text.size() && text[k].isSpace())
                        ++k;
                    if (k < text.size() && text[k] == '"') {
                        j = k;
                        value += readString(text, j);
                    } else {
                        break;
                    }
                }
                if (!value.isEmpty() && !english.contains(value))
                    missing << QFileInfo(path).fileName() + ": " + value.left(80);
                i = qMax(i, j - 1);
            }
        }
        QVERIFY2(missing.isEmpty(), qPrintable(missing.join("\n")));
    }
};

int runMortarTests(int argc, char **argv)
{
    MortarTests tests;
    return QTest::qExec(&tests, argc, argv);
}

#include "mortar_tests.moc"

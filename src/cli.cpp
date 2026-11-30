// The command structure follows Spire's and Hype's.
#include "cli.h"

#include "backend.h"
#include "csi.h"
#include "filepicker.h"
#include "money.h"

#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>

namespace {
const QStringList Commands = {"new",        "info",       "set",        "import",        "lines",       "add-line",
                              "price",      "set-line",   "remove-line", "update-prices", "summary",     "export",
                              "sov",        "items",      "add-item",   "set-item",      "import-prices", "assemblies",
                              "add-assembly", "add-component", "allowances", "add-allowance", "set-allowance",
                              "remove-allowance", "alternates", "add-alternate", "set-alternate", "remove-alternate",
                              "skill", "help"};

void print(FILE *stream, const QString &text) { fprintf(stream, "%s\n", qPrintable(text)); }
void print(const QJsonObject &object) { fprintf(stdout, "%s", QJsonDocument(object).toJson().constData()); }
int fail(const QString &message) {
    print(stderr, message);
    return 1;
}

// Commands never show a dialog.
class NoPicker : public FilePicker {
public:
    void open(const QString &, const QString &, const QList<FileFilter> &, bool, const QString &) override {}
    void save(const QString &, const QString &, const QString &, const FileFilter &) override {}
};

double amount(Cents cents) { return double(cents) / 100.0; }
double amount(const QVariant &cents) { return cents.toDouble() / 100.0; }

QJsonObject toJson(const QVariantMap &line) {
    return {{"number", line.value("number").toInt()},
            {"description", line.value("description").toString()},
            {"quantity", line.value("quantity").toDouble()},
            {"unit", line.value("unit").toString()},
            {"pricedAs", line.value("priced").toBool() ? QJsonValue(line.value("sourceName").toString()) : QJsonValue()},
            {"waste", line.value("waste").toDouble() >= 0 ? QJsonValue(line.value("waste").toDouble()) : QJsonValue()},
            {"material", amount(line.value("material"))},
            {"labor", amount(line.value("labor"))},
            {"equipment", amount(line.value("equipment"))},
            {"cost", amount(line.value("cost"))},
            {"unitMismatch", line.value("unitMismatch").toString().isEmpty()
                                 ? QJsonValue() : QJsonValue(line.value("unitMismatch").toString())}};
}

QJsonObject toJson(const PriceItem &i) {
    return {{"code", i.code},          {"description", i.description}, {"unit", i.unit},
            {"material", amount(i.material)}, {"labor", amount(i.labor)}, {"equipment", amount(i.equipment)},
            {"waste", i.waste},        {"unitCost", amount(i.unitCost())}, {"division", i.division()}};
}

QJsonObject toJson(const PriceBook &book, const Assembly &a) {
    QJsonArray components;
    for (const auto &c : a.components) {
        const PriceItem *i = book.item(c.itemId);
        components.append(QJsonObject{{"item", i ? i->description : QString()},
                                      {"code", i ? i->code : QString()},
                                      {"unit", i ? i->unit : QString()},
                                      {"factor", c.factor}});
    }
    return {{"code", a.code},
            {"name", a.name},
            {"unit", a.unit},
            {"unitCost", amount(book.assemblyUnitCost(a))},
            {"components", components}};
}

QJsonObject toJson(const Estimate &e) {
    return {{"name", e.info.name},
            {"location", e.info.location},
            {"client", e.info.client},
            {"contractor", e.info.contractor},
            {"estimator", e.info.estimator},
            {"bidDate", e.info.bidDate.isValid() ? e.info.bidDate.toString(Qt::ISODate) : QString()},
            {"currency", e.info.currency},
            {"notes", e.info.notes},
            {"overhead", e.overhead},
            {"profit", e.profit},
            {"showMarkups", e.showMarkups}};
}

struct Command {
    QCommandLineParser parser;
    NoPicker picker;
    std::unique_ptr<Backend> backend;
    bool usesEstimate;

    Command(const QString &name, const QString &description, bool estimate = true, const QStringList &extra = {})
        : usesEstimate(estimate) {
        parser.setApplicationDescription(description);
        parser.addHelpOption();
        parser.addPositionalArgument(name, description, name);
        if (estimate)
            parser.addPositionalArgument("estimate", "Mortar estimate file", "<estimate.mortar>");
        for (const QString &e : extra)
            parser.addPositionalArgument(e, e, "<" + e + ">");
        parser.addOption({"json", "Print the result as JSON"});
        parser.addOption({"pricebook", "Price book to use instead of the usual one", "file"});
    }
    void option(const QString &name, const QString &description, const QString &value = {}) {
        parser.addOption(value.isEmpty() ? QCommandLineOption(name, description)
                                         : QCommandLineOption(name, description, value));
    }
    bool json() const { return parser.isSet("json"); }
    QString argument(int index) const { return parser.positionalArguments().value(index); }
    Backend &b() { return *backend; }

    // Reads the arguments, loads the price book, and opens the estimate.
    bool start(const QStringList &arguments) {
        parser.process(arguments);
        const QString book = parser.value("pricebook");
        backend = std::make_unique<Backend>(&picker, book.isEmpty() ? QString() : QFileInfo(book).absoluteFilePath());
        if (!backend->error().isEmpty())
            return !fail(backend->error());
        if (!usesEstimate)
            return true;
        if (argument(1).isEmpty())
            return !fail("Name a Mortar estimate.");
        if (!backend->openEstimateAt(argument(1), false))
            return !fail(backend->error());
        return true;
    }
    // A line named by its number or its description.
    int findLine(const QString &reference) {
        const QString ref = reference.trimmed();
        bool number = false;
        const int n = ref.toInt(&number);
        const auto &lines = b().estimate().lines;
        if (number && n >= 1 && n <= lines.size())
            return lines[n - 1].id;
        for (const auto &line : lines)
            if (line.description.simplified().compare(ref.simplified(), Qt::CaseInsensitive) == 0)
                return line.id;
        fail(QString("There is no line %1; mortar lines lists them.").arg(reference));
        return 0;
    }
    // A price entry named by an assembly's name or code, or an item's code
    // or description; failing that, by part of one, when only one has it.
    QString findSource(const QString &reference, bool itemsOnly = false) {
        const PriceBook &book = b().priceBook();
        if (!itemsOnly)
            if (const Assembly *a = book.findAssembly(reference))
                return "assembly:" + a->id;
        if (const PriceItem *i = book.findItem(reference))
            return "item:" + i->id;

        const QString key = reference.simplified();
        const auto has = [&](const QString &text) { return !key.isEmpty() && text.simplified().contains(key, Qt::CaseInsensitive); };
        QStringList sources, names;
        if (!itemsOnly)
            for (const auto &a : book.assemblies)
                if (has(a.name) || has(a.code)) {
                    sources << "assembly:" + a.id;
                    names << a.name;
                }
        for (const auto &i : book.items)
            if (has(i.description) || has(i.code)) {
                sources << "item:" + i.id;
                names << i.description;
            }
        if (sources.size() == 1)
            return sources.first();
        if (sources.size() > 1)
            fail(QString("%1 matches more than one entry in the price book: %2. Give more of the name.")
                     .arg(reference, names.join(", ")));
        else
            fail(QString("There is no %1 %2 in the price book; mortar %3 lists them.")
                     .arg(itemsOnly ? "item" : "assembly or item", reference, itemsOnly ? "items" : "items and mortar assemblies"));
        return {};
    }
    // Runs backend calls for each option given; false at the first refusal.
    bool apply(const QList<QPair<QString, std::function<bool(const QString &)>>> &setters) {
        for (const auto &[name, set] : setters)
            if (parser.isSet(name) && !set(parser.value(name)))
                return !fail(b().error().isEmpty() ? QString("Could not set --%1.").arg(name) : b().error());
        return true;
    }
    int done(const QString &text, const QJsonObject &result = {}) {
        if (json()) {
            QJsonObject object = result;
            object.insert("ok", true);
            print(object);
        } else {
            print(stdout, text);
        }
        return 0;
    }
};

void infoOptions(Command &command) {
    command.option("name", "Project name", "text");
    command.option("location", "Project address", "text");
    command.option("client", "Who the bid goes to", "text");
    command.option("contractor", "Who is bidding", "text");
    command.option("estimator", "Who prepared the estimate", "text");
    command.option("bid-date", "Bid date, YYYY-MM-DD", "date");
    command.option("currency", "Currency symbol, e.g. $", "symbol");
    command.option("notes", "Inclusions, exclusions, and terms for the bid", "text");
    command.option("overhead", "Overhead, percent of direct cost", "percent");
    command.option("profit", "Profit, percent of direct cost and overhead", "percent");
    command.option("show-markups", "Show direct cost, overhead, and profit on the bid: yes or no", "yes|no");
}

bool applyInfo(Command &command) {
    QList<QPair<QString, std::function<bool(const QString &)>>> setters;
    const QStringList fields = {"name", "location", "client", "contractor", "estimator", "currency", "notes",
                                "overhead", "profit"};
    for (const QString &field : fields)
        setters.append({field, [&command, field](const QString &v) { return command.b().setInfo(field, v); }});
    setters.append({"bid-date", [&command](const QString &v) {
                        const QDate date = QDate::fromString(v, Qt::ISODate);
                        if (!v.isEmpty() && !date.isValid()) {
                            fail("--bid-date takes a date as YYYY-MM-DD.");
                            return false;
                        }
                        return command.b().setInfo("bidDate", date);
                    }});
    setters.append({"show-markups", [&command](const QString &v) {
                        const QString answer = v.toLower();
                        if (answer != "yes" && answer != "no") {
                            fail("--show-markups takes yes or no.");
                            return false;
                        }
                        return command.b().setInfo("showMarkups", answer == "yes");
                    }});
    return command.apply(setters);
}

void lineOptions(Command &command) {
    command.option("description", "What the line is", "text");
    command.option("quantity", "Quantity", "number");
    command.option("unit", "Unit, e.g. SF", "unit");
    command.option("waste", "Waste percent for the line's material; empty for each item's own", "percent");
}

bool applyLine(Command &command, int id) {
    QList<QPair<QString, std::function<bool(const QString &)>>> setters;
    const QStringList fields = {"description", "quantity", "unit", "waste"};
    for (const QString &field : fields)
        setters.append({field, [&command, id, field](const QString &v) { return command.b().setLineField(id, field, v); }});
    return command.apply(setters);
}

void itemOptions(Command &command) {
    command.option("code", "MasterFormat number, e.g. 09 21 16", "code");
    command.option("description", "What the item is", "text");
    command.option("unit", "Unit, e.g. SF", "unit");
    command.option("material", "Material cost per unit", "amount");
    command.option("labor", "Labor cost per unit", "amount");
    command.option("equipment", "Equipment cost per unit", "amount");
    command.option("waste", "Waste percent added to the material", "percent");
}

bool applyItem(Command &command, const QString &id) {
    QList<QPair<QString, std::function<bool(const QString &)>>> setters;
    const QStringList fields = {"code", "description", "unit", "material", "labor", "equipment", "waste"};
    for (const QString &field : fields)
        setters.append({field, [&command, id, field](const QString &v) { return command.b().setItemField(id, field, v); }});
    return command.apply(setters);
}

int newEstimate(const QStringList &arguments) {
    Command command("new", "Create an estimate.", false, {"estimate.mortar"});
    infoOptions(command);
    if (!command.start(arguments))
        return 1;
    const QString path = command.argument(1);
    if (path.isEmpty())
        return fail("Name the estimate to create.");
    if (!command.b().createEstimateAt(QFileInfo(path).absoluteFilePath(), false))
        return fail(command.b().error());
    if (!applyInfo(command))
        return 1;
    return command.done("Created " + command.b().estimatePath(), {{"file", command.b().estimatePath()}});
}

int info(const QStringList &arguments) {
    Command command("info", "Show the estimate's details and markups.");
    if (!command.start(arguments))
        return 1;
    const QJsonObject details = toJson(command.b().estimate());
    if (command.json())
        return command.done({}, details);
    for (auto it = details.begin(); it != details.end(); ++it)
        print(stdout, QString("%1\t%2").arg(it.key(), it.value().toVariant().toString()));
    return 0;
}

int set(const QStringList &arguments) {
    Command command("set", "Change the estimate's details and markups.");
    infoOptions(command);
    if (!command.start(arguments) || !applyInfo(command))
        return 1;
    return command.done("Updated " + command.b().estimatePath(), toJson(command.b().estimate()));
}

int importTakeoff(const QStringList &arguments) {
    Command command("import", "Import quantities from a Plumb CSV export.", true, {"takeoff.csv"});
    command.option("dry-run", "Show what would change without changing anything");
    if (!command.start(arguments))
        return 1;
    if (command.argument(2).isEmpty())
        return fail("Name the Plumb CSV to import.");
    if (!command.b().importTakeoffFrom(command.argument(2)))
        return fail(command.b().error());
    const ImportPlan plan = command.b().importPlan();
    const QVariantMap preview = command.b().importPreview();
    const bool dry = command.parser.isSet("dry-run");
    QJsonArray rows;
    QStringList text;
    const QStringList actions = {"add", "update", "same"};
    for (const auto &r : plan.rows) {
        rows.append(QJsonObject{{"action", actions[r.action]},
                                {"item", r.row.name},
                                {"quantity", r.row.quantity},
                                {"unit", r.row.unit},
                                {"previous", r.action == ImportRow::Update ? QJsonValue(r.previous) : QJsonValue()},
                                {"pricedAs", r.sourceName.isEmpty() ? QJsonValue() : QJsonValue(r.sourceName)}});
        text << QString("%1\t%2\t%3 %4\t%5")
                    .arg(actions[r.action], r.row.name, QString::number(r.row.quantity, 'g', 10), r.row.unit,
                         r.sourceName.isEmpty() ? "not priced" : r.sourceName);
    }
    const QStringList warnings = preview.value("warnings").toStringList();
    for (const QString &w : warnings)
        print(stderr, w);
    if (!plan.missing.isEmpty())
        print(stderr, "Kept, but not in this takeoff: " + plan.missing.join(", "));
    if (!dry && !command.b().applyImport())
        return fail(command.b().error());
    text.prepend(QString("%1 %2 added, %3 updated, %4 unchanged; %5 priced")
                     .arg(dry ? "Would import:" : "Imported:")
                     .arg(plan.additions)
                     .arg(plan.updates)
                     .arg(plan.unchanged)
                     .arg(plan.priced));
    return command.done(text.join("\n"), {{"dryRun", dry},
                                          {"added", plan.additions},
                                          {"updated", plan.updates},
                                          {"unchanged", plan.unchanged},
                                          {"priced", plan.priced},
                                          {"missing", QJsonArray::fromStringList(plan.missing)},
                                          {"warnings", QJsonArray::fromStringList(warnings)},
                                          {"rows", rows}});
}

int lines(const QStringList &arguments) {
    Command command("lines", "List the estimate's lines with their costs.");
    if (!command.start(arguments))
        return 1;
    QJsonArray array;
    QStringList text;
    const QString currency = command.b().estimate().info.currency;
    for (const QVariant &value : command.b().lines()) {
        const QVariantMap line = value.toMap();
        array.append(toJson(line));
        text << QString("%1\t%2\t%3 %4\t%5\t%6")
                    .arg(line.value("number").toInt())
                    .arg(line.value("description").toString(), formatQuantity(line.value("quantity").toDouble()),
                         line.value("unit").toString(),
                         line.value("priced").toBool() ? line.value("sourceName").toString() : "not priced",
                         formatMoney(line.value("cost").toLongLong(), currency));
    }
    if (text.isEmpty())
        text << "No lines yet.";
    return command.done(text.join("\n"), {{"lines", array}});
}

int addLine(const QStringList &arguments) {
    Command command("add-line", "Add a line to the estimate.");
    lineOptions(command);
    command.option("price", "Assembly name or code, or item code or description, to price it as", "entry");
    if (!command.start(arguments))
        return 1;
    QString source;
    if (command.parser.isSet("price") && (source = command.findSource(command.parser.value("price"))).isEmpty())
        return 1;
    const int id = command.b().addLine();
    if (!id)
        return fail(command.b().error());
    if (!applyLine(command, id) || (!source.isEmpty() && !command.b().setLineSource(id, source)))
        return 1;
    return command.done(QString("Added line %1").arg(command.b().estimate().lines.size()),
                        {{"number", int(command.b().estimate().lines.size())}});
}

int price(const QStringList &arguments) {
    Command command("price", "Price a line as an assembly or item from the price book (none to clear).", true,
                    {"line", "entry"});
    if (!command.start(arguments))
        return 1;
    const int id = command.findLine(command.argument(2));
    if (!id)
        return 1;
    const QString entry = command.argument(3);
    QString source;
    if (entry.isEmpty())
        return fail("Name the assembly or item to price the line as, or none.");
    if (entry.toLower() != "none" && (source = command.findSource(entry)).isEmpty())
        return 1;
    if (!command.b().setLineSource(id, source))
        return fail(command.b().error());
    const QString name = command.b().priceBook().sourceName(source);
    return command.done(source.isEmpty() ? "Line is not priced" : "Priced as " + name,
                        {{"pricedAs", source.isEmpty() ? QJsonValue() : QJsonValue(name)}});
}

int setLine(const QStringList &arguments) {
    Command command("set-line", "Change a line's description, quantity, unit, or waste.", true, {"line"});
    lineOptions(command);
    if (!command.start(arguments))
        return 1;
    const int id = command.findLine(command.argument(2));
    if (!id || !applyLine(command, id))
        return 1;
    return command.done("Updated the line");
}

int removeLine(const QStringList &arguments) {
    Command command("remove-line", "Remove a line from the estimate.", true, {"line"});
    if (!command.start(arguments))
        return 1;
    const int id = command.findLine(command.argument(2));
    if (!id)
        return 1;
    if (!command.b().removeLine(id))
        return fail(command.b().error());
    return command.done("Removed the line");
}

int updatePrices(const QStringList &arguments) {
    Command command("update-prices", "Take the price book's current prices for every line.");
    if (!command.start(arguments))
        return 1;
    const int stale = command.b().staleCount();
    if (!command.b().refreshPrices())
        return fail(command.b().error());
    return command.done(QString("%1 price entries updated").arg(stale), {{"updated", stale}});
}

int summary(const QStringList &arguments) {
    Command command("summary", "Show the cost by CSI division, the markups, and the bid total.");
    if (!command.start(arguments))
        return 1;
    const Costing &c = command.b().costing();
    const Estimate &e = command.b().estimate();
    auto m = [&](Cents v) { return formatMoney(v, e.info.currency); };
    QJsonArray divisions;
    QStringList text;
    for (const auto &d : c.divisions) {
        divisions.append(QJsonObject{{"division", d.division},
                                     {"name", divisionName(d.division)},
                                     {"material", amount(d.cost.material)},
                                     {"labor", amount(d.cost.labor)},
                                     {"equipment", amount(d.cost.equipment)},
                                     {"waste", amount(d.cost.waste)},
                                     {"cost", amount(d.cost.total())}});
        text << QString("%1\t%2").arg(divisionTitle(d.division), m(d.cost.total()));
    }
    text << QString("Direct cost\t%1 (material %2, labor %3, equipment %4; waste %5)")
                .arg(m(c.direct.total()), m(c.direct.material), m(c.direct.labor), m(c.direct.equipment),
                     m(c.direct.waste))
         << QString("Overhead %1\t%2").arg(formatPercent(e.overhead), m(c.overhead))
         << QString("Profit %1\t%2").arg(formatPercent(e.profit), m(c.profit));
    for (const auto &a : e.allowances)
        text << QString("Allowance: %1\t%2").arg(a.description, m(a.amount));
    text << QString("Bid total\t%1").arg(m(c.total));
    QJsonArray alternates;
    for (int i = 0; i < e.alternates.size(); ++i) {
        const Alternate &a = e.alternates[i];
        text << QString("Alternate %1: %2\t%3%4")
                    .arg(i + 1)
                    .arg(a.description, a.amount < 0 ? "deduct " + m(-a.amount) : "add " + m(a.amount),
                         a.accepted ? " (accepted)" : "");
        alternates.append(QJsonObject{{"description", a.description}, {"amount", amount(a.amount)}, {"accepted", a.accepted}});
    }
    if (c.accepted != 0)
        text << QString("Contract with accepted alternates\t%1").arg(m(c.contract));
    if (c.unpriced > 0)
        text << QString("%1 lines are not priced and are not in the total.").arg(c.unpriced);
    return command.done(text.join("\n"), {{"divisions", divisions},
                                          {"material", amount(c.direct.material)},
                                          {"labor", amount(c.direct.labor)},
                                          {"equipment", amount(c.direct.equipment)},
                                          {"waste", amount(c.direct.waste)},
                                          {"direct", amount(c.direct.total())},
                                          {"overhead", amount(c.overhead)},
                                          {"profit", amount(c.profit)},
                                          {"allowances", amount(c.allowances)},
                                          {"total", amount(c.total)},
                                          {"alternates", alternates},
                                          {"contract", amount(c.contract)},
                                          {"unpriced", c.unpriced}});
}

int exportBid(const QStringList &arguments) {
    Command command("export", "Write the bid as a PDF.", true, {"bid.pdf"});
    if (!command.start(arguments))
        return 1;
    const QString target = command.argument(2);
    if (target.isEmpty())
        return fail("Name the PDF to write.");
    if (!command.b().exportBidTo(QFileInfo(target).absoluteFilePath()))
        return fail(command.b().error());
    if (command.b().costing().unpriced > 0)
        print(stderr, QString("%1 lines are not priced and are not in the bid.").arg(command.b().costing().unpriced));
    const QString written = command.b().lastExport();
    return command.done("Wrote " + written, {{"file", written}, {"total", amount(command.b().costing().total)}});
}

int sov(const QStringList &arguments) {
    Command command("sov", "Write the schedule of values by CSI division as CSV for Spire (- for standard output).",
                    true, {"sov.csv"});
    if (!command.start(arguments))
        return 1;
    const QString target = command.argument(2);
    if (target.isEmpty())
        return fail("Name the CSV to write, or - for standard output.");
    if (target == "-") {
        const QList<SovLine> lines = scheduleOfValues(command.b().estimate(), command.b().costing());
        if (lines.isEmpty())
            return fail("There is nothing priced to schedule yet.");
        fputs(scheduleOfValuesCsv(lines).toUtf8().constData(), stdout);
        return 0;
    }
    if (!command.b().exportScheduleOfValuesTo(QFileInfo(target).absoluteFilePath()))
        return fail(command.b().error());
    const QString written = command.b().lastExport();
    return command.done("Wrote " + written + "; import it with: spire import <project.spire> " + target,
                        {{"file", written}, {"total", amount(command.b().costing().contract)}});
}

int items(const QStringList &arguments) {
    Command command("items", "List the price book's items.", false);
    if (!command.start(arguments))
        return 1;
    QJsonArray array;
    QStringList text;
    for (const auto &i : command.b().priceBook().items) {
        array.append(toJson(i));
        text << QString("%1\t%2\t%3\t%4 + %5 + %6\twaste %7")
                    .arg(i.code, i.description, i.unit, formatMoney(i.material, "$"), formatMoney(i.labor, "$"),
                         formatMoney(i.equipment, "$"), formatPercent(i.waste));
    }
    if (text.isEmpty())
        text << "The price book has no items yet.";
    return command.done(text.join("\n"), {{"items", array}, {"file", command.b().priceBookPath()}});
}

int addItem(const QStringList &arguments) {
    Command command("add-item", "Add an item to the price book.", false);
    itemOptions(command);
    if (!command.start(arguments))
        return 1;
    if (!command.parser.isSet("description"))
        return fail("Give the item a --description.");
    const QString id = command.b().addItem();
    if (id.isEmpty())
        return fail(command.b().error());
    if (!applyItem(command, id))
        return 1;
    return command.done("Added " + command.b().priceBook().item(id)->description,
                        toJson(*command.b().priceBook().item(id)));
}

int setItem(const QStringList &arguments) {
    Command command("set-item", "Change a price book item, named by its code or description.", false, {"item"});
    itemOptions(command);
    if (!command.start(arguments))
        return 1;
    const QString source = command.findSource(command.argument(1), true);
    if (source.isEmpty())
        return 1;
    const QString id = source.section(':', 1);
    if (!applyItem(command, id))
        return 1;
    return command.done("Updated " + command.b().priceBook().item(id)->description,
                        toJson(*command.b().priceBook().item(id)));
}

int importPrices(const QStringList &arguments) {
    Command command("import-prices",
                    "Add or update price book items from a CSV with Code, Description, Unit, Material, Labor, "
                    "Equipment, and Waste columns.",
                    false, {"prices.csv"});
    if (!command.start(arguments))
        return 1;
    if (command.argument(1).isEmpty())
        return fail("Name the CSV to import.");
    if (!command.b().importPriceListFrom(command.argument(1)))
        return fail(command.b().error());
    if (!command.b().error().isEmpty())
        print(stderr, command.b().error());
    return command.done(command.b().notice(), {{"items", int(command.b().priceBook().items.size())}});
}

int assemblies(const QStringList &arguments) {
    Command command("assemblies", "List the price book's assemblies and what goes into each.", false);
    if (!command.start(arguments))
        return 1;
    const PriceBook &book = command.b().priceBook();
    QJsonArray array;
    QStringList text;
    for (const auto &a : book.assemblies) {
        array.append(toJson(book, a));
        text << QString("%1\t%2\t%3 per %4").arg(a.code, a.name, formatMoney(book.assemblyUnitCost(a), "$"), a.unit);
        for (const auto &c : a.components)
            if (const PriceItem *i = book.item(c.itemId))
                text << QString("\t%1 %2 %3").arg(formatQuantity(c.factor), i->unit, i->description);
    }
    if (text.isEmpty())
        text << "The price book has no assemblies yet.";
    return command.done(text.join("\n"), {{"assemblies", array}});
}

int addAssembly(const QStringList &arguments) {
    Command command("add-assembly", "Add an assembly to the price book.", false);
    command.option("name", "What the assembly is, e.g. Interior partition", "text");
    command.option("unit", "The unit it is priced per, e.g. LF", "unit");
    command.option("code", "MasterFormat number", "code");
    if (!command.start(arguments))
        return 1;
    if (!command.parser.isSet("name"))
        return fail("Give the assembly a --name.");
    const QString id = command.b().addAssembly();
    if (id.isEmpty())
        return fail(command.b().error());
    QList<QPair<QString, std::function<bool(const QString &)>>> setters;
    const QStringList fields = {"name", "unit", "code"};
    for (const QString &field : fields)
        setters.append({field, [&command, id, field](const QString &v) { return command.b().setAssemblyField(id, field, v); }});
    if (!command.apply(setters))
        return 1;
    return command.done("Added " + command.parser.value("name"));
}

int addComponent(const QStringList &arguments) {
    Command command("add-component", "Add an item to an assembly, so much per unit of the assembly.", false,
                    {"assembly", "item"});
    command.option("factor", "How much of the item per unit of the assembly (default 1)", "number");
    if (!command.start(arguments))
        return 1;
    const Assembly *a = command.b().priceBook().findAssembly(command.argument(1));
    if (!a)
        return fail(QString("There is no assembly %1; mortar assemblies lists them.").arg(command.argument(1)));
    const QString assemblyId = a->id;
    const QString source = command.findSource(command.argument(2), true);
    if (source.isEmpty())
        return 1;
    if (!command.b().addComponent(assemblyId, source.section(':', 1)))
        return fail(command.b().error());
    const int index = command.b().priceBook().assembly(assemblyId)->components.size() - 1;
    if (command.parser.isSet("factor") &&
        !command.b().setComponentFactor(assemblyId, index, command.parser.value("factor")))
        return fail(command.b().error());
    return command.done("Added to " + command.b().priceBook().assembly(assemblyId)->name,
                        toJson(command.b().priceBook(), *command.b().priceBook().assembly(assemblyId)));
}

// Allowances and alternates work the same way from the command line: the
// list, add, set, and remove commands of each are made from one of these.
struct Extras {
    QString kind;   // "allowance" or "alternate"
    QString plural; // "allowances" or "alternates"
    QStringList fields;
};

const Extras AllowanceKind{"allowance", "allowances", {"description", "amount", "division"}};
const Extras AlternateKind{"alternate", "alternates", {"description", "amount", "accepted"}};

QVariantList extrasOf(Backend &b, const Extras &k) { return k.kind == "allowance" ? b.allowances() : b.alternates(); }

QJsonObject extraJson(const QVariantMap &row, const Extras &k) {
    QJsonObject o{{"code", row.value("code").toString()},
                  {"description", row.value("description").toString()},
                  {"amount", amount(row.value("amount"))}};
    if (k.kind == "allowance")
        o.insert("division", row.value("division").toString());
    else
        o.insert("accepted", row.value("accepted").toBool());
    return o;
}

// One named by its number, its code (AL2, ALT1), or its description.
int findExtra(Command &command, const Extras &k, const QString &reference) {
    const QString ref = reference.simplified();
    const QVariantList rows = extrasOf(command.b(), k);
    bool number = false;
    const int n = ref.toInt(&number);
    if (number && n >= 1 && n <= rows.size())
        return rows[n - 1].toMap().value("id").toInt();
    for (const QVariant &value : rows) {
        const QVariantMap row = value.toMap();
        if (row.value("code").toString().compare(ref, Qt::CaseInsensitive) == 0 ||
            row.value("description").toString().simplified().compare(ref, Qt::CaseInsensitive) == 0)
            return row.value("id").toInt();
    }
    fail(QString("There is no %1 %2; mortar %3 lists them.").arg(k.kind, reference, k.plural));
    return 0;
}

void extraOptions(Command &command, const Extras &k) {
    command.option("description", "What it is", "text");
    command.option("amount", k.kind == "allowance" ? "The sum carried in the bid"
                                                   : "The price to the owner; below zero for a deduct", "amount");
    if (k.kind == "allowance")
        command.option("division", "CSI division it belongs to, like 08", "division");
    else
        command.option("accepted", "Whether the owner took it: yes or no", "yes|no");
}

bool applyExtra(Command &command, const Extras &k, int id) {
    for (const QString &field : k.fields) {
        if (!command.parser.isSet(field))
            continue;
        const QString value = command.parser.value(field);
        const bool ok = k.kind == "allowance" ? command.b().setAllowanceField(id, field, value)
                                              : command.b().setAlternateField(id, field, value);
        if (!ok)
            return !fail(command.b().error());
    }
    return true;
}

int listExtras(const QStringList &arguments, const Extras &k) {
    Command command(k.plural, k.kind == "allowance" ? "List the allowances carried in the bid."
                                                     : "List the alternates, and which the owner accepted.");
    if (!command.start(arguments))
        return 1;
    QJsonArray array;
    QStringList text;
    const QString currency = command.b().estimate().info.currency;
    for (const QVariant &value : extrasOf(command.b(), k)) {
        const QVariantMap row = value.toMap();
        array.append(extraJson(row, k));
        text << QString("%1\t%2\t%3\t%4")
                    .arg(row.value("code").toString(), row.value("description").toString(),
                         formatMoney(row.value("amount").toLongLong(), currency),
                         k.kind == "allowance" ? row.value("division").toString()
                                               : row.value("accepted").toBool() ? "accepted" : "");
    }
    if (text.isEmpty())
        text << QString("No %1 yet.").arg(k.plural);
    return command.done(text.join("\n"), {{k.plural, array}});
}

int addExtra(const QStringList &arguments, const Extras &k) {
    Command command("add-" + k.kind, k.kind == "allowance" ? "Carry an allowance in the bid."
                                                           : "Add an alternate to the bid.");
    extraOptions(command, k);
    if (!command.start(arguments))
        return 1;
    const int id = k.kind == "allowance" ? command.b().addAllowance() : command.b().addAlternate();
    if (!id)
        return fail(command.b().error());
    // Nothing is left half made when a value is refused.
    if (!applyExtra(command, k, id)) {
        k.kind == "allowance" ? command.b().removeAllowance(id) : command.b().removeAlternate(id);
        return 1;
    }
    const QVariantList rows = extrasOf(command.b(), k);
    const QVariantMap row = rows.last().toMap();
    return command.done("Added " + row.value("code").toString(), extraJson(row, k));
}

int setExtra(const QStringList &arguments, const Extras &k) {
    Command command("set-" + k.kind, QString("Change an %1.").arg(k.kind), true, {k.kind});
    extraOptions(command, k);
    if (!command.start(arguments))
        return 1;
    const int id = findExtra(command, k, command.argument(2));
    if (!id || !applyExtra(command, k, id))
        return 1;
    return command.done(QString("Updated the %1").arg(k.kind));
}

int removeExtra(const QStringList &arguments, const Extras &k) {
    Command command("remove-" + k.kind, QString("Remove an %1 from the estimate.").arg(k.kind), true, {k.kind});
    if (!command.start(arguments))
        return 1;
    const int id = findExtra(command, k, command.argument(2));
    if (!id)
        return 1;
    if (!(k.kind == "allowance" ? command.b().removeAllowance(id) : command.b().removeAlternate(id)))
        return fail(command.b().error());
    return command.done(QString("Removed the %1").arg(k.kind));
}

int skill(const QStringList &arguments) {
    if (arguments.value(2) != "install")
        return fail("Usage: mortar skill install");
    // One shared copy, where Omarchy's agents look, linked into Claude Code.
    const QDir home = QDir::home();
    const QString directory = home.filePath(".agents/skills/mortar");
    QFile source(":/skill.md");
    if (!home.mkpath(directory) || !source.open(QIODevice::ReadOnly))
        return fail("Could not install the skill to " + directory);
    QSaveFile target(directory + "/SKILL.md");
    target.setDirectWriteFallback(false);
    if (!target.open(QIODevice::WriteOnly) || target.write(source.readAll()) < 0 || !target.commit())
        return fail("Could not write " + target.fileName());
    print(stdout, "Installed " + target.fileName());
    if (!home.exists(".claude"))
        return 0;
    const QString link = home.filePath(".claude/skills/mortar");
    const QFileInfo existing(link);
    if (existing.isSymLink())
        QFile::remove(link);
    else if (existing.exists())
        return fail(link + " exists and is not a link; leaving it alone.");
    if (!home.mkpath(".claude/skills") || !QFile::link("../../.agents/skills/mortar", link))
        return fail("Could not link " + link);
    print(stdout, "Linked " + link);
    return 0;
}

QString cliSummary() {
    return "Commands:\n"
           "  open [estimate]                         Open the app\n"
           "  new <estimate> [details]                Create an estimate\n"
           "  info | set <estimate>                   Show or change details and markups (--overhead, --profit)\n"
           "  import <estimate> <takeoff.csv>         Import quantities from Plumb (--dry-run to look first)\n"
           "  lines <estimate>                        The lines with their costs\n"
           "  add-line <estimate> --description ..    Add a line (--quantity, --unit, --price)\n"
           "  price <estimate> <line> <entry>         Price a line as an assembly or item (none to clear)\n"
           "  set-line | remove-line <estimate> <line>\n"
           "  update-prices <estimate>                Take the price book's current prices\n"
           "  summary <estimate>                      Cost by CSI division, markups, and the bid total\n"
           "  export <estimate> <bid.pdf>             Write the bid PDF\n"
           "  sov <estimate> <sov.csv>                Write the schedule of values for Spire\n"
           "  items | assemblies                      List the price book\n"
           "  add-item | set-item [item] --code ..    Add or change a price book item\n"
           "  import-prices <prices.csv>              Add or update items from a spreadsheet\n"
           "  add-assembly --name .. --unit ..        Add an assembly\n"
           "  add-component <assembly> <item> --factor N\n"
           "  allowances | alternates <estimate>      List them\n"
           "  add-allowance <estimate> --description .. --amount .. [--division 08]\n"
           "  add-alternate <estimate> --description .. --amount .. (below zero to deduct)\n"
           "  set-allowance | set-alternate <estimate> <number> (--accepted yes when the owner takes one)\n"
           "  remove-allowance | remove-alternate <estimate> <number>\n"
           "  skill install                           Install the agent skill\n\n"
           "Every command takes --help, --json for machine-readable output, and --pricebook <file>.";
}
}

bool isCliCommand(const char *argument) { return Commands.contains(QString::fromUtf8(argument)); }

int runCli(const QStringList &arguments) {
    const QString name = arguments.value(1);
    if (name.isEmpty() || name == "help") {
        print(stdout, "Mortar — construction estimates and bids.\n\n" + cliSummary());
        return 0;
    }
    static const QHash<QString, std::function<int(const QStringList &)>> handlers = {
        {"new", newEstimate},       {"info", info},
        {"set", set},               {"import", importTakeoff},
        {"lines", lines},           {"add-line", addLine},
        {"price", price},           {"set-line", setLine},
        {"remove-line", removeLine}, {"update-prices", updatePrices},
        {"summary", summary},       {"export", exportBid},
        {"sov", sov},               {"items", items},
        {"add-item", addItem},      {"set-item", setItem},
        {"import-prices", importPrices}, {"assemblies", assemblies},
        {"add-assembly", addAssembly}, {"add-component", addComponent},
        {"allowances", [](const QStringList &a) { return listExtras(a, AllowanceKind); }},
        {"add-allowance", [](const QStringList &a) { return addExtra(a, AllowanceKind); }},
        {"set-allowance", [](const QStringList &a) { return setExtra(a, AllowanceKind); }},
        {"remove-allowance", [](const QStringList &a) { return removeExtra(a, AllowanceKind); }},
        {"alternates", [](const QStringList &a) { return listExtras(a, AlternateKind); }},
        {"add-alternate", [](const QStringList &a) { return addExtra(a, AlternateKind); }},
        {"set-alternate", [](const QStringList &a) { return setExtra(a, AlternateKind); }},
        {"remove-alternate", [](const QStringList &a) { return removeExtra(a, AlternateKind); }},
        {"skill", skill},
    };
    if (!handlers.contains(name))
        return fail("Unknown command " + name + "; mortar help lists them.");
    return handlers.value(name)(arguments);
}

#include "backend.h"

#include "bidpdf.h"
#include "csi.h"
#include "csv.h"
#include "filepicker.h"
#include "money.h"

#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QSet>
#include <QStandardPaths>
#include <algorithm>
#include <cmath>

namespace {
constexpr int UndoLimit = 200;

FileFilter estimateFilter() { return {Backend::tr("Mortar estimate"), {"*.mortar"}, {"application/x-mortar"}}; }
FileFilter csvFilter() { return {Backend::tr("CSV spreadsheet"), {"*.csv", "*.CSV", "*.tsv", "*.txt"}, {"text/csv"}}; }

QDate toDate(const QVariant &value) {
    if (value.typeId() == QMetaType::QDate)
        return value.toDate();
    if (value.typeId() == QMetaType::QDateTime)
        return value.toDateTime().date();
    return QDate::fromString(value.toString(), Qt::ISODate);
}

QString sourceKind(const QString &source) { return source.section(':', 0, 0); }
QString sourceId(const QString &source) { return source.section(':', 1); }

// A percent typed by hand, from 0 up to a limit.
bool parsePercent(const QString &text, double *value, double limit = 1000) {
    double v = 0;
    if (!parseNumber(text, &v) || !std::isfinite(v) || v < 0 || v > limit)
        return false;
    *value = v;
    return true;
}
}

Backend::Backend(FilePicker *picker, const QString &priceBookPath, QObject *parent)
    : QObject(parent), m_picker(picker), m_bookPath(priceBookPath) {
    if (m_bookPath.isEmpty())
        m_bookPath = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/mortar/pricebook.json";
    connect(m_picker, &FilePicker::selected, this, &Backend::pickerSelected);
    connect(m_picker, &FilePicker::failed, this, &Backend::setError);
    loadBook();
    recompute();
}

Backend::~Backend() = default;

void Backend::loadBook() {
    m_book = {};
    m_bookBroken = false;
    if (!QFileInfo::exists(m_bookPath))
        return;
    QJsonObject object;
    QString error;
    if (!readJsonFile(m_bookPath, &object, &error) || object.value("format").toString() != "mortar-pricebook") {
        m_bookBroken = true;
        setError(tr("The price book at %1 could not be read, so it is left as it is and can't be changed. %2")
                     .arg(m_bookPath, error));
        return;
    }
    m_book = PriceBook::fromJson(object);
}

// What QML reads.

QVariantMap Backend::info() const {
    const EstimateInfo &i = m_estimate.info;
    return {{"name", i.name},
            {"location", i.location},
            {"client", i.client},
            {"contractor", i.contractor},
            {"estimator", i.estimator},
            {"bidDate", i.bidDate},
            {"currency", i.currency},
            {"notes", i.notes},
            {"overhead", m_estimate.overhead},
            {"profit", m_estimate.profit},
            {"showMarkups", m_estimate.showMarkups}};
}

QVariantList Backend::lines() const {
    QVariantList list;
    int number = 0;
    for (const auto &line : m_estimate.lines) {
        const LineCost &cost = m_costing.lines.value(number);
        ++number;
        const PriceItem *item =
            sourceKind(line.source) == "item" ? m_estimate.prices.item(sourceId(line.source)) : nullptr;
        list << QVariantMap{{"lineId", line.id},
                            {"number", number},
                            {"description", line.description},
                            {"quantity", line.quantity},
                            {"unit", line.unit},
                            {"source", line.source},
                            {"sourceKind", sourceKind(line.source)},
                            {"sourceName", m_estimate.prices.sourceName(line.source)},
                            {"sourceCode", item ? item->code : QString()},
                            {"priced", cost.priced},
                            {"waste", line.waste},
                            // An item's own waste, shown when the line doesn't set one.
                            {"itemWaste", item ? item->waste : -1.0},
                            {"unitCost", line.quantity != 0 ? double(cost.cost.total()) / line.quantity : 0.0},
                            {"cost", double(cost.cost.total())},
                            {"material", double(cost.cost.material)},
                            {"labor", double(cost.cost.labor)},
                            {"equipment", double(cost.cost.equipment)},
                            {"unitMismatch", cost.unitMismatch},
                            {"fromTakeoff", line.fromTakeoff}};
    }
    return list;
}

QVariantMap Backend::summary() const {
    const Costing &c = m_costing;
    const double direct = double(c.direct.total());
    QVariantList divisions;
    for (const auto &d : c.divisions)
        divisions << QVariantMap{{"division", d.division},
                                 {"name", divisionName(d.division)},
                                 {"cost", double(d.cost.total())},
                                 {"share", direct > 0 ? double(d.cost.total()) / direct : 0.0}};
    return {{"material", double(c.direct.material)},
            {"labor", double(c.direct.labor)},
            {"equipment", double(c.direct.equipment)},
            {"waste", double(c.direct.waste)},
            {"direct", direct},
            {"overhead", double(c.overhead)},
            {"profit", double(c.profit)},
            {"marked", double(c.marked)},
            {"allowances", double(c.allowances)},
            {"total", double(c.total)},
            {"accepted", double(c.accepted)},
            {"contract", double(c.contract)},
            {"alternateCount", int(m_estimate.alternates.size())},
            {"unpriced", c.unpriced},
            {"lineCount", int(m_estimate.lines.size())},
            {"divisions", divisions}};
}

QVariantList Backend::allowances() const {
    QVariantList list;
    for (const auto &a : m_estimate.allowances)
        list << QVariantMap{{"id", a.id},
                            {"code", allowanceCode(m_estimate, a.id)},
                            {"description", a.description},
                            {"division", a.division},
                            {"divisionName", a.division.isEmpty() ? QString() : divisionName(a.division)},
                            {"amount", double(a.amount)}};
    return list;
}

QVariantList Backend::alternates() const {
    QVariantList list;
    for (const auto &a : m_estimate.alternates)
        list << QVariantMap{{"id", a.id},
                            {"code", alternateCode(m_estimate, a.id)},
                            {"description", a.description},
                            {"amount", double(a.amount)},
                            {"accepted", a.accepted}};
    return list;
}

QVariantList Backend::items() const {
    QHash<QString, int> uses;
    for (const auto &a : m_book.assemblies)
        for (const auto &c : a.components)
            uses[c.itemId]++;
    QVariantList list;
    for (const auto &i : m_book.items)
        list << QVariantMap{{"itemId", i.id},
                            {"code", i.code},
                            {"description", i.description},
                            {"unit", i.unit},
                            {"material", double(i.material)},
                            {"labor", double(i.labor)},
                            {"equipment", double(i.equipment)},
                            {"waste", i.waste},
                            {"unitCost", double(i.unitCost())},
                            {"division", i.division()},
                            {"divisionName", divisionName(i.division())},
                            {"assemblies", uses.value(i.id)}};
    return list;
}

QVariantList Backend::assemblies() const {
    QVariantList list;
    for (const auto &a : m_book.assemblies) {
        QVariantList components;
        for (int n = 0; n < a.components.size(); ++n) {
            const Component &c = a.components[n];
            const PriceItem *i = m_book.item(c.itemId);
            components << QVariantMap{{"index", n},
                                      {"itemId", c.itemId},
                                      {"code", i ? i->code : QString()},
                                      {"description", i ? i->description : QString()},
                                      {"unit", i ? i->unit : QString()},
                                      {"factor", c.factor},
                                      {"waste", i ? i->waste : 0.0},
                                      {"cost", i ? c.factor * double(i->unitCost()) : 0.0},
                                      {"missing", i == nullptr}};
        }
        list << QVariantMap{{"assemblyId", a.id},
                            {"code", a.code},
                            {"name", a.name},
                            {"unit", a.unit},
                            {"unitCost", double(m_book.assemblyUnitCost(a))},
                            {"componentCount", int(a.components.size())},
                            {"components", components}};
    }
    return list;
}

int Backend::staleCount() const { return isOpen() ? int(staleSources(m_estimate, m_book).size()) : 0; }

bool Backend::unexported() const {
    const bool hasBid = isOpen() && (!m_estimate.lines.isEmpty() || !m_estimate.allowances.isEmpty() ||
                                     !m_estimate.alternates.isEmpty());
    if (!hasBid)
        return false;
    // A digest covers notes, parties, and accepted alternates. A file exported
    // before digests existed is compared by the base total, as it was then.
    if (!m_estimate.exportedDigest.isEmpty())
        return exportFingerprint(m_estimate, m_costing) != m_estimate.exportedDigest;
    return m_costing.total != m_estimate.exportedTotal;
}

void Backend::recompute() {
    m_costing = costEstimate(m_estimate);
    if (m_selectedLine && !m_estimate.line(m_selectedLine))
        m_selectedLine = 0;
    if (!m_selectedItem.isEmpty() && !m_book.item(m_selectedItem))
        m_selectedItem.clear();
    if (!m_selectedAssembly.isEmpty() && !m_book.assembly(m_selectedAssembly))
        m_selectedAssembly = m_book.assemblies.isEmpty() ? QString() : m_book.assemblies.first().id;
    if (m_selectedAssembly.isEmpty() && !m_book.assemblies.isEmpty())
        m_selectedAssembly = m_book.assemblies.first().id;
    emit dataChanged();
    emit selectionChanged();
}

// Changes and history.

Backend::State Backend::state() const { return {m_estimate.toJson(), m_book.toJson()}; }

void Backend::restore(const State &s) {
    if (isOpen())
        m_estimate = Estimate::fromJson(s.estimate);
    m_book = PriceBook::fromJson(s.book);
}

bool Backend::save(const State &before) {
    const State after = state();
    QString error;
    if (isOpen() && after.estimate != before.estimate && !writeJsonFile(m_path, after.estimate, &error))
        return reject(error);
    if (after.book != before.book) {
        if (m_bookBroken)
            return reject(tr("The price book could not be read when Mortar started, so it is not written over."));
        QDir().mkpath(QFileInfo(m_bookPath).absolutePath());
        if (!writeJsonFile(m_bookPath, after.book, &error))
            return reject(error);
    }
    return true;
}

bool Backend::reject(const QString &message) {
    setError(message);
    return false;
}

bool Backend::needEstimate() { return isOpen() || reject(tr("Open an estimate first.")); }

bool Backend::needBook() {
    return !m_bookBroken ||
           reject(tr("The price book at %1 could not be read, so it can't be changed until the file is fixed or moved "
                     "away.").arg(m_bookPath));
}

bool Backend::change(const std::function<bool()> &work) {
    const State before = state();
    m_error.clear();
    const bool worked = work();
    if (!worked || !save(before)) {
        restore(before);
        // A save that failed halfway may have written one file of the two;
        // that one is put back too.
        if (worked) {
            QString ignored;
            if (isOpen())
                writeJsonFile(m_path, before.estimate, &ignored);
            if (!m_bookBroken && QFileInfo::exists(m_bookPath))
                writeJsonFile(m_bookPath, before.book, &ignored);
        }
        emit errorChanged();
        recompute();
        return false;
    }
    const State after = state();
    if (after.estimate != before.estimate || after.book != before.book) {
        m_undo.append({before, after});
        while (m_undo.size() > UndoLimit)
            m_undo.removeFirst();
        m_redo.clear();
        emit historyChanged();
    }
    clearError();
    recompute();
    return true;
}

void Backend::undo() {
    if (m_undo.isEmpty())
        return;
    const auto step = m_undo.takeLast();
    const State current = state();
    restore(step.first);
    if (!save(current)) {
        restore(current);
        m_undo.append(step);
        return;
    }
    m_redo.append(step);
    emit historyChanged();
    recompute();
}

void Backend::redo() {
    if (m_redo.isEmpty())
        return;
    const auto step = m_redo.takeLast();
    const State current = state();
    restore(step.second);
    if (!save(current)) {
        restore(current);
        m_redo.append(step);
        return;
    }
    m_undo.append(step);
    emit historyChanged();
    recompute();
}

void Backend::updateEstimateFor(const QStringList &itemIds, const QStringList &assemblyIds) {
    if (!isOpen())
        return;
    for (const auto &line : m_estimate.lines) {
        const QString kind = sourceKind(line.source), id = sourceId(line.source);
        bool affected = false;
        if (kind == "item") {
            affected = itemIds.contains(id);
        } else if (kind == "assembly") {
            affected = assemblyIds.contains(id);
            for (const Assembly *a : {static_cast<const Assembly *>(m_book.assembly(id)), static_cast<const Assembly *>(m_estimate.prices.assembly(id))})
                if (a)
                    for (const auto &c : a->components)
                        affected = affected || itemIds.contains(c.itemId);
        }
        if (affected)
            snapshotSource(m_estimate, m_book, line.source);
    }
}

// Estimates.

QString Backend::folder() const {
    if (isOpen())
        return QFileInfo(m_path).absolutePath();
    const QString remembered = QSettings().value("folder").toString();
    if (!remembered.isEmpty() && QDir(remembered).exists())
        return remembered;
    const QString documents = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    return QDir(documents).exists() ? documents : QDir::homePath();
}

QString Backend::suggestedPath(const QString &name) const {
    QString safe = name;
    safe.replace('/', '-');
    return folder() + "/" + safe;
}

void Backend::rememberFolder(const QString &path) { QSettings().setValue("folder", QFileInfo(path).absolutePath()); }

void Backend::newEstimate() {
    m_picker->save("new", tr("New Estimate"), suggestedPath(tr("Estimate") + ".mortar"), estimateFilter());
}

void Backend::openEstimate() { m_picker->open("open", tr("Open Estimate"), {estimateFilter()}, false, folder()); }

void Backend::importTakeoff() {
    if (needEstimate())
        m_picker->open("takeoff", tr("Import Plumb Takeoff"), {csvFilter()}, false, folder());
}

void Backend::importPriceList() {
    if (needBook())
        m_picker->open("pricelist", tr("Import Price List"), {csvFilter()}, false, folder());
}

void Backend::exportBid() {
    if (!needEstimate())
        return;
    const QString name = m_estimate.info.name.isEmpty() ? tr("Estimate") : m_estimate.info.name;
    m_picker->save("bid", tr("Export Bid"), suggestedPath(tr("%1 bid").arg(name) + ".pdf"),
                   {tr("PDF document"), {"*.pdf"}, {"application/pdf"}});
}

void Backend::exportScheduleOfValues() {
    if (!needEstimate())
        return;
    const QString name = m_estimate.info.name.isEmpty() ? tr("Estimate") : m_estimate.info.name;
    m_picker->save("sov", tr("Export Schedule of Values"),
                   suggestedPath(tr("%1 schedule of values").arg(name) + ".csv"), csvFilter());
}

void Backend::pickerSelected(const QString &purpose, const QList<QUrl> &urls) {
    if (urls.isEmpty())
        return;
    const QString path = urls.first().toLocalFile();
    if (purpose == "new")
        createEstimateAt(path);
    else if (purpose == "open")
        openEstimateAt(path);
    else if (purpose == "takeoff")
        importTakeoffFrom(path);
    else if (purpose == "pricelist")
        importPriceListFrom(path);
    else if (purpose == "bid")
        exportBidTo(path.endsWith(".pdf", Qt::CaseInsensitive) ? path : path + ".pdf");
    else if (purpose == "sov")
        exportScheduleOfValuesTo(path.endsWith(".csv", Qt::CaseInsensitive) ? path : path + ".csv");
}

bool Backend::createEstimateAt(const QString &chosen, bool remember) {
    QString path = chosen;
    if (!path.endsWith(".mortar", Qt::CaseInsensitive))
        path += ".mortar";
    if (QFileInfo::exists(path))
        return reject(tr("%1 already exists. Open it, or choose a new name.").arg(path));
    Estimate fresh;
    fresh.info.name = QFileInfo(path).completeBaseName();
    const QString symbol = QLocale().currencySymbol(QLocale::CurrencySymbol);
    fresh.info.currency = symbol.isEmpty() ? "$" : symbol;
    fresh.info.bidDate = QDate::currentDate();
    QString error;
    if (!writeJsonFile(path, fresh.toJson(), &error))
        return reject(error);
    return openEstimateAt(path, remember);
}

bool Backend::openEstimateAt(const QString &chosen, bool remember) {
    const QString path = QFileInfo(chosen).absoluteFilePath();
    QJsonObject object;
    QString error;
    if (!readJsonFile(path, &object, &error))
        return reject(error);
    if (object.value("format").toString() != "mortar-estimate")
        return reject(tr("%1 is not a Mortar estimate.").arg(path));
    m_estimate = Estimate::fromJson(object);
    m_path = path;
    m_undo.clear();
    m_redo.clear();
    m_selectedLine = m_estimate.lines.isEmpty() ? 0 : m_estimate.lines.first().id;
    m_lastExport.clear();
    cancelImport();
    if (remember) {
        rememberFolder(path);
        QSettings().setValue("lastEstimate", path);
    }
    clearError();
    emit historyChanged();
    emit estimateChanged();
    recompute();
    return true;
}

void Backend::reopenLastEstimate() {
    const QString last = QSettings().value("lastEstimate").toString();
    if (!last.isEmpty() && QFileInfo(last).isFile())
        openEstimateAt(last);
}

bool Backend::setInfo(const QString &field, const QVariant &value) {
    if (!needEstimate())
        return false;
    const QString text = field == "notes" ? value.toString() : value.toString().trimmed();
    return change([&] {
        EstimateInfo &info = m_estimate.info;
        if (field == "name") info.name = text;
        else if (field == "location") info.location = text;
        else if (field == "client") info.client = text;
        else if (field == "contractor") info.contractor = text;
        else if (field == "estimator") info.estimator = text;
        else if (field == "currency") info.currency = text;
        else if (field == "notes") info.notes = text;
        else if (field == "bidDate") info.bidDate = toDate(value);
        else if (field == "showMarkups") m_estimate.showMarkups = value.toBool();
        else if (field == "overhead" || field == "profit") {
            double percent = 0;
            if (!parsePercent(text, &percent, 500))
                return reject(tr("“%1” is not a percentage. Type a number like 10 or 12.5.").arg(text));
            (field == "overhead" ? m_estimate.overhead : m_estimate.profit) = percent;
        } else {
            return reject(tr("Unknown detail “%1”.").arg(field));
        }
        return true;
    });
}

// Lines.

int Backend::addLine() {
    if (!needEstimate())
        return 0;
    int id = 0;
    change([&] {
        EstimateLine line;
        line.id = id = m_estimate.nextId++;
        // A line added after the selected one lands right below it.
        int at = m_estimate.lines.size();
        for (int i = 0; i < m_estimate.lines.size(); ++i)
            if (m_estimate.lines[i].id == m_selectedLine)
                at = i + 1;
        m_estimate.lines.insert(at, line);
        return true;
    });
    if (id) {
        selectLine(id);
        emit lineAdded(id);
    }
    return id;
}

bool Backend::setLineField(int id, const QString &field, const QString &value) {
    if (!needEstimate())
        return false;
    if (!m_estimate.line(id))
        return reject(tr("That line is no longer in the estimate."));
    const QString text = value.trimmed();
    return change([&] {
        EstimateLine *line = m_estimate.line(id);
        if (field == "description") {
            line->description = text;
        } else if (field == "unit") {
            line->unit = text;
        } else if (field == "quantity") {
            double quantity = 0;
            if (text.isEmpty())
                quantity = 0;
            else if (!parseNumber(text, &quantity) || !std::isfinite(quantity) || quantity < 0)
                return reject(tr("“%1” is not a quantity.").arg(text));
            line->quantity = quantity;
        } else if (field == "waste") {
            double waste = -1;
            if (!text.isEmpty() && !parsePercent(text, &waste))
                return reject(tr("“%1” is not a waste percent.").arg(text));
            line->waste = waste;
        } else {
            return reject(tr("Unknown line field “%1”.").arg(field));
        }
        return true;
    });
}

bool Backend::setLineSource(int id, const QString &source) {
    if (!needEstimate())
        return false;
    if (!m_estimate.line(id))
        return reject(tr("That line is no longer in the estimate."));
    if (!source.isEmpty() && !m_book.hasSource(source))
        return reject(tr("That price entry is no longer in the price book."));
    return change([&] {
        EstimateLine *line = m_estimate.line(id);
        line->source = source;
        if (!source.isEmpty()) {
            snapshotSource(m_estimate, m_book, source);
            if (line->unit.isEmpty())
                line->unit = m_book.sourceUnit(source);
            if (line->description.isEmpty())
                line->description = m_book.sourceName(source);
            // Remembered for the next takeoff with an item of the same name.
            if (line->fromTakeoff && !m_bookBroken)
                m_book.takeoffNames.insert(takeoffKey(line->description), source);
        }
        pruneUnusedPrices(m_estimate);
        return true;
    });
}

bool Backend::removeLine(int id) {
    if (!needEstimate() || !m_estimate.line(id))
        return false;
    int index = 0;
    for (int i = 0; i < m_estimate.lines.size(); ++i)
        if (m_estimate.lines[i].id == id)
            index = i;
    const bool done = change([&] {
        m_estimate.lines.removeAt(index);
        pruneUnusedPrices(m_estimate);
        return true;
    });
    if (done && !m_estimate.lines.isEmpty())
        selectLine(m_estimate.lines[std::min<int>(index, m_estimate.lines.size() - 1)].id);
    return done;
}

int Backend::addAllowance() {
    if (!needEstimate())
        return 0;
    int id = 0;
    change([&] {
        Allowance a;
        a.id = id = m_estimate.nextId++;
        m_estimate.allowances.append(a);
        return true;
    });
    if (id)
        emit allowanceAdded(id);
    return id;
}

bool Backend::setAllowanceField(int id, const QString &field, const QString &value) {
    if (!needEstimate())
        return false;
    if (!m_estimate.allowance(id))
        return reject(tr("That allowance is no longer in the estimate."));
    const QString text = value.trimmed();
    return change([&] {
        Allowance *a = m_estimate.allowance(id);
        if (field == "description") {
            a->description = text;
        } else if (field == "division") {
            // "9", "09", or "09 71 00" all mean division 09.
            const QString first = text.section(' ', 0, 0);
            bool ok = false;
            const int number = first.left(2).toInt(&ok);
            ok = ok && (first.size() <= 2 || first.size() == 6) && number >= 0 && number <= 49;
            if (!text.isEmpty() && !ok)
                return reject(tr("“%1” is not a CSI division.").arg(text));
            a->division = text.isEmpty() ? QString() : QString("%1").arg(number, 2, 10, QChar('0'));
        } else if (field == "amount") {
            Cents amount = 0;
            if (!text.isEmpty() && (!parseMoney(text, &amount) || amount < 0))
                return reject(tr("“%1” is not an amount.").arg(text));
            a->amount = amount;
        } else {
            return reject(tr("Unknown allowance field “%1”.").arg(field));
        }
        return true;
    });
}

bool Backend::removeAllowance(int id) {
    if (!needEstimate() || !m_estimate.allowance(id))
        return false;
    return change([&] {
        m_estimate.allowances.removeIf([&](const Allowance &a) { return a.id == id; });
        return true;
    });
}

int Backend::addAlternate() {
    if (!needEstimate())
        return 0;
    int id = 0;
    change([&] {
        Alternate a;
        a.id = id = m_estimate.nextId++;
        m_estimate.alternates.append(a);
        return true;
    });
    if (id)
        emit alternateAdded(id);
    return id;
}

bool Backend::setAlternateField(int id, const QString &field, const QString &value) {
    if (!needEstimate())
        return false;
    if (!m_estimate.alternate(id))
        return reject(tr("That alternate is no longer in the estimate."));
    const QString text = value.trimmed();
    return change([&] {
        Alternate *a = m_estimate.alternate(id);
        if (field == "description") {
            a->description = text;
        } else if (field == "amount") {
            // A deduct is written with a minus sign or in parentheses.
            Cents amount = 0;
            if (!text.isEmpty() && !parseMoney(text, &amount))
                return reject(tr("“%1” is not an amount.").arg(text));
            a->amount = amount;
        } else if (field == "accepted") {
            const QString answer = text.toLower();
            if (answer == "yes" || answer == "true" || answer == "1")
                a->accepted = true;
            else if (answer == "no" || answer == "false" || answer == "0")
                a->accepted = false;
            else
                return reject(tr("Accepted is yes or no, not “%1”.").arg(text));
        } else {
            return reject(tr("Unknown alternate field “%1”.").arg(field));
        }
        return true;
    });
}

bool Backend::removeAlternate(int id) {
    if (!needEstimate() || !m_estimate.alternate(id))
        return false;
    return change([&] {
        m_estimate.alternates.removeIf([&](const Alternate &a) { return a.id == id; });
        return true;
    });
}

bool Backend::moveLine(int id, int step) {
    if (!needEstimate())
        return false;
    for (int i = 0; i < m_estimate.lines.size(); ++i)
        if (m_estimate.lines[i].id == id) {
            const int to = std::clamp<int>(i + step, 0, m_estimate.lines.size() - 1);
            if (to == i)
                return false;
            return change([&] {
                m_estimate.lines.move(i, to);
                return true;
            });
        }
    return false;
}

bool Backend::refreshPrices() {
    if (!needEstimate())
        return false;
    const int stale = staleCount();
    const bool done = change([&] {
        ::refreshPrices(m_estimate, m_book);
        return true;
    });
    if (done && stale > 0)
        setNotice(tr("%n price entries updated from the price book.", "", stale));
    return done;
}

// Price items.

QString Backend::addItem() {
    if (!needBook())
        return {};
    QString id;
    change([&] {
        PriceItem item;
        item.id = id = newId();
        // Starts in the selected item's division and unit, as items are
        // usually entered a section at a time.
        if (const PriceItem *near = m_book.item(m_selectedItem)) {
            item.code = near->division().isEmpty() ? QString() : near->division() + " ";
            item.unit = near->unit;
        }
        int at = m_book.items.size();
        for (int i = 0; i < m_book.items.size(); ++i)
            if (m_book.items[i].id == m_selectedItem)
                at = i + 1;
        m_book.items.insert(at, item);
        return true;
    });
    if (!id.isEmpty()) {
        selectItem(id);
        emit itemAdded(id);
    }
    return id;
}

bool Backend::setItemField(const QString &id, const QString &field, const QString &value) {
    if (!needBook())
        return false;
    if (!m_book.item(id))
        return reject(tr("That item is no longer in the price book."));
    const QString text = value.trimmed();
    return change([&] {
        PriceItem *item = m_book.item(id);
        if (field == "code") item->code = text;
        else if (field == "description") item->description = text;
        else if (field == "unit") item->unit = text;
        else if (field == "material" || field == "labor" || field == "equipment") {
            Cents amount = 0;
            if (!text.isEmpty() && (!parseMoney(text, &amount) || amount < 0))
                return reject(tr("“%1” is not a cost.").arg(text));
            (field == "material" ? item->material : field == "labor" ? item->labor : item->equipment) = amount;
        } else if (field == "waste") {
            double waste = 0;
            if (!text.isEmpty() && !parsePercent(text, &waste))
                return reject(tr("“%1” is not a waste percent.").arg(text));
            item->waste = waste;
        } else {
            return reject(tr("Unknown item field “%1”.").arg(field));
        }
        updateEstimateFor({id}, {});
        return true;
    });
}

int Backend::itemUses(const QString &id) const {
    int uses = 0;
    for (const auto &a : m_book.assemblies)
        for (const auto &c : a.components)
            uses += c.itemId == id;
    return uses;
}

bool Backend::removeItem(const QString &id) {
    if (!needBook() || !m_book.item(id))
        return false;
    int index = 0;
    for (int i = 0; i < m_book.items.size(); ++i)
        if (m_book.items[i].id == id)
            index = i;
    // Assemblies in the price book drop the item. Estimates keep the copy they
    // were priced with, including the one open now: taking the change is U,
    // the same as any other price-book edit the person has not accepted.
    const bool done = change([&] {
        m_book.items.removeAt(index);
        for (auto &a : m_book.assemblies)
            a.components.erase(std::remove_if(a.components.begin(), a.components.end(),
                                              [&](const Component &c) { return c.itemId == id; }),
                               a.components.end());
        return true;
    });
    if (done && !m_book.items.isEmpty())
        selectItem(m_book.items[std::min<int>(index, m_book.items.size() - 1)].id);
    return done;
}

// Assemblies.

QString Backend::addAssembly() {
    if (!needBook())
        return {};
    QString id;
    change([&] {
        Assembly a;
        a.id = id = newId();
        a.name = tr("New assembly");
        m_book.assemblies.append(a);
        return true;
    });
    if (!id.isEmpty()) {
        selectAssembly(id);
        emit assemblyAdded(id);
    }
    return id;
}

bool Backend::setAssemblyField(const QString &id, const QString &field, const QString &value) {
    if (!needBook())
        return false;
    if (!m_book.assembly(id))
        return reject(tr("That assembly is no longer in the price book."));
    const QString text = value.trimmed();
    return change([&] {
        Assembly *a = m_book.assembly(id);
        if (field == "code") a->code = text;
        else if (field == "name") a->name = text;
        else if (field == "unit") a->unit = text;
        else return reject(tr("Unknown assembly field “%1”.").arg(field));
        updateEstimateFor({}, {id});
        return true;
    });
}

bool Backend::removeAssembly(const QString &id) {
    if (!needBook() || !m_book.assembly(id))
        return false;
    return change([&] {
        m_book.assemblies.erase(std::remove_if(m_book.assemblies.begin(), m_book.assemblies.end(),
                                               [&](const Assembly &a) { return a.id == id; }),
                                m_book.assemblies.end());
        return true;
    });
}

bool Backend::addComponent(const QString &assemblyId, const QString &itemId) {
    if (!needBook())
        return false;
    if (!m_book.assembly(assemblyId) || !m_book.item(itemId))
        return reject(tr("That assembly or item is no longer in the price book."));
    return change([&] {
        m_book.assembly(assemblyId)->components.append({itemId, 1});
        updateEstimateFor({}, {assemblyId});
        return true;
    });
}

bool Backend::setComponentItem(const QString &assemblyId, int index, const QString &itemId) {
    if (!needBook())
        return false;
    Assembly *a = m_book.assembly(assemblyId);
    if (!a || index < 0 || index >= a->components.size() || !m_book.item(itemId))
        return reject(tr("That assembly or item is no longer in the price book."));
    return change([&] {
        m_book.assembly(assemblyId)->components[index].itemId = itemId;
        updateEstimateFor({}, {assemblyId});
        return true;
    });
}

bool Backend::setComponentFactor(const QString &assemblyId, int index, const QString &text) {
    if (!needBook())
        return false;
    Assembly *a = m_book.assembly(assemblyId);
    if (!a || index < 0 || index >= a->components.size())
        return reject(tr("That assembly is no longer in the price book."));
    double factor = 0;
    if (!parseNumber(text, &factor) || !std::isfinite(factor) || factor < 0)
        return reject(tr("“%1” is not a quantity.").arg(text.trimmed()));
    return change([&] {
        m_book.assembly(assemblyId)->components[index].factor = factor;
        updateEstimateFor({}, {assemblyId});
        return true;
    });
}

bool Backend::removeComponent(const QString &assemblyId, int index) {
    if (!needBook())
        return false;
    Assembly *a = m_book.assembly(assemblyId);
    if (!a || index < 0 || index >= a->components.size())
        return false;
    return change([&] {
        m_book.assembly(assemblyId)->components.removeAt(index);
        updateEstimateFor({}, {assemblyId});
        return true;
    });
}

QVariantList Backend::sources(const QString &filter, bool itemsOnly) const {
    const QStringList words = filter.simplified().toLower().split(' ', Qt::SkipEmptyParts);
    struct Match {
        int rank;
        QVariantMap entry;
    };
    QList<Match> matches;
    auto consider = [&](const QString &source, const QString &kind, const QString &code, const QString &name,
                        const QString &unit, Cents cost) {
        const QString haystack = (code + " " + name + " " + unit).toLower();
        for (const QString &w : words)
            if (!haystack.contains(w))
                return;
        // Names that start with what was typed come first, then assemblies.
        int rank = 2;
        if (!words.isEmpty() && (name.toLower().startsWith(words.first()) || code.toLower().startsWith(words.first())))
            rank = 0;
        else if (kind == "assembly")
            rank = 1;
        matches.append({rank, QVariantMap{{"source", source},
                                          {"kind", kind},
                                          {"code", code},
                                          {"name", name},
                                          {"unit", unit},
                                          {"cost", double(cost)}}});
    };
    if (!itemsOnly)
        for (const auto &a : m_book.assemblies)
            consider("assembly:" + a.id, "assembly", a.code, a.name, a.unit, m_book.assemblyUnitCost(a));
    for (const auto &i : m_book.items)
        consider("item:" + i.id, "item", i.code, i.description, i.unit, i.unitCost());
    std::stable_sort(matches.begin(), matches.end(), [](const Match &a, const Match &b) { return a.rank < b.rank; });
    QVariantList list;
    for (const auto &m : matches)
        list << m.entry;
    return list;
}

// Takeoffs and price lists.

bool Backend::importTakeoffFrom(const QString &path) {
    if (!needEstimate())
        return false;
    m_takeoff = readTakeoff(path);
    if (!m_takeoff.error.isEmpty())
        return reject(m_takeoff.error);
    m_takeoffPath = path;
    m_plan = planImport(m_estimate, m_book, m_takeoff);
    QVariantList rows;
    for (const auto &r : m_plan.rows)
        rows << QVariantMap{{"action", int(r.action)},
                            {"name", r.row.name},
                            {"quantity", r.row.quantity},
                            {"unit", r.row.unit},
                            {"previous", r.previous},
                            {"sourceName", r.sourceName},
                            {"unscaled", r.row.unscaled}};
    m_importPreview = {{"file", QFileInfo(path).fileName()},
                       {"rows", rows},
                       {"additions", m_plan.additions},
                       {"updates", m_plan.updates},
                       {"unchanged", m_plan.unchanged},
                       {"priced", m_plan.priced},
                       {"missing", m_plan.missing},
                       {"warnings", m_takeoff.warnings}};
    rememberFolder(path);
    emit importPreviewChanged();
    return true;
}

bool Backend::applyImport() {
    if (m_importPreview.isEmpty() || !isOpen())
        return false;
    const ImportPlan plan = m_plan;
    const int before = m_estimate.lines.size();
    const bool done = change([&] {
        ::applyImport(m_estimate, m_book, plan);
        return true;
    });
    cancelImport();
    if (done) {
        if (m_estimate.lines.size() > before)
            selectLine(m_estimate.lines[before].id);
        setNotice(tr("Imported %n takeoff items.", "", plan.additions + plan.updates));
    }
    return done;
}

void Backend::cancelImport() {
    m_takeoff = {};
    m_plan = {};
    m_takeoffPath.clear();
    if (!m_importPreview.isEmpty()) {
        m_importPreview.clear();
        emit importPreviewChanged();
    }
}

bool Backend::importPriceListFrom(const QString &path) {
    if (!needBook())
        return false;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return reject(tr("Could not read %1: %2").arg(path, file.errorString()));
    const QByteArray csv = file.readAll();
    PriceListImport result;
    const bool done = change([&] {
        result = ::importPriceList(m_book, csv);
        if (!result.error.isEmpty())
            return reject(result.error);
        // Only the rows this file touched. Refreshing every item would also
        // take prices the person had not accepted with U.
        updateEstimateFor(result.changedIds, {});
        return true;
    });
    if (!done)
        return false;
    rememberFolder(path);
    QString message = tr("%n items added", "", result.added) + " · " + tr("%n updated", "", result.updated);
    if (!result.warnings.isEmpty())
        message += " · " + tr("%n rows skipped", "", result.warnings.size());
    setNotice(message);
    if (!result.warnings.isEmpty())
        setError(result.warnings.join("\n"));
    return true;
}

// Exports.

void Backend::markExported() {
    const QString digest = exportFingerprint(m_estimate, m_costing);
    if (m_estimate.exportedTotal == m_costing.total && m_estimate.exportedDigest == digest)
        return;
    // Not a change to undo: it only records what went out.
    m_estimate.exportedTotal = m_costing.total;
    m_estimate.exportedDigest = digest;
    QString error;
    if (!writeJsonFile(m_path, m_estimate.toJson(), &error))
        setError(error);
    for (auto *history : {&m_undo, &m_redo})
        for (auto &step : *history)
            for (State *s : {&step.first, &step.second})
                if (!s->estimate.isEmpty()) {
                    s->estimate.insert("exportedTotal", double(m_estimate.exportedTotal));
                    s->estimate.insert("exportedDigest", m_estimate.exportedDigest);
                }
    emit dataChanged();
}

bool Backend::exportBidTo(const QString &path) {
    if (!needEstimate())
        return false;
    if (m_costing.total <= 0)
        return reject(tr("There is nothing priced to bid yet. Price the lines from the price book first."));
    QString error;
    if (!writeBid(m_estimate, m_costing, path, &error))
        return reject(error);
    m_lastExport = path;
    markExported();
    setNotice(m_costing.unpriced > 0
                  ? tr("Saved %1. %n lines are not priced and are not in the bid.", "", m_costing.unpriced)
                        .arg(QFileInfo(path).fileName())
                  : tr("Saved %1.").arg(QFileInfo(path).fileName()));
    return true;
}

bool Backend::exportScheduleOfValuesTo(const QString &path) {
    if (!needEstimate())
        return false;
    const QList<SovLine> sov = scheduleOfValues(m_estimate, m_costing);
    if (sov.isEmpty())
        return reject(tr("There is nothing priced to schedule yet. Price the lines from the price book first."));
    QString error;
    if (!writeTextFile(path, scheduleOfValuesCsv(sov).toUtf8(), &error))
        return reject(error);
    m_lastExport = path;
    markExported();
    setNotice(tr("Saved %1 for Spire: %n lines.", "", sov.size()).arg(QFileInfo(path).fileName()));
    return true;
}

void Backend::openExport() {
    if (!m_lastExport.isEmpty())
        QDesktopServices::openUrl(QUrl::fromLocalFile(m_lastExport));
}

// Selection, messages, and formatting.

void Backend::selectLine(int id) {
    if (id == m_selectedLine || (id && !m_estimate.line(id)))
        return;
    m_selectedLine = id;
    emit selectionChanged();
}

void Backend::selectItem(const QString &id) {
    if (id == m_selectedItem || (!id.isEmpty() && !m_book.item(id)))
        return;
    m_selectedItem = id;
    emit selectionChanged();
}

void Backend::selectAssembly(const QString &id) {
    if (id == m_selectedAssembly || (!id.isEmpty() && !m_book.assembly(id)))
        return;
    m_selectedAssembly = id;
    emit selectionChanged();
}

void Backend::selectRelative(const QString &list, int step) {
    auto move = [step](const QStringList &ids, const QString &current) -> QString {
        if (ids.isEmpty())
            return {};
        const int at = ids.indexOf(current);
        if (at < 0)
            return step > 0 ? ids.first() : ids.last();
        return ids[std::clamp<int>(at + step, 0, ids.size() - 1)];
    };
    QStringList ids;
    if (list == "lines") {
        for (const auto &l : m_estimate.lines)
            ids << QString::number(l.id);
        selectLine(move(ids, QString::number(m_selectedLine)).toInt());
    } else if (list == "items") {
        for (const auto &i : m_book.items)
            ids << i.id;
        selectItem(move(ids, m_selectedItem));
    } else if (list == "assemblies") {
        for (const auto &a : m_book.assemblies)
            ids << a.id;
        selectAssembly(move(ids, m_selectedAssembly));
    }
}

void Backend::setError(const QString &message) {
    if (m_error == message)
        return;
    m_error = message;
    emit errorChanged();
}

void Backend::clearError() { setError({}); }

void Backend::setNotice(const QString &message) {
    m_notice = message;
    if (message.isEmpty())
        m_lastExport.clear();
    emit noticeChanged();
}

QString Backend::money(double cents) const { return formatMoney(std::llround(cents), m_estimate.info.currency); }

QString Backend::percent(double value) const { return formatPercent(value); }

QString Backend::quantity(double value) const { return formatQuantity(value); }

QString Backend::date(const QVariant &value) const {
    const QDate d = toDate(value);
    return d.isValid() ? QLocale().toString(d, QLocale::ShortFormat) : QString();
}

QString Backend::divisionTitle(const QString &division) const { return ::divisionTitle(division); }

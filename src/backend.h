#pragma once

#include <functional>

#include <QJsonObject>
#include <QObject>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>

#include "estimate.h"
#include "takeoff.h"

class FilePicker;

// The open estimate and the price book as QML sees them. Every change is
// written to disk as it happens, so there is never anything unsaved, and
// every change can be undone. Price book edits made while an estimate is
// open reach that estimate; other estimates keep the prices they were made
// with until they are updated.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool isOpen READ isOpen NOTIFY estimateChanged)
    Q_PROPERTY(QString estimatePath READ estimatePath NOTIFY estimateChanged)
    Q_PROPERTY(QString priceBookPath READ priceBookPath CONSTANT)
    Q_PROPERTY(QVariantMap info READ info NOTIFY dataChanged)
    Q_PROPERTY(QVariantList lines READ lines NOTIFY dataChanged)
    Q_PROPERTY(QVariantMap summary READ summary NOTIFY dataChanged)
    Q_PROPERTY(QVariantList items READ items NOTIFY dataChanged)
    Q_PROPERTY(QVariantList assemblies READ assemblies NOTIFY dataChanged)
    Q_PROPERTY(QVariantList allowances READ allowances NOTIFY dataChanged)
    Q_PROPERTY(QVariantList alternates READ alternates NOTIFY dataChanged)
    // Price entries the estimate uses that have changed in the price book.
    Q_PROPERTY(int staleCount READ staleCount NOTIFY dataChanged)
    // The bid changed since it was last exported.
    Q_PROPERTY(bool unexported READ unexported NOTIFY dataChanged)
    Q_PROPERTY(int selectedLine READ selectedLine WRITE selectLine NOTIFY selectionChanged)
    Q_PROPERTY(QString selectedItem READ selectedItem WRITE selectItem NOTIFY selectionChanged)
    Q_PROPERTY(QString selectedAssembly READ selectedAssembly WRITE selectAssembly NOTIFY selectionChanged)
    Q_PROPERTY(QVariantMap importPreview READ importPreview NOTIFY importPreviewChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY historyChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY historyChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(QString notice READ notice NOTIFY noticeChanged)
    Q_PROPERTY(QString lastExport READ lastExport NOTIFY noticeChanged)

public:
    // The price book lives in the user's data folder unless a path is given.
    explicit Backend(FilePicker *picker, const QString &priceBookPath = {}, QObject *parent = nullptr);
    ~Backend() override;

    bool isOpen() const { return !m_path.isEmpty(); }
    QString estimatePath() const { return m_path; }
    QString priceBookPath() const { return m_bookPath; }
    QVariantMap info() const;
    QVariantList lines() const;
    QVariantMap summary() const;
    QVariantList items() const;
    QVariantList assemblies() const;
    QVariantList allowances() const;
    QVariantList alternates() const;
    int staleCount() const;
    bool unexported() const;
    int selectedLine() const { return m_selectedLine; }
    QString selectedItem() const { return m_selectedItem; }
    QString selectedAssembly() const { return m_selectedAssembly; }
    QVariantMap importPreview() const { return m_importPreview; }
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    QString error() const { return m_error; }
    QString notice() const { return m_notice; }
    QString lastExport() const { return m_lastExport; }
    const Estimate &estimate() const { return m_estimate; }
    const PriceBook &priceBook() const { return m_book; }
    const Costing &costing() const { return m_costing; }
    const ImportPlan &importPlan() const { return m_plan; }

    // Pickers: each asks the desktop's file chooser, then acts on the answer.
    Q_INVOKABLE void newEstimate();
    Q_INVOKABLE void openEstimate();
    Q_INVOKABLE void importTakeoff();
    Q_INVOKABLE void importPriceList();
    Q_INVOKABLE void exportBid();
    Q_INVOKABLE void exportScheduleOfValues();

    // Remembering the estimate (to reopen it next time) is for the window;
    // commands leave the settings alone.
    Q_INVOKABLE bool createEstimateAt(const QString &path, bool remember = true);
    Q_INVOKABLE bool openEstimateAt(const QString &path, bool remember = true);
    Q_INVOKABLE void reopenLastEstimate();
    Q_INVOKABLE bool importTakeoffFrom(const QString &path);
    Q_INVOKABLE bool applyImport();
    Q_INVOKABLE void cancelImport();
    Q_INVOKABLE bool importPriceListFrom(const QString &path);
    Q_INVOKABLE bool exportBidTo(const QString &path);
    Q_INVOKABLE bool exportScheduleOfValuesTo(const QString &path);
    Q_INVOKABLE void openExport();

    // Estimate details: name, location, client, contractor, estimator,
    // bidDate, currency, notes, overhead, profit, showMarkups.
    Q_INVOKABLE bool setInfo(const QString &field, const QVariant &value);

    // Lines: description, quantity, unit, waste. Values typed by hand come
    // in as text and are read the way the person wrote them; an empty waste
    // goes back to each item's own.
    Q_INVOKABLE int addLine();
    Q_INVOKABLE bool setLineField(int id, const QString &field, const QString &value);
    // Prices a line as "item:<id>" or "assembly:<id>", or clears it with "".
    Q_INVOKABLE bool setLineSource(int id, const QString &source);
    Q_INVOKABLE bool removeLine(int id);
    Q_INVOKABLE bool moveLine(int id, int step);
    // Takes the price book's current prices for every line.
    Q_INVOKABLE bool refreshPrices();

    // Allowances: description, division, amount. Alternates: description,
    // amount (below zero for a deduct), accepted ("yes" or "no").
    Q_INVOKABLE int addAllowance();
    Q_INVOKABLE bool setAllowanceField(int id, const QString &field, const QString &value);
    Q_INVOKABLE bool removeAllowance(int id);
    Q_INVOKABLE int addAlternate();
    Q_INVOKABLE bool setAlternateField(int id, const QString &field, const QString &value);
    Q_INVOKABLE bool removeAlternate(int id);

    // Price items: code, description, unit, material, labor, equipment, waste.
    Q_INVOKABLE QString addItem();
    Q_INVOKABLE bool setItemField(const QString &id, const QString &field, const QString &value);
    Q_INVOKABLE bool removeItem(const QString &id);
    // How many assemblies and lines of the open estimate use the item.
    Q_INVOKABLE int itemUses(const QString &id) const;

    // Assemblies: code, name, unit; and their components.
    Q_INVOKABLE QString addAssembly();
    Q_INVOKABLE bool setAssemblyField(const QString &id, const QString &field, const QString &value);
    Q_INVOKABLE bool removeAssembly(const QString &id);
    Q_INVOKABLE bool addComponent(const QString &assemblyId, const QString &itemId);
    Q_INVOKABLE bool setComponentItem(const QString &assemblyId, int index, const QString &itemId);
    Q_INVOKABLE bool setComponentFactor(const QString &assemblyId, int index, const QString &factor);
    Q_INVOKABLE bool removeComponent(const QString &assemblyId, int index);

    // The price entries to choose from, best matches first; every word of
    // the filter must appear in the code, name, or unit.
    Q_INVOKABLE QVariantList sources(const QString &filter, bool itemsOnly = false) const;

    Q_INVOKABLE void selectLine(int id);
    Q_INVOKABLE void selectItem(const QString &id);
    Q_INVOKABLE void selectAssembly(const QString &id);
    // Moves the selection in "lines", "items", or "assemblies".
    Q_INVOKABLE void selectRelative(const QString &list, int step);
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void clearError();
    Q_INVOKABLE void clearNotice() { setNotice({}); }

    // Formatting for QML, in the language's own way.
    Q_INVOKABLE QString money(double cents) const;
    Q_INVOKABLE QString percent(double value) const;
    Q_INVOKABLE QString quantity(double value) const;
    Q_INVOKABLE QString date(const QVariant &value) const;
    Q_INVOKABLE QString divisionTitle(const QString &division) const;

signals:
    void estimateChanged();
    void dataChanged();
    void selectionChanged();
    void importPreviewChanged();
    void historyChanged();
    void errorChanged();
    void noticeChanged();
    // Asks QML to start editing something just added.
    void lineAdded(int id);
    void itemAdded(const QString &id);
    void assemblyAdded(const QString &id);
    void allowanceAdded(int id);
    void alternateAdded(int id);

private:
    struct State {
        QJsonObject estimate;
        QJsonObject book;
    };

    // Runs one change as a single undoable step and saves it; false (with the
    // reason shown) when it could not be made, leaving everything as it was.
    bool change(const std::function<bool()> &work);
    bool reject(const QString &message);
    bool needEstimate();
    bool needBook();
    State state() const;
    void restore(const State &state);
    bool save(const State &before);
    // Copies the price book's new prices for these entries into the open
    // estimate, wherever its lines use them.
    void updateEstimateFor(const QStringList &itemIds, const QStringList &assemblyIds);
    void pickerSelected(const QString &purpose, const QList<QUrl> &urls);
    void setError(const QString &message);
    void setNotice(const QString &message);
    void recompute();
    void markExported();
    QString folder() const;
    QString suggestedPath(const QString &name) const;
    void rememberFolder(const QString &path);
    void loadBook();

    FilePicker *m_picker;
    QString m_path;
    QString m_bookPath;
    // A price book that could not be read is never written over.
    bool m_bookBroken = false;
    Estimate m_estimate;
    PriceBook m_book;
    Costing m_costing;
    int m_selectedLine = 0;
    QString m_selectedItem;
    QString m_selectedAssembly;
    QList<QPair<State, State>> m_undo;
    QList<QPair<State, State>> m_redo;
    Takeoff m_takeoff;
    ImportPlan m_plan;
    QString m_takeoffPath;
    QVariantMap m_importPreview;
    QString m_error;
    QString m_notice;
    QString m_lastExport;
};

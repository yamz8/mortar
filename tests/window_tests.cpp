#include <QDir>
#include <QFile>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "fakepicker.h"
#include "theme.h"
#include "translator.h"

// The real window, offscreen, on an estimate with a priced partition line
// and an unpriced door line, in a language of the test's choosing.
struct Window {
    QTemporaryDir dir;
    Translator *translator = nullptr;
    Theme *theme = nullptr;
    FakePicker picker;
    Backend *backend = nullptr;
    QQmlApplicationEngine *engine = nullptr;
    QQuickWindow *window = nullptr;
    QString board, door;
    int partitions = 0, doors = 0;

    explicit Window(const QByteArray &language = "en") {
        QFile file(dir.filePath("language"));
        if (!file.open(QIODevice::WriteOnly) || file.write(language) != language.size())
            qFatal("could not write the test language file");
        file.close();
        translator = new Translator(dir.filePath("language"));
        QCoreApplication::installTranslator(translator);
        theme = new Theme(dir.path());
        backend = new Backend(&picker, dir.filePath("book.json"));

        board = backend->addItem();
        backend->setItemField(board, "code", "09 21 16");
        backend->setItemField(board, "description", "Gypsum board 5/8");
        backend->setItemField(board, "unit", "SF");
        backend->setItemField(board, "material", "0.62");
        backend->setItemField(board, "labor", "0.95");
        door = backend->addItem();
        backend->setItemField(door, "code", "08 14 16");
        backend->setItemField(door, "description", "Flush wood door");
        backend->setItemField(door, "unit", "EA");
        backend->setItemField(door, "material", "420");

        backend->createEstimateAt(dir.filePath("job.mortar"), false);
        backend->setInfo("name", "Harbor Street");
        partitions = backend->addLine();
        backend->setLineField(partitions, "description", "Partitions");
        backend->setLineField(partitions, "quantity", "1000");
        backend->setLineField(partitions, "unit", "SF");
        backend->setLineSource(partitions, "item:" + board);
        doors = backend->addLine();
        backend->setLineField(doors, "description", "Doors");
        backend->setLineField(doors, "quantity", "6");
        backend->setLineField(doors, "unit", "EA");
        backend->selectLine(0);
        backend->clearNotice();

        engine = new QQmlApplicationEngine;
        QObject::connect(translator, &Translator::changed, engine, &QQmlEngine::retranslate);
        engine->rootContext()->setContextProperty("translator", translator);
        engine->rootContext()->setContextProperty("theme", theme);
        engine->rootContext()->setContextProperty("backend", backend);
        engine->load(QUrl("qrc:/Main.qml"));
        window = qobject_cast<QQuickWindow *>(engine->rootObjects().value(0));
        if (window) {
            window->resize(1440, 880);
            if (!QTest::qWaitForWindowExposed(window))
                qWarning("the test window was not exposed");
            QTest::qWait(100);
        }
    }
    ~Window() {
        delete engine;
        delete backend;
        delete theme;
        QCoreApplication::removeTranslator(translator);
        delete translator;
    }

    // Delegates and popups sit in the visual item tree but not always under
    // the window as QObjects, so walk the items; only visible ones count.
    static QQuickItem *search(QQuickItem *item, const QString &name) {
        if (item->objectName() == name && item->isVisible())
            return item;
        for (auto *child : item->childItems())
            if (auto *found = search(child, name))
                return found;
        return nullptr;
    }
    QQuickItem *find(const QString &name) const { return search(window->contentItem(), name); }
    QPoint center(QQuickItem *item) const { return item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint(); }
    void settle() { QTest::qWait(100); }
    void click(const QPoint &point) { QTest::mouseClick(window, Qt::LeftButton, {}, point); }
    void type(const QByteArray &text) {
        for (char c : text)
            QTest::keyClick(window, c);
    }
    void key(Qt::Key key, Qt::KeyboardModifiers modifiers = {}) { QTest::keyClick(window, key, modifiers); }
    QString text(const QString &name) const {
        QQuickItem *item = find(name);
        return item ? item->property("text").toString() : QString();
    }
};

class WindowTests : public QObject {
    Q_OBJECT

private slots:
    void init() { QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates)); }

    void showsTheBidTotal()
    {
        Window w;
        QVERIFY(w.window);
        // 1,000 SF at $1.57, 10% overhead, then 10% profit.
        QTRY_COMPARE(w.text("bidTotal"), QString("$1,899.70"));
        QVERIFY(w.find("row0"));
        QVERIFY(w.find("row1"));
        QVERIFY(w.text("estimateHint").contains("1 line is not priced"));
    }

    void spaceEditsTheQuantityAndEnterMovesDown()
    {
        Window w;
        QVERIFY(w.window);
        w.key(Qt::Key_J);
        QCOMPARE(w.backend->selectedLine(), w.partitions);
        w.key(Qt::Key_Space);
        QTRY_VERIFY(w.find("cellEditor"));
        w.type("1200");
        w.key(Qt::Key_Return);
        QTRY_COMPARE(w.backend->estimate().line(w.partitions)->quantity, 1200.0);
        // The editor moved down to the doors' quantity.
        QTRY_VERIFY(w.find("cellEditor"));
        QCOMPARE(w.backend->selectedLine(), w.doors);
        w.key(Qt::Key_Escape);
        QTRY_VERIFY(!w.find("cellEditor"));
        QCOMPARE(w.backend->estimate().line(w.doors)->quantity, 6.0);
    }

    void pricesALineFromThePicker()
    {
        Window w;
        QVERIFY(w.window);
        w.backend->selectLine(w.doors);
        w.settle();
        // An unpriced line's main action is to price it.
        w.key(Qt::Key_Space);
        QTRY_VERIFY(w.find("sourceFilter"));
        w.type("door");
        w.settle();
        w.key(Qt::Key_Return);
        QTRY_COMPARE(w.backend->estimate().line(w.doors)->source, "item:" + w.door);
        QTRY_VERIFY(!w.find("sourceFilter"));
        QCOMPARE(w.backend->costing().unpriced, 0);
    }

    void addsAnItemOnThePriceBookPage()
    {
        Window w;
        QVERIFY(w.window);
        w.key(Qt::Key_2);
        QTRY_VERIFY(w.find("itemTable"));
        w.key(Qt::Key_A);
        QTRY_VERIFY(w.find("cellEditor"));
        w.type("Metal stud");
        w.key(Qt::Key_Tab);
        w.type("LF");
        w.key(Qt::Key_Tab);
        w.type("0.85");
        w.key(Qt::Key_Return);
        QTRY_COMPARE(w.backend->priceBook().items.size(), 3);
        const PriceItem *stud = w.backend->priceBook().findItem("Metal stud");
        QVERIFY(stud);
        QCOMPARE(stud->unit, QString("LF"));
        QCOMPARE(stud->material, Cents(85));
        w.key(Qt::Key_Escape);
        w.key(Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(w.backend->priceBook().findItem("Metal stud")->material, Cents(0));
    }

    void buildsAnAssembly()
    {
        Window w;
        QVERIFY(w.window);
        w.key(Qt::Key_3);
        w.key(Qt::Key_A);
        QTRY_VERIFY(w.find("cellEditor"));
        w.type("Partition");
        w.key(Qt::Key_Return);
        w.key(Qt::Key_Escape);
        QTRY_COMPARE(w.backend->priceBook().assemblies.size(), 1);
        QCOMPARE(w.backend->priceBook().assemblies[0].name, QString("Partition"));
        w.key(Qt::Key_C);
        QTRY_VERIFY(w.find("sourceFilter"));
        w.type("gyp");
        w.settle();
        w.key(Qt::Key_Return);
        QTRY_COMPARE(w.backend->priceBook().assemblies[0].components.size(), 1);
        QVERIFY(w.find("componentTable"));
        // The chooser closes after the pick; wait until its shortcut has
        // stepped aside, then Space edits the factor.
        QQuickItem *assemblies = w.find("assembliesView");
        QVERIFY(assemblies);
        QTRY_VERIFY(assemblies->property("editingComponents").toBool());
        QTRY_VERIFY(!w.window->property("modal").toBool());
        QTRY_VERIFY(!w.window->property("typing").toBool());
        w.key(Qt::Key_Space);
        QTRY_VERIFY(w.find("cellEditor"));
        w.type("18");
        w.key(Qt::Key_Return);
        QTRY_COMPARE(w.backend->priceBook().assemblies[0].components[0].factor, 18.0);
    }

    void addsAllowancesAndAlternates()
    {
        Window w;
        QVERIFY(w.window);
        w.key(Qt::Key_4);
        QTRY_VERIFY(w.find("addAllowance"));
        // A adds an allowance and starts on its description; Tab goes on to
        // the division and the amount.
        w.key(Qt::Key_A);
        QTRY_VERIFY(w.find("cellEditor"));
        w.type("Hardware");
        w.key(Qt::Key_Tab);
        w.type("8");
        w.key(Qt::Key_Tab);
        w.type("500");
        w.key(Qt::Key_Return);
        QTRY_COMPARE(w.backend->estimate().allowances.size(), 1);
        QTRY_COMPARE(w.backend->estimate().allowances[0].amount, Cents(50000));
        QCOMPARE(w.backend->estimate().allowances[0].description, QString("Hardware"));
        QCOMPARE(w.backend->estimate().allowances[0].division, QString("08"));
        w.key(Qt::Key_Escape);
        QTRY_VERIFY(!w.find("cellEditor"));
        // Allowances are added after the markups: $1,899.70 + $500.
        QCOMPARE(w.backend->costing().total, Cents(239970));

        // Shift+A adds an alternate; an alternate has no division, so Tab
        // goes straight to its amount.
        w.key(Qt::Key_A, Qt::ShiftModifier);
        QTRY_VERIFY(w.find("cellEditor"));
        w.type("Omit paint");
        w.key(Qt::Key_Tab);
        w.type("-120");
        w.key(Qt::Key_Return);
        QTRY_COMPARE(w.backend->estimate().alternates.size(), 1);
        QTRY_COMPARE(w.backend->estimate().alternates[0].amount, Cents(-12000));
        // Enter on the last row closes the editor and keeps the row selected.
        QTRY_VERIFY(!w.find("cellEditor"));
        // X marks it accepted; the bid stays, the contract drops.
        w.key(Qt::Key_X);
        QTRY_VERIFY(w.backend->estimate().alternates[0].accepted);
        QCOMPARE(w.backend->costing().total, Cents(239970));
        QCOMPARE(w.backend->costing().contract, Cents(227970));
        w.key(Qt::Key_1);
        QTRY_COMPARE(w.text("bidTotal"), QString("$2,399.70"));
        QTRY_VERIFY(w.find("contractTotal"));
        w.key(Qt::Key_4);
        w.key(Qt::Key_Z, Qt::ControlModifier);
        QTRY_VERIFY(!w.backend->estimate().alternates[0].accepted);

        const QString out = qEnvironmentVariable("MORTAR_SCREENSHOTS");
        if (!out.isEmpty()) {
            w.key(Qt::Key_X);
            w.settle();
            w.window->grabWindow().save(out + "/extras.png");
        }
    }

    void helpListsTheShortcuts()
    {
        Window w;
        QVERIFY(w.window);
        w.type("?");
        w.settle();
        QVERIFY(w.window->property("helpVisible").toBool());
        w.key(Qt::Key_Escape);
        QTRY_VERIFY(!w.window->property("helpVisible").toBool());
    }

    void speaksDanish()
    {
        Window w("da");
        QVERIFY(w.window);
        QTRY_VERIFY(w.text("estimateHint").contains("prissat"));
        w.settle();
        const QImage shot = w.window->grabWindow();
        QVERIFY(!shot.isNull());
        const QString out = qEnvironmentVariable("MORTAR_SCREENSHOTS");
        if (!out.isEmpty())
            shot.save(out + "/danish.png");
    }

    void screenshot()
    {
        // Saved only when asked for, for the README and for looking at.
        const QString out = qEnvironmentVariable("MORTAR_SCREENSHOTS");
        if (out.isEmpty())
            QSKIP("Set MORTAR_SCREENSHOTS to a folder to save screenshots.");
        Window w;
        QVERIFY(w.window);
        w.backend->selectLine(w.partitions);
        w.settle();
        w.window->grabWindow().save(out + "/estimate.png");
        w.key(Qt::Key_2);
        w.settle();
        w.window->grabWindow().save(out + "/items.png");
    }
};

int runWindowTests(int argc, char **argv)
{
    WindowTests tests;
    return QTest::qExec(&tests, argc, argv);
}

#include "window_tests.moc"

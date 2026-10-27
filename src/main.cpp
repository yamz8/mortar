// mortar — construction estimates: a price book of items and assemblies,
// quantities from Plumb takeoffs, waste, overhead, and profit, the cost by
// CSI division, and the bid as a PDF with a schedule of values for Spire.

#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QUrl>
#include <cstdio>

#include "backend.h"
#include "cli.h"
#include "portalfilepicker.h"
#include "theme.h"
#include "translator.h"

int main(int argc, char *argv[]) {
    // Commands and help draw no window, so they must not need a display,
    // even where the desktop exports QT_QPA_PLATFORM=wayland. Bare mortar
    // prints help, as a command line tool should; launchers say mortar open.
    const bool command = argc == 1 || isCliCommand(argv[1]) || QByteArray(argv[1]).startsWith("-");
    if (command)
        qputenv("QT_QPA_PLATFORM", "offscreen");

    QGuiApplication app(argc, argv);
    app.setApplicationName("mortar");
    app.setOrganizationName("mortar");
    app.setApplicationVersion("0.1.0");

    // Matches the window to mortar.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon.
    app.setDesktopFileName("mortar");
    app.setWindowIcon(QIcon::fromTheme("mortar"));

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes. Bids written from the
    // command line use the desktop's language too.
    Translator translator;
    app.installTranslator(&translator);

    if (command) {
        const QString first = app.arguments().value(1);
        if (first == "--version" || first == "-v") {
            fprintf(stdout, "mortar %s\n", qPrintable(app.applicationVersion()));
            return 0;
        }
        if (first.startsWith("-"))
            return runCli({app.arguments().first(), "help"});
        return runCli(app.arguments());
    }

    QStringList arguments = app.arguments();
    if (arguments.value(1) == "open")
        arguments.removeAt(1);

    QQuickStyle::setStyle("Material");

    Theme theme;
    PortalFilePicker picker;
    Backend backend(&picker);

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    // An estimate named on the command line, or else the last one worked on.
    if (arguments.size() > 1)
        backend.openEstimateAt(arguments.at(1));
    else
        backend.reopenLastEstimate();

    return app.exec();
}

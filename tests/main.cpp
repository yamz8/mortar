#include <QGuiApplication>
#include <QLocale>
#include <QQuickStyle>
#include <QStandardPaths>

int runMortarTests(int argc, char **argv);
int runWindowTests(int argc, char **argv);

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    app.setOrganizationName("mortar");
    app.setApplicationName("mortar");
    // Settings (the last estimate, the last folder) go to a test location,
    // not the user's own, and numbers read the same on every machine.
    QStandardPaths::setTestModeEnabled(true);
    QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));
    QQuickStyle::setStyle("Material");
    int failed = runMortarTests(argc, argv);
    failed |= runWindowTests(argc, argv);
    return failed;
}

#include "app/Paths.h"
#include "app/Themes.h"
#include "src/GitHub.h"
#include "src/PluginPackage.h"

#include <QApplication>
#include <QDirIterator>
#include <QFont>
#include <QFontDatabase>
#include <QIcon>
#include <QQmlApplicationEngine>

int main(int argc, char *argv[])
{
    // QApplication, not QGuiApplication: the system's own file dialogs need
    // widgets; without them Qt Quick falls back to its own, which can't show
    // hidden folders like ~/.local.
    QApplication app(argc, argv);
    // Musica's name, so Paths finds Musica's folders: its plugins folder, and
    // its settings for the theme the publisher is drawn in.
    QGuiApplication::setApplicationName(QStringLiteral("Musica"));
    QGuiApplication::setApplicationDisplayName(QStringLiteral("Musica Plugin Publisher"));
    QGuiApplication::setApplicationVersion(QStringLiteral(PROJECT_VERSION));
    QGuiApplication::setDesktopFileName(QStringLiteral("musica-plugin-publisher"));
    QGuiApplication::setWindowIcon(QIcon(QStringLiteral(":/qt/qml/Musica/ui/assets/images/musica.svg")));

    // Musica's font, bundled (SIL OFL 1.1).
    QDirIterator fonts(QStringLiteral(":/qt/qml/Musica/ui/assets/fonts"), {QStringLiteral("*.ttf")});
    while (fonts.hasNext())
        QFontDatabase::addApplicationFont(fonts.next());
    QGuiApplication::setFont(QFont(QStringLiteral("Neutral Sans")));

    // Musica's look: its theme when it's a built-in one, dark otherwise (a
    // theme of the user's might be half made).
    Themes look;
    bool builtIn = false;
    for (const QVariant &t : look.themes())
        if (t.toMap().value(QStringLiteral("id")) == look.current())
            builtIn = t.toMap().value(QStringLiteral("builtIn")).toBool();
    if (!builtIn)
        look.show(look.valuesOf(QStringLiteral("dark")));

    PluginPackage package;
    GitHub github;
    package.setGitHub(&github);

    qmlRegisterSingletonInstance("Musica.Core", 1, 0, "Themes", &look);
    qmlRegisterSingletonInstance("Musica.Publisher", 1, 0, "Package", &package);
    qmlRegisterSingletonInstance("Musica.Publisher", 1, 0, "GitHub", &github);

    QQmlApplicationEngine engine;
    engine.addImageProvider(QStringLiteral("icon"), new IconProvider(&look)); // engine owns it
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(EXIT_FAILURE); }, Qt::QueuedConnection);
    engine.loadFromModule("Musica", "Main");
    return app.exec();
}

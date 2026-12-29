// display-setup — Visual display configuration tool for Omarchy and Hyprland.

#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QUrl>

#include "backend.h"
#include "cli.h"
#include "theme.h"
#include "translator.h"

int main(int argc, char *argv[]) {
    QStringList rawArgs;
    rawArgs.reserve(argc);
    for (int i = 0; i < argc; ++i)
        rawArgs.append(QString::fromLocal8Bit(argv[i]));

    const bool headless = Cli::isCliCommand(rawArgs);
    if (headless)
        qputenv("QT_QPA_PLATFORM", "offscreen");

    QGuiApplication app(argc, argv);
    app.setApplicationName("display-setup");
    app.setApplicationVersion("0.1.0");

    if (headless)
        return Cli::run(app.arguments());

    // Matches the window to display-setup.desktop so Hyprland and the launcher
    // associate the window with its icon.
    app.setDesktopFileName("display-setup");
    app.setWindowIcon(QIcon::fromTheme("display-setup"));

    QQuickStyle::setStyle("Material");

    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    Backend backend;

    QObject::connect(&app, &QGuiApplication::aboutToQuit, &backend, [&backend] {
        if (backend.pendingConfirm())
            backend.revertPreview();
    });

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    return app.exec();
}

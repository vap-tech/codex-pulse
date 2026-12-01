#define CODEX_PULSE_NO_MAIN
#include "../src/main.cpp"
#include <cstdlib>
#include <iostream>

static void check(bool ok, const char *why)
{
    if (!ok) { std::cerr << why << '\n'; std::exit(1); }
}
int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    PulseWindow window(true);
    auto *tray = window.findChild<QSystemTrayIcon *>();
    check(tray, "Find tray");
    auto click = [&](QSystemTrayIcon::ActivationReason reason) {
        QMetaObject::invokeMethod(tray, "activated", Qt::DirectConnection, Q_ARG(QSystemTrayIcon::ActivationReason, reason));
    };
    click(QSystemTrayIcon::Trigger);
    check(window.isVisible() && window.windowType() == Qt::Tool, "Primary click opens a tool panel, not an unparented Qt::Popup");
    click(QSystemTrayIcon::DoubleClick);
    check(window.isVisible(), "Double-click signal must not immediately toggle the panel closed");
    click(QSystemTrayIcon::Trigger);
    check(!window.isVisible(), "Second primary click closes panel");
    click(QSystemTrayIcon::Trigger);
    QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QCoreApplication::sendEvent(&window, &escape);
    check(!window.isVisible(), "Escape dismisses panel");
    click(QSystemTrayIcon::Trigger);
    QEvent deactivate(QEvent::WindowDeactivate);
    QCoreApplication::sendEvent(&window, &deactivate);
    app.processEvents();
    check(!window.isVisible(), "Losing focus dismisses the usage panel");
    auto *settings = window.findChild<QAction *>("openSettings");
    check(settings, "Find settings action");
    for (int attempt = 0; attempt < 2; ++attempt) {
        QTimer::singleShot(0, &window, [&] {
            check(!window.isVisible(), "Settings must not show the usage window behind them");
            QDialog *dialog = nullptr;
            for (auto *widget : app.topLevelWidgets()) {
                if (widget->objectName() == "settingsDialog") {
                    check(!dialog, "Only one settings dialog");
                    dialog = qobject_cast<QDialog *>(widget);
                }
            }
            check(dialog && dialog->isVisible() && !dialog->parentWidget(), "Settings are an independent visible window");
            settings->trigger(); // Reentrant tray action must reuse the existing dialog.
            dialog->reject();
        });
        settings->trigger();
        check(!window.isVisible(), "Closing settings must not open the usage window");
    }
    return 0;
}

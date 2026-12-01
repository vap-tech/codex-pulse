#define CODEX_PULSE_NO_MAIN
#include "../src/main.cpp"
#include <cstdlib>
#include <iostream>
#include <QWindow>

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
    if (app.arguments().contains("--native-menu")) {
        // Manual desktop regression: surface must remain mapped after its old owner hides.
        click(QSystemTrayIcon::Trigger);
        QTimer::singleShot(200, &window, [&] {
            auto *menu = tray->contextMenu();
            menu->popup(QCursor::pos());
            QTimer::singleShot(1000, &window, [&, menu] {
                check(!window.isVisible(), "Usage panel must be hidden behind context menu");
                check(menu->isVisible() && menu->windowHandle() && menu->windowHandle()->isExposed(),
                    "Context menu must remain visible and exposed on the real compositor");
                check(menu->isActiveWindow(), "Context menu must receive keyboard focus");
                QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
                QCoreApplication::sendEvent(menu, &escape);
                check(!menu->isVisible(), "Escape must dismiss the native tray menu");
                click(QSystemTrayIcon::Trigger);
                QTimer::singleShot(200, &window, [&, menu] {
                    menu->popup(QCursor::pos());
                    QTimer::singleShot(500, &window, [&, menu] {
                        check(!window.isVisible() && menu->isVisible() && menu->windowHandle()->isExposed(),
                            "Repeated panel to menu transition must keep the menu exposed");
                        menu->setActiveAction(menu->actions().first());
                        QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
                        QCoreApplication::sendEvent(menu, &enter);
                        QTimer::singleShot(200, &window, [&, menu] {
                            check(!menu->isVisible() && window.isVisible(), "Selecting Show usage closes the menu and opens usage");
                            window.hide();
                            app.exit(0);
                        });
                    });
                });
            });
        });
        return app.exec();
    }
    click(QSystemTrayIcon::Trigger);
    check(window.isVisible() && window.windowType() == Qt::Tool, "Primary click opens a tool panel, not an unparented Qt::Popup");
    auto *count = window.findChild<QLabel *>("freeResetCount");
    auto *resetDetail = window.findChild<QLabel *>("freeResetDetails");
    auto *pages = window.findChild<QTabWidget *>();
    check(pages && pages->count() == 2 && pages->currentIndex() == 0, "Tray opens on the usage tab");
    check(count && resetDetail && !count->isVisible() && !resetDetail->isVisible(), "Usage tab hides the loaded reset list");
    pages->setCurrentIndex(1);
    check(count->isVisible() && count->text() == "3 available", "Free resets tab shows the loaded count");
    check(resetDetail->isVisible() && resetDetail->text().count("Expires ") == 3 && resetDetail->text().contains(" · in "),
        "List all known expiries and emphasize the nearest one");
    click(QSystemTrayIcon::DoubleClick);
    check(window.isVisible(), "Double-click signal must not immediately toggle the panel closed");
    click(QSystemTrayIcon::Trigger);
    check(!window.isVisible(), "Second primary click closes panel");
    click(QSystemTrayIcon::Trigger);
    check(pages->currentIndex() == 0 && !resetDetail->isVisible(), "Reopening the tray returns to usage even after viewing resets");
    QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QCoreApplication::sendEvent(&window, &escape);
    check(!window.isVisible(), "Escape dismisses panel");
    click(QSystemTrayIcon::Trigger);
    QEvent deactivate(QEvent::WindowDeactivate);
    QCoreApplication::sendEvent(&window, &deactivate);
    app.processEvents();
    check(!window.isVisible(), "Losing focus dismisses the usage panel");
    click(QSystemTrayIcon::Trigger);
    auto *menu = tray->contextMenu();
    check(menu, "Find tray context menu");
    menu->popup(QPoint(300, 300));
    QCoreApplication::sendEvent(&window, &deactivate);
    app.processEvents();
    check(!window.isVisible(), "Opening the tray menu closes the usage panel");
    check(menu->isVisible(), "Closing the usage panel must not dismiss the tray menu");
    menu->hide();
    check(!menu->parentWidget(), "Tray menu is independent of the dismissible usage panel");
    auto *settings = menu->findChild<QAction *>("openSettings");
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

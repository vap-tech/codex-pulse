#include "client.h"
#include "icon.h"
#include "theme.h"
#include "localusage.h"
#include "popupplacement.h"
#ifdef HAVE_LAYER_SHELL
#include <LayerShellQt/Window>
#endif
#include <QApplication>
#include <QCloseEvent>
#include <QCommandLineParser>
#include <QCheckBox>
#include <QComboBox>
#include <QCursor>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QElapsedTimer>
#include <QFormLayout>
#include <QFrame>
#include <QLabel>
#include <QLineEdit>
#include <QJsonDocument>
#include <QMenu>
#include <QProgressBar>
#include <QPointer>
#include <QKeyEvent>
#include <QPushButton>
#include <QSettings>
#include <QScreen>
#include <QScrollArea>
#include <QSpinBox>
#include <QStandardPaths>
#include <QSystemTrayIcon>
#include <QTabWidget>
#include <QTextStream>
#include <QStringList>
#include <QVBoxLayout>
#include <QVersionNumber>
#include <QShowEvent>
#include <QHideEvent>
#include <cmath>

class PulseWindow : public QWidget {
public:
    explicit PulseWindow(bool demo) : demo(demo), client(this), tray(this)
    {
        setWindowTitle("Codex Pulse");
        setWindowIcon(pulseIcon(State::Normal, true));
        resize(520, 400);
        setMinimumWidth(420);
        auto *root = new QVBoxLayout(this);
        root->setSizeConstraint(QLayout::SetMinimumSize);
        root->setContentsMargins(28, 28, 28, 24);
        root->setSpacing(22);
        auto *header = new QHBoxLayout;
        header->setSpacing(14);
        auto *logo = new QLabel;
        logo->setPixmap(pulseIcon(State::Normal, true).pixmap(72, 72));
        header->addWidget(logo);
        auto *titles = new QVBoxLayout;
        titles->setSpacing(4);
        auto *title = new QLabel("Codex Pulse");
        auto font = title->font(); font.setPointSize(22); font.setBold(true); title->setFont(font);
        auto *subtitle = new QLabel("Native Codex usage monitor for KDE Plasma");
        subtitle->setWordWrap(true);
        subtitle->setForegroundRole(QPalette::PlaceholderText);
        titles->addWidget(title); titles->addWidget(subtitle);
        header->addLayout(titles, 1);
        root->addLayout(header);
        pages = new QTabWidget;
        pages->setDocumentMode(true);
        root->addWidget(pages);

        auto *card = new QFrame;
        card->setObjectName("usageCard");
        // Keep text and backgrounds tied to the desktop palette, including dark mode.
        card->setStyleSheet("QFrame#usageCard { background: palette(base); border-radius: 12px; }");
        auto *body = new QVBoxLayout(card);
        body->setContentsMargins(18, 14, 18, 18);
        body->setSpacing(14);
        body->setSizeConstraint(QLayout::SetMinimumSize);
        auto *toolbar = new QHBoxLayout;
        auto *usageTitle = new QLabel("Codex usage");
        font = usageTitle->font(); font.setPointSize(14); font.setBold(true); usageTitle->setFont(font);
        toolbar->addWidget(usageTitle); toolbar->addStretch();
        auto *refresh = new QPushButton("Refresh");
        refresh->setEnabled(!demo);
        connect(refresh, &QPushButton::clicked, this, [this] { reconnect(); });
        auto *settingsButton = new QPushButton;
        settingsButton->setIcon(QIcon::fromTheme("configure"));
        settingsButton->setText("Settings");
        connect(settingsButton, &QPushButton::clicked, this, [this] { settingsDialog(); });
        toolbar->addWidget(refresh); toolbar->addWidget(settingsButton);
        body->addLayout(toolbar);
        addRow(body, primary, "5-hour limit");
        addRow(body, secondary, "Weekly limit");
        status = new QLabel(demo ? "Demo · sample data" : "Reading local Codex usage…");
        status->setWordWrap(true);
        status->setForegroundRole(QPalette::PlaceholderText);
        body->addWidget(status);
        pages->addTab(card, "&Usage");

        auto *resetCard = new QFrame;
        resetCard->setObjectName("freeResetsCard");
        resetCard->setStyleSheet("QFrame#freeResetsCard { background: palette(alternate-base); border-radius: 12px; }");
        auto *resetLayout = new QVBoxLayout(resetCard);
        resetLayout->setContentsMargins(18, 14, 18, 14);
        resetLayout->setSpacing(6);
        auto *resetHeader = new QHBoxLayout;
        resetValue = new QLabel;
        resetValue->setObjectName("freeResetCount");
        font = resetValue->font(); font.setPointSize(18); font.setBold(true); resetValue->setFont(font);
        resetCheck = new QPushButton("Check with Codex");
        resetCheck->setToolTip("Read your free resets online using the existing Codex CLI login.");
        connect(resetCheck, &QPushButton::clicked, this, [this] { requestCredits(); });
        resetHeader->addWidget(resetValue);
        resetHeader->addStretch();
        resetHeader->addWidget(resetCheck);
        resetDetail = new QLabel;
        resetDetail->setObjectName("freeResetDetails");
        resetDetail->setTextFormat(Qt::PlainText);
        resetDetail->setForegroundRole(QPalette::PlaceholderText);
        resetDetail->setWordWrap(true);
        resetDetail->setAlignment(Qt::AlignLeft | Qt::AlignTop);
        resetDetail->setBackgroundRole(QPalette::AlternateBase);
        resetDetail->setAutoFillBackground(true);
        auto *resetScroll = new QScrollArea;
        resetScroll->setFrameShape(QFrame::NoFrame);
        resetScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        resetScroll->viewport()->setBackgroundRole(QPalette::AlternateBase);
        resetScroll->setWidgetResizable(true);
        resetScroll->setWidget(resetDetail);
        resetLayout->addLayout(resetHeader);
        resetLayout->addWidget(resetScroll);
        if (demo) {
            auto *demoLabel = new QLabel("Demo · sample data");
            demoLabel->setForegroundRole(QPalette::PlaceholderText);
            resetLayout->addWidget(demoLabel);
        }
        pages->addTab(resetCard, "&Free resets");
        connect(pages, &QTabWidget::currentChanged, this, [this](int index) {
            if (index == 1) updateFreeResets();
        });
        resetClock.setInterval(1000);
        connect(&resetClock, &QTimer::timeout, this, [this] {
            const auto now = QDateTime::currentSecsSinceEpoch();
            if (nextWindowEnd > 0 && now >= nextWindowEnd) render();
            else if (pages->currentIndex() == 1) updateFreeResets();
        });

        // A tray menu must outlive the usage surface being hidden on focus loss.
        // Parenting it to that surface makes Wayland dismiss both together.
        auto *menu = &trayMenu;
#ifdef HAVE_LAYER_SHELL
        nativeMenu = QGuiApplication::platformName().startsWith("wayland");
        // Qt::Popup auto-dismisses during the brief focus gap between layer surfaces.
        if (nativeMenu) menu->setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
#endif
        connect(menu, &QMenu::aboutToShow, this, [this] {
            ++menuGeneration;
            nativeMenuActivated = false;
            hide();
            // Standalone Qt menus also need their own surface on Wayland.
            positionTraySurface(&trayMenu);
        });
        menu->installEventFilter(this);
        auto *showUsage = menu->addAction("Show usage", this, [this] { showPopup(); });
        showUsage->setObjectName("showUsage");
        auto *refreshAction = menu->addAction("Refresh", this, [this] { reconnect(); });
        refreshAction->setEnabled(!demo);
        auto *configure = menu->addAction("Settings", this, [this] { settingsDialog(); });
        configure->setObjectName("openSettings");
        menu->addSeparator();
        menu->addAction("Quit", qApp, &QApplication::quit);
        tray.setContextMenu(menu);
        connect(&tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
            if (reason == QSystemTrayIcon::Trigger) showPopup();
        });
        updateTray(State::Offline, "No usage data");
        showTrayIfAvailable();
        client.onSnapshot = [this](const QJsonObject &result) {
            checkingCredits = false;
            creditsError.clear();
            credits = parseResetCredits(result);
            creditsCheckedAt = QDateTime::currentDateTime();
            updateFreeResets();
            stopAfterManualCheck();
        };
        client.onUsage = [this](const QJsonObject &result) {
            if (localSource()) return;
            stale = false;
            usage = parseUsage(result);
            render();
            status->setText(usage.available()
                ? QString("Connected to local Codex agent · updated %1").arg(QTime::currentTime().toString("HH:mm"))
                : "No usage windows available for this account.");
        };
        client.onError = [this](const QString &message) {
            checkingCredits = false;
            creditsError = message;
            updateFreeResets();
            if (localSource()) { stopAfterManualCheck(); return; }
            usage = {}; render(); status->setText(message);
        };
        connect(&poll, &QTimer::timeout, this, [this] { reconnect(); });
        if (demo) {
            const auto now = QDateTime::currentSecsSinceEpoch();
            usage = {Window{76, 300, now + 7200}, Window{24, 10080, now + 172800}};
            credits = ResetCredits{3, {{"Full reset (Weekly + 5 hr)", now + 18120},
                                       {"Full reset (Weekly + 5 hr)", now + 950400},
                                       {"Full reset (Weekly + 5 hr)", now + 2160000}}};
            render();
        } else {
            render();
            poll.start(settings.value("pollSeconds", 60).toInt() * 1000);
            QTimer::singleShot(0, this, [this] { reconnect(); });
        }
    }

    void selectFreeResetsTab() { pages->setCurrentIndex(1); }

    bool showTrayIfAvailable()
    {
        if (!QSystemTrayIcon::isSystemTrayAvailable()) return false;
        if (!tray.isVisible()) tray.show();
        return true;
    }

protected:
    void showEvent(QShowEvent *event) override
    {
        render();
        resetClock.start();
        QWidget::showEvent(event);
    }
    void hideEvent(QHideEvent *event) override
    {
        resetClock.stop();
        QWidget::hideEvent(event);
    }
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (nativeMenu && watched == &trayMenu && event->type() == QEvent::WindowActivate) nativeMenuActivated = true;
        if (nativeMenu && nativeMenuActivated && watched == &trayMenu && event->type() == QEvent::WindowDeactivate) {
            const auto generation = menuGeneration;
            QTimer::singleShot(0, &trayMenu, [this, generation] {
                if (generation == menuGeneration && trayMenu.isVisible() && !trayMenu.isActiveWindow()) trayMenu.hide();
            });
        }
        return QWidget::eventFilter(watched, event);
    }
    bool event(QEvent *event) override
    {
        if (popupMode && event->type() == QEvent::WindowDeactivate) {
            QTimer::singleShot(0, this, [this] {
                if (popupMode && isVisible() && !isActiveWindow()) hide();
            });
        }
        return QWidget::event(event);
    }
    void keyPressEvent(QKeyEvent *event) override
    {
        if (popupMode && event->key() == Qt::Key_Escape) { hide(); event->accept(); }
        else QWidget::keyPressEvent(event);
    }
    void changeEvent(QEvent *event) override
    {
        QWidget::changeEvent(event);
        if (event->type() == QEvent::ApplicationPaletteChange || event->type() == QEvent::PaletteChange) {
            if (status) render();
        }
    }
    void closeEvent(QCloseEvent *event) override
    {
        if (tray.isVisible() && QSystemTrayIcon::isSystemTrayAvailable()) {
            hide(); event->ignore();
        } else {
            event->accept();
        }
    }
private:
    struct Row { QLabel *name; QLabel *value; QProgressBar *bar; QLabel *reset; };
    void addRow(QVBoxLayout *body, Row &row, const QString &name)
    {
        auto *labels = new QHBoxLayout;
        row.name = new QLabel(name); row.value = new QLabel("—");
        labels->addWidget(row.name); labels->addStretch(); labels->addWidget(row.value);
        body->addLayout(labels);
        row.bar = new QProgressBar;
        row.bar->setRange(0, 1000); row.bar->setValue(0);
        row.bar->setTextVisible(false); row.bar->setFixedHeight(8);
        row.bar->setAccessibleName(name + " remaining");
        body->addWidget(row.bar);
        row.reset = new QLabel;
        row.reset->setForegroundRole(QPalette::PlaceholderText);
        body->addWidget(row.reset);
    }
    void renderRow(Row &row, const std::optional<Window> &window, const QString &fallback)
    {
        row.name->setText(windowLabel(window, fallback));
        row.value->setText(window ? QString("%1% left").arg(window->left, 0, 'f', 0) : "Unavailable");
        row.bar->setValue(window ? qRound(window->left * 10) : 0);
        const auto color = stateColor(window ? Usage{window, std::nullopt}.state() : State::Offline);
        const auto textColor = palette().color(QPalette::Base).lightnessF() > .5 ? color.darker(165) : color.lighter(120);
        row.value->setStyleSheet(QString("color: %1;").arg(textColor.name()));
        row.bar->setStyleSheet(QString("QProgressBar { border: none; border-radius: 4px; background: palette(midlight); }"
            "QProgressBar::chunk { background: %1; border-radius: 4px; }").arg(color.name()));
        QString reset = "Reset time unavailable";
        if (window && window->resetsAt > 0)
            reset = "Resets " + QDateTime::fromSecsSinceEpoch(window->resetsAt).toLocalTime().toString("ddd, d MMM HH:mm");
        else if (window && window->left == 100)
            reset = "Reset timer not started";
        row.bar->setToolTip(reset); row.value->setToolTip(reset);
        row.reset->setText(window ? reset : QString());
        row.reset->setVisible(!row.reset->text().isEmpty());
    }
    void render()
    {
        const auto current = usage.at(QDateTime::currentSecsSinceEpoch());
        nextWindowEnd = 0;
        for (const auto *window : {&current.primary, &current.secondary}) {
            if (*window && (*window)->resetsAt > 0 && (nextWindowEnd == 0 || (*window)->resetsAt < nextWindowEnd))
                nextWindowEnd = (*window)->resetsAt;
        }
        renderRow(primary, current.primary, "5-hour limit");
        renderRow(secondary, current.secondary, "Weekly limit");
        const auto tooltipLine = [](const Row &row) {
            auto period = row.name->text();
            if (period.endsWith(" limit")) period.chop(6);
            return QString("%1: %2").arg(period, row.value->text());
        };
        updateTray(stale ? State::Offline : current.state(), tooltipLine(primary) + '\n' + tooltipLine(secondary)
            + (stale ? "\nStale local snapshot" : ""));
        updateFreeResets();
    }
    void updateFreeResets()
    {
        if (!resetValue) return;
        resetCheck->setVisible(!demo && localSource() && !autoCheckCredits());
        resetCheck->setEnabled(!checkingCredits);
        if (!credits) {
            resetValue->clear();
            resetValue->hide();
            if (checkingCredits) resetDetail->setText("Checking through Codex…");
            else if (!creditsError.isEmpty()) resetDetail->setText(creditsError);
            else if (creditsCheckedAt.isValid()) resetDetail->setText("Codex did not report free resets.");
            else resetDetail->setText("Check availability and expiry using the Codex CLI.");
            return;
        }
        const auto now = QDateTime::currentSecsSinceEpoch();
        resetValue->setText(QString("%1 available").arg(credits->availableAt(now)));
        resetValue->show();
        QStringList details;
        bool firstExpiry = true;
        for (const auto &credit : credits->details) {
            const auto expiry = credit.expiresAt.value_or(0);
            if (expiry > 0 && expiry <= now) continue;
            QString line = credit.title + '\n';
            if (expiry > 0) {
                const auto localTime = QDateTime::fromSecsSinceEpoch(expiry).toLocalTime();
                line += QString("Expires %1").arg(localTime.toString("d MMM, HH:mm t"));
                if (firstExpiry) line += QString(" · in %1").arg(expiryCountdown(expiry - now));
                firstExpiry = false;
            } else {
                line += credit.expiresAt ? "No expiry" : "Expiry unavailable";
            }
            details.append(line);
        }
        const auto unlisted = credits->availableCount - credits->details.size();
        if (unlisted > 0) details.append(QString("Expiry details unavailable for %1").arg(unlisted));
        if (!creditsError.isEmpty() || (!demo && localSource() && !autoCheckCredits()))
            details.append(QString("Last checked %1%2").arg(creditsCheckedAt.toString("d MMM, HH:mm"),
                creditsError.isEmpty() ? "" : " · refresh failed"));
        resetDetail->setText(details.join("\n\n"));
    }
    void updateTray(State state, const QString &text)
    {
        QColor outline;
        if (settings.value("outlineIcon", true).toBool()) {
            const auto contrast = settings.value("panelTheme", "auto").toString();
            outline = contrast == "light" ? QColor("#20262f") : contrast == "dark" ? QColor("#f4f6f8")
                : palette().color(QPalette::WindowText);
        }
        tray.setIcon(pulseIcon(state, false, outline));
        tray.setToolTip(demo ? text + "\nDemo data" : text);
    }
    void showPopup()
    {
        if (settingsWindow) { settingsWindow->raise(); settingsWindow->activateWindow(); return; }
        if (popupMode && isVisible()) { hide(); return; }
        hide();
        popupMode = true;
        pages->setCurrentIndex(0);
        setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
        resize(480, qMax(410, minimumSizeHint().height()));
        layout()->activate();
        positionTraySurface(this);
        show(); raise(); activateWindow();
    }
    void positionTraySurface(QWidget *surface)
    {
        const QRect anchor = tray.geometry();
        const QPoint point = anchor.isValid() ? anchor.center() : QCursor::pos();
        auto *screen = QGuiApplication::screenAt(point);
        if (!screen) screen = QGuiApplication::primaryScreen();
        const QRect bounds = screen->availableGeometry();
        const QRect placement = popupGeometry(surface->size(), bounds, anchor);
        surface->move(placement.topLeft());
#ifdef HAVE_LAYER_SHELL
        if (QGuiApplication::platformName().startsWith("wayland")) {
            surface->winId();
            auto *layer = LayerShellQt::Window::get(surface->windowHandle());
            layer->setScope(surface == this ? "codex-pulse-popup" : "codex-pulse-menu");
            layer->setLayer(LayerShellQt::Window::LayerOverlay);
            layer->setExclusiveZone(0); // Respect the panel, but reserve no desktop space.
            layer->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityOnDemand);
            layer->setActivateOnShow(true);
            if (anchor.isValid()) {
                layer->setScreen(screen);
                layer->setAnchors(LayerShellQt::Window::Anchors(LayerShellQt::Window::AnchorTop) | LayerShellQt::Window::AnchorLeft);
                layer->setMargins({placement.left() - bounds.left(), placement.top() - bounds.top(), 0, 0});
            } else {
                layer->setWantsToBeOnActiveScreen(true);
                layer->setAnchors(LayerShellQt::Window::Anchors(LayerShellQt::Window::AnchorBottom) | LayerShellQt::Window::AnchorRight);
                layer->setMargins({0, 0, 10, 10});
            }
        }
#endif
    }
    QString executable() const
    {
        const auto configured = settings.value("executable").toString().trimmed();
        if (!configured.isEmpty() && configured != "codex") return configured;
        const auto detected = QStandardPaths::findExecutable("codex");
        if (!detected.isEmpty()) return detected;

        const auto nvmHome = qEnvironmentVariable("NVM_DIR", QDir::homePath() + "/.nvm");
        QFile alias(QDir(nvmHome).filePath("alias/default"));
        QVersionNumber preferred;
        if (alias.open(QIODevice::ReadOnly)) {
            auto version = QString::fromUtf8(alias.read(128)).trimmed();
            if (version.startsWith('v')) version.remove(0, 1);
            preferred = QVersionNumber::fromString(version);
        }
        const QDir versions(QDir(nvmHome).filePath("versions/node"));
        QString best;
        QVersionNumber bestVersion;
        bool bestPreferred = false;
        for (const auto &entry : versions.entryList({"v*"}, QDir::Dirs | QDir::NoDotAndDotDot)) {
            const auto version = QVersionNumber::fromString(entry.mid(1));
            const auto bin = versions.filePath(entry + "/bin");
            const bool matches = !preferred.isNull() && preferred.isPrefixOf(version);
            if (!QFileInfo(bin + "/codex").isExecutable() || !QFileInfo(bin + "/node").isExecutable()) continue;
            if (best.isEmpty() || (matches && !bestPreferred) || (matches == bestPreferred && version > bestVersion)) {
                best = bin + "/codex";
                bestVersion = version;
                bestPreferred = matches;
            }
        }
        return best.isEmpty() ? QStringLiteral("codex") : best;
    }
    bool localSource() const { return settings.value("source", "local").toString() == "local"; }
    bool autoCheckCredits() const { return settings.value("checkFreeResets", false).toBool(); }
    void stopAfterManualCheck()
    {
        if (!localSource() || autoCheckCredits()) return;
        QTimer::singleShot(0, this, [this] {
            if (localSource() && !autoCheckCredits() && !checkingCredits) client.stop();
        });
    }
    void requestCredits()
    {
        checkingCredits = true;
        creditsError.clear();
        updateFreeResets();
        client.requestUsage(executable());
    }
    void reconnect()
    {
        if (demo) return;
        if (localSource()) {
            const auto snapshot = readLocalUsage(codexHome());
            usage = snapshot.usage;
            stale = snapshot.stale;
            render();
            status->setText(snapshot.error.isEmpty()
                ? QString("Local snapshot · recorded %1%2").arg(snapshot.recordedAt.toLocalTime().toString("d MMM HH:mm:ss"),
                    stale ? " · stale, use Codex to update" : "")
                : snapshot.error);
            if (!autoCheckCredits()) return;
        }
        requestCredits();
    }
    void settingsDialog()
    {
        if (settingsWindow) { settingsWindow->raise(); settingsWindow->activateWindow(); return; }
        hide();
        // Settings are an independent normal window, never a transient layer popup.
        QDialog dialog;
        settingsWindow = &dialog;
        dialog.setObjectName("settingsDialog");
        dialog.setWindowTitle("Codex Pulse settings");
        dialog.setWindowIcon(windowIcon());
        auto *layout = new QFormLayout(&dialog);
        auto *path = new QLineEdit(executable());
        path->setMinimumWidth(340);
        auto *interval = new QSpinBox;
        interval->setRange(30, 3600); interval->setSuffix(" seconds");
        interval->setValue(settings.value("pollSeconds", 60).toInt());
        auto *source = new QComboBox;
        source->addItem("Local session logs (offline)", "local");
        source->addItem("Codex app-server (network via CLI)", "server");
        source->setCurrentIndex(qMax(0, source->findData(settings.value("source", "local"))));
        auto *checkFreeResets = new QCheckBox("Check free resets online through Codex");
        checkFreeResets->setChecked(autoCheckCredits());
        auto updateSourceControl = [source, checkFreeResets] { checkFreeResets->setEnabled(source->currentData() == "local"); };
        updateSourceControl();
        connect(source, &QComboBox::currentIndexChanged, checkFreeResets, updateSourceControl);
        layout->addRow("Usage source", source);
        layout->addRow("Free resets", checkFreeResets);
        layout->addRow("Codex executable", path);
        layout->addRow("Refresh every", interval);
        auto *theme = new QComboBox;
        theme->addItem("Follow desktop", "system");
        theme->addItem("Light", "light");
        theme->addItem("Dark", "dark");
        theme->setCurrentIndex(qMax(0, theme->findData(settings.value("theme", "system"))));
        layout->addRow("Appearance", theme);
        auto *outline = new QCheckBox("Outline with a colored status dot");
        outline->setChecked(settings.value("outlineIcon", true).toBool());
        layout->addRow("Tray icon", outline);
        auto *contrast = new QComboBox;
        contrast->addItem("Automatic (application palette)", "auto");
        contrast->addItem("Light panel · dark icon", "light");
        contrast->addItem("Dark panel · light icon", "dark");
        contrast->setCurrentIndex(qMax(0, contrast->findData(settings.value("panelTheme", "auto"))));
        contrast->setEnabled(outline->isChecked());
        connect(outline, &QCheckBox::toggled, contrast, &QWidget::setEnabled);
        layout->addRow("Outline contrast", contrast);
        auto *hint = new QLabel("Local quota snapshots come from CODEX_HOME (default ~/.codex).\nOnline checks use your existing Codex CLI login.\nClosing the window keeps the app in the system tray.");
        hint->setWordWrap(true); layout->addRow(hint);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
        connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        layout->addRow(buttons);
        if (dialog.exec() == QDialog::Accepted) {
            settings.setValue("source", source->currentData());
            settings.setValue("checkFreeResets", checkFreeResets->isChecked());
            settings.setValue("executable", path->text().trimmed());
            settings.setValue("pollSeconds", interval->value());
            settings.setValue("outlineIcon", outline->isChecked());
            settings.setValue("panelTheme", contrast->currentData());
            settings.setValue("theme", theme->currentData());
            applyTheme(theme->currentData().toString());
            render();
            if (!demo) {
                client.stop();
                credits.reset(); creditsCheckedAt = {}; checkingCredits = false; creditsError.clear();
                usage = {}; stale = false; render();
                poll.start(interval->value() * 1000); reconnect();
            }
        }
    }
    bool demo;
    bool popupMode = false;
    bool nativeMenu = false;
    bool nativeMenuActivated = false;
    quint64 menuGeneration = 0;
    QPointer<QDialog> settingsWindow;
    bool stale = false;
    QSettings settings;
    Client client;
    QMenu trayMenu;
    QSystemTrayIcon tray;
    QTimer poll;
    QTimer resetClock;
    qint64 nextWindowEnd = 0;
    std::optional<ResetCredits> credits;
    QDateTime creditsCheckedAt;
    bool checkingCredits = false;
    QString creditsError;
    Usage usage;
    Row primary{}, secondary{};
    QLabel *status = nullptr;
    QTabWidget *pages = nullptr;
    QLabel *resetValue = nullptr;
    QLabel *resetDetail = nullptr;
    QPushButton *resetCheck = nullptr;
};

#ifndef CODEX_PULSE_NO_MAIN
int main(int argc, char **argv)
{
#ifndef HAVE_LAYER_SHELL
    // Unanchored Wayland top-levels cannot be positioned. Use XWayland when available.
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM") && !qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY")
        && !qEnvironmentVariableIsEmpty("DISPLAY")) qputenv("QT_QPA_PLATFORM", "xcb");
#endif
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName("CodexPulse");
    QCoreApplication::setApplicationName("codex-pulse");
    QCoreApplication::setApplicationVersion(QStringLiteral(CODEX_PULSE_VERSION));
    QCommandLineParser parser;
    parser.setApplicationDescription("Native Codex usage monitor for KDE Plasma");
    parser.addHelpOption(); parser.addVersionOption();
    parser.addOption({"demo", "Show sample data without starting Codex."});
    parser.addOption({"tray", "Start in the system tray, if available."});
    parser.addOption({"autostart", "Wait for the system tray at login and start without opening a window."});
    parser.addOption({"read-local", "Print the local quota snapshot as JSON and exit."});
    parser.addOption({"theme", "Override appearance: system, light, dark.", "theme"});
    parser.addOption({"snapshot", "Save a demo screenshot and exit (requires --demo).", "file"});
    parser.addOption({"snapshot-tab", "Tab to capture with --snapshot: usage or resets.", "tab", "usage"});
    parser.process(app);
    if (parser.isSet("read-local")) {
        const auto snapshot = readLocalUsage(codexHome());
        QJsonObject result{{"recordedAt", snapshot.recordedAt.toString(Qt::ISODateWithMs)}, {"stale", snapshot.stale}};
        for (auto entry : {std::pair{"primary", snapshot.usage.primary}, {"secondary", snapshot.usage.secondary}}) {
            result.insert(entry.first, entry.second ? QJsonValue(QJsonObject{{"leftPercent", entry.second->left},
                {"windowMinutes", entry.second->minutes}, {"resetsAt", entry.second->resetsAt}}) : QJsonValue(QJsonValue::Null));
        }
        if (!snapshot.error.isEmpty()) result.insert("error", snapshot.error);
        QTextStream(stdout) << QJsonDocument(result).toJson(QJsonDocument::Compact) << '\n';
        return snapshot.usage.available() ? 0 : 1;
    }
    const auto theme = parser.isSet("theme") ? parser.value("theme") : QSettings().value("theme", "system").toString();
    if (theme != "system" && theme != "light" && theme != "dark") parser.showHelp(1);
    applyTheme(theme);
    if (parser.isSet("snapshot") && !parser.isSet("demo")) parser.showHelp(1);
    const auto snapshotTab = parser.value("snapshot-tab");
    if (parser.isSet("snapshot-tab") && (!parser.isSet("snapshot") || (snapshotTab != "usage" && snapshotTab != "resets")))
        parser.showHelp(1);
    PulseWindow window(parser.isSet("demo"));
    const bool trayReady = window.showTrayIfAvailable();
    const bool autostart = parser.isSet("autostart");
    app.setQuitOnLastWindowClosed(!trayReady && !autostart);
    QElapsedTimer loginWait;
    QTimer trayRetry;
    if (autostart && !trayReady) {
        loginWait.start();
        QObject::connect(&trayRetry, &QTimer::timeout, &window, [&] {
            if (window.showTrayIfAvailable()) trayRetry.stop();
            else if (loginWait.hasExpired(30000)) app.quit();
        });
        trayRetry.start(500);
    }
    if (!autostart && (!parser.isSet("tray") || !trayReady)) window.show();
    if (parser.isSet("snapshot")) {
        if (snapshotTab == "resets") window.selectFreeResetsTab();
        window.show();
        QTimer::singleShot(300, &window, [&] {
            app.exit(window.grab().save(parser.value("snapshot")) ? 0 : 1);
        });
    }
    return app.exec();
}
#endif

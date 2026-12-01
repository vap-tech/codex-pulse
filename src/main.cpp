#include "client.h"
#include "icon.h"
#include "theme.h"
#include "localusage.h"
#include <QApplication>
#include <QCloseEvent>
#include <QCommandLineParser>
#include <QCheckBox>
#include <QComboBox>
#include <QCursor>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFrame>
#include <QLabel>
#include <QLineEdit>
#include <QJsonDocument>
#include <QMenu>
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QScreen>
#include <QSpinBox>
#include <QStandardPaths>
#include <QSystemTrayIcon>
#include <QTextStream>
#include <QVBoxLayout>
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
        auto *separator = new QFrame;
        separator->setFrameShape(QFrame::HLine);
        root->addWidget(separator);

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
        root->addWidget(card);

        auto *menu = new QMenu(this);
        menu->addAction("Show Codex Pulse", this, [this] { showWindow(); });
        auto *refreshAction = menu->addAction("Refresh", this, [this] { reconnect(); });
        refreshAction->setEnabled(!demo);
        menu->addAction("Settings", this, [this] { settingsDialog(); });
        menu->addSeparator();
        menu->addAction("Quit", qApp, &QApplication::quit);
        tray.setContextMenu(menu);
        connect(&tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
            if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) showPopup();
        });
        updateTray(State::Offline, "No usage data");
        if (QSystemTrayIcon::isSystemTrayAvailable()) tray.show();
        client.onUsage = [this](const QJsonObject &result) {
            stale = false;
            usage = parseUsage(result);
            render();
            status->setText(usage.available()
                ? QString("Connected to local Codex agent · updated %1").arg(QTime::currentTime().toString("HH:mm"))
                : "No usage windows available for this account.");
        };
        client.onError = [this](const QString &message) {
            usage = {}; render(); status->setText(message);
        };
        connect(&poll, &QTimer::timeout, this, [this] { reconnect(); });
        if (demo) {
            const auto now = QDateTime::currentSecsSinceEpoch();
            usage = {Window{76, 300, now + 7200}, Window{24, 10080, now + 172800}};
            render();
        } else {
            render();
            poll.start(settings.value("pollSeconds", 60).toInt() * 1000);
            QTimer::singleShot(0, this, [this] { reconnect(); });
        }
    }
protected:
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
        const auto reset = window && window->resetsAt > 0
            ? "Resets " + QDateTime::fromSecsSinceEpoch(window->resetsAt).toLocalTime().toString("ddd, d MMM HH:mm")
            : QString("Reset time unavailable");
        row.bar->setToolTip(reset); row.value->setToolTip(reset);
        row.reset->setText(window && window->resetsAt > 0 ? reset : QString());
        row.reset->setVisible(!row.reset->text().isEmpty());
    }
    void render()
    {
        renderRow(primary, usage.primary, "5-hour limit");
        renderRow(secondary, usage.secondary, "Weekly limit");
        updateTray(stale ? State::Offline : usage.state(), QString("%1: %2\n%3: %4%5").arg(primary.name->text(), primary.value->text(),
            secondary.name->text(), secondary.value->text(), stale ? "\nStale local snapshot" : ""));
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
        tray.setToolTip(QString("Codex Pulse%1\n%2").arg(demo ? " · DEMO" : "", text));
    }
    void showWindow() {
        setWindowFlag(Qt::Popup, false);
        showNormal(); raise(); activateWindow();
    }
    void showPopup()
    {
        if (isVisible() && windowFlags().testFlag(Qt::Popup)) { hide(); return; }
        setWindowFlag(Qt::Popup, true);
        resize(480, 410);
        const QRect anchor = tray.geometry();
        const QPoint point = anchor.isValid() ? anchor.center() : QCursor::pos();
        const auto *screen = QGuiApplication::screenAt(point);
        const QRect bounds = (screen ? screen : QGuiApplication::primaryScreen())->availableGeometry();
        const int x = qBound(bounds.left(), point.x() - width() / 2, qMax(bounds.left(), bounds.right() - width() + 1));
        const int y = point.y() > bounds.center().y() ? point.y() - height() - 12 : point.y() + 12;
        move(x, qBound(bounds.top(), y, qMax(bounds.top(), bounds.bottom() - height() + 1)));
        show(); raise(); activateWindow();
    }
    QString executable() const
    {
        const auto detected = QStandardPaths::findExecutable("codex");
        return settings.value("executable", detected.isEmpty() ? "codex" : detected).toString();
    }
    void startClient()
    {
        client.start(executable());
    }
    void reconnect()
    {
        if (demo) return;
        if (settings.value("source", "local").toString() == "local") {
            const auto snapshot = readLocalUsage(codexHome());
            usage = snapshot.usage;
            stale = snapshot.stale;
            render();
            status->setText(snapshot.error.isEmpty()
                ? QString("Local snapshot · recorded %1%2").arg(snapshot.recordedAt.toLocalTime().toString("d MMM HH:mm:ss"),
                    stale ? " · stale, use Codex to update" : "")
                : snapshot.error);
            return;
        }
        // A failed read clears available data; the next poll restarts the server.
        if (!usage.available()) startClient();
        else client.refresh();
    }
    void settingsDialog()
    {
        // Keep the settings dialog alive when the tray popup loses focus.
        if (windowFlags().testFlag(Qt::Popup)) showWindow();
        QDialog dialog(this); dialog.setWindowTitle("Codex Pulse settings");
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
        path->setEnabled(source->currentData() == "server");
        connect(source, &QComboBox::currentIndexChanged, path, [source, path] { path->setEnabled(source->currentData() == "server"); });
        layout->addRow("Usage source", source);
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
        auto *hint = new QLabel("Local mode reads quota snapshots from CODEX_HOME (default ~/.codex).\nNo keys or network requests. Data updates as you use Codex.\nClosing the window keeps the app in the system tray.");
        hint->setWordWrap(true); layout->addRow(hint);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
        connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        layout->addRow(buttons);
        if (dialog.exec() == QDialog::Accepted) {
            const bool sourceChanged = settings.value("source", "local") != source->currentData();
            settings.setValue("source", source->currentData());
            settings.setValue("executable", path->text().trimmed());
            settings.setValue("pollSeconds", interval->value());
            settings.setValue("outlineIcon", outline->isChecked());
            settings.setValue("panelTheme", contrast->currentData());
            settings.setValue("theme", theme->currentData());
            applyTheme(theme->currentData().toString());
            render();
            if (!demo) {
                if (sourceChanged) client.stop();
                usage = {}; stale = false; render();
                poll.start(interval->value() * 1000); reconnect();
            }
        }
    }
    bool demo;
    bool stale = false;
    QSettings settings;
    Client client;
    QSystemTrayIcon tray;
    QTimer poll;
    Usage usage;
    Row primary{}, secondary{};
    QLabel *status = nullptr;
};

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName("CodexPulse");
    QCoreApplication::setApplicationName("codex-pulse");
    QCoreApplication::setApplicationVersion("0.1.0");
    QCommandLineParser parser;
    parser.setApplicationDescription("Native Codex usage monitor for KDE Plasma");
    parser.addHelpOption(); parser.addVersionOption();
    parser.addOption({"demo", "Show sample data without starting Codex."});
    parser.addOption({"tray", "Start in the system tray, if available."});
    parser.addOption({"read-local", "Print the local quota snapshot as JSON and exit."});
    parser.addOption({"theme", "Override appearance: system, light, dark.", "theme"});
    parser.addOption({"snapshot", "Save a demo screenshot and exit (requires --demo).", "file"});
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
    PulseWindow window(parser.isSet("demo"));
    if (!parser.isSet("tray") || !QSystemTrayIcon::isSystemTrayAvailable()) window.show();
    if (parser.isSet("snapshot")) {
        window.show();
        QTimer::singleShot(300, &window, [&] {
            app.exit(window.grab().save(parser.value("snapshot")) ? 0 : 1);
        });
    }
    return app.exec();
}

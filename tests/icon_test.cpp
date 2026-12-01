#include "icon.h"
#include <QApplication>
#include <QDir>
#include <iostream>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    for (const QColor &outline : {QColor("#20262f"), QColor("#f4f6f8")}) {
        for (auto state : {State::Normal, State::Low, State::Critical, State::Offline}) {
            const auto bitmap = pulseIcon(state, false, outline).pixmap(128, 128).toImage();
            if (bitmap.pixelColor(104, 104) != stateColor(state)) {
                std::cerr << "Missing or incorrectly colored status badge\n"; return 1;
            }
            if (bitmap.pixelColor(115, 64) != outline) {
                std::cerr << "Outline does not match panel contrast\n"; return 1;
            }
            if (bitmap.pixelColor(0, 0).alpha() != 0) return 1;
            if (argc > 1) {
                QDir().mkpath(QString::fromLocal8Bit(argv[1]));
                bitmap.save(QString("%1/%2-%3.png").arg(QString::fromLocal8Bit(argv[1]), outline.lightnessF() > .5 ? "dark-panel" : "light-panel").arg(int(state)));
            }
        }
    }
    return 0;
}

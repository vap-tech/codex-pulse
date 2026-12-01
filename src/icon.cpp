#include "icon.h"
#include <QPainter>
#include <QPainterPath>

QColor stateColor(State state)
{
    switch (state) {
    case State::Normal: return QColor("#2fbd87");
    case State::Low: return QColor("#e9ac3a");
    case State::Critical: return QColor("#ef535b");
    case State::Offline: return QColor("#909497");
    }
    return Qt::gray;
}

QIcon pulseIcon(State state, bool tile, const QColor &outline)
{
    QIcon icon;
    for (int size : {22, 32, 48, 64, 128, 256}) {
        QPixmap pixmap(size, size);
        pixmap.fill(Qt::transparent);
        QPainter p(&pixmap);
        p.setRenderHint(QPainter::Antialiasing);
        p.scale(size / 100.0, size / 100.0);
        if (tile) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor("#20262f"));
            p.drawRoundedRect(QRectF(0, 0, 100, 100), 25, 25);
            p.translate(12, 12);
            p.scale(.76, .76);
        }
        p.setBrush(Qt::NoBrush);
        const QColor ink = outline.isValid() ? outline : stateColor(state);
        p.setPen(QPen(tile ? QColor("#434c58") : ink, outline.isValid() ? 5 : 7, Qt::SolidLine, Qt::RoundCap));
        p.drawEllipse(QRectF(10, 10, 80, 80));
        if (tile) {
            p.setPen(QPen(stateColor(state), 7, Qt::SolidLine, Qt::RoundCap));
            p.drawArc(QRectF(10, 10, 80, 80), 90 * 16, -275 * 16);
        }
        QPainterPath pulse;
        pulse.moveTo(24, 51); pulse.lineTo(37, 51); pulse.lineTo(46, 30);
        pulse.lineTo(57, 69); pulse.lineTo(65, 50); pulse.lineTo(76, 50);
        p.setPen(QPen(tile ? Qt::white : ink, 4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(pulse);
        if (outline.isValid() && !tile) {
            // A neutral glyph with a separate status badge, like Plasma's tray items.
            p.setPen(QPen(outline.lightnessF() > .5 ? QColor("#20262f") : QColor("#ffffff"), 3));
            p.setBrush(stateColor(state));
            p.drawEllipse(QRectF(68, 68, 27, 27));
        }
        p.end();
        icon.addPixmap(pixmap);
    }
    return icon;
}

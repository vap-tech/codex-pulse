#include "popupplacement.h"
#include <QtGlobal>

QRect popupGeometry(const QSize &size, const QRect &available, const QRect &tray)
{
    constexpr int gap = 10;
    const QSize fitted(qMin(size.width(), available.width()), qMin(size.height(), available.height()));
    int x = available.right() - fitted.width() + 1 - gap;
    int y = available.bottom() - fitted.height() + 1 - gap;
    if (tray.isValid()) {
        const auto center = tray.center();
        x = center.x() - fitted.width() / 2;
        const int top = qAbs(center.y() - available.top());
        const int bottom = qAbs(center.y() - available.bottom());
        const int left = qAbs(center.x() - available.left());
        const int right = qAbs(center.x() - available.right());
        if (qMin(top, bottom) <= qMin(left, right))
            y = top < bottom ? tray.bottom() + 1 + gap : tray.top() - fitted.height() - gap;
        else {
            x = left < right ? tray.right() + 1 + gap : tray.left() - fitted.width() - gap;
            y = center.y() - fitted.height() / 2;
        }
    }
    x = qBound(available.left(), x, available.right() - fitted.width() + 1);
    y = qBound(available.top(), y, available.bottom() - fitted.height() + 1);
    return {QPoint(x, y), fitted};
}

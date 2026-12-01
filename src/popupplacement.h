#pragma once
#include <QRect>
#include <QSize>

// Position beside the tray; without tray geometry, use the lower right work area.
QRect popupGeometry(const QSize &size, const QRect &available, const QRect &tray);

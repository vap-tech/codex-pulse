#include "popupplacement.h"
#include <cstdlib>
#include <iostream>

static void check(bool ok, const char *why)
{
    if (!ok) { std::cerr << why << '\n'; std::exit(1); }
}
int main()
{
    const QRect work(0, 0, 1920, 1032);
    const QSize size(480, 410);
    auto popup = popupGeometry(size, work, {});
    check(popup == QRect(1430, 612, 480, 410), "Without tray geometry anchor to lower right, not cursor or center");
    popup = popupGeometry(size, work, QRect(1700, 1040, 24, 24));
    check(popup.bottom() < 1040 && work.contains(popup), "Bottom tray opens above panel");
    popup = popupGeometry(size, work, QRect(800, 0, 24, 24));
    check(popup.top() == 34 && work.contains(popup), "Top tray opens below panel");
    popup = popupGeometry(size, work, QRect(0, 400, 24, 24));
    check(popup.left() == 34 && work.contains(popup), "Left tray opens toward screen");
    popup = popupGeometry(size, work, QRect(1896, 400, 24, 24));
    check(popup.right() < 1896 && work.contains(popup), "Right tray opens toward screen");
    const QRect second(-1280, -200, 1280, 960);
    check(second.contains(popupGeometry(size, second, {})), "Respect negative monitor coordinates");
    check(QRect(0, 0, 320, 240).contains(popupGeometry(size, {0, 0, 320, 240}, {})), "Clamp on small screens");
    return 0;
}

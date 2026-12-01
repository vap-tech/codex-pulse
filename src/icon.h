#pragma once
#include "usage.h"
#include <QColor>
#include <QIcon>
QColor stateColor(State state);
QIcon pulseIcon(State state, bool tile = false, const QColor &outline = {});

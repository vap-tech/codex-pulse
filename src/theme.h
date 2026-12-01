#pragma once
#include <QApplication>
#include <QPalette>

inline void applyTheme(const QString &name)
{
    // An unresolved palette lets Qt supply the current platform colors.
    if (name == "system") { qApp->setPalette(QPalette()); return; }
    const bool dark = name == "dark";
    QPalette p;
    const QColor text(dark ? "#edf0f3" : "#20262f");
    p.setColor(QPalette::Window, QColor(dark ? "#20242c" : "#f5f6f7"));
    p.setColor(QPalette::WindowText, text);
    p.setColor(QPalette::Base, QColor(dark ? "#292f39" : "#ffffff"));
    p.setColor(QPalette::AlternateBase, QColor(dark ? "#242a33" : "#f3f4f6"));
    p.setColor(QPalette::Text, text);
    p.setColor(QPalette::Button, QColor(dark ? "#343c48" : "#eceef1"));
    p.setColor(QPalette::ButtonText, text);
    p.setColor(QPalette::PlaceholderText, QColor(dark ? "#a5adba" : "#606a78"));
    p.setColor(QPalette::Midlight, QColor(dark ? "#414a58" : "#e2e5e9"));
    p.setColor(QPalette::Mid, QColor(dark ? "#536071" : "#c2c8d0"));
    p.setColor(QPalette::Dark, QColor(dark ? "#171b21" : "#a4acb7"));
    p.setColor(QPalette::Light, QColor(dark ? "#4a5565" : "#ffffff"));
    p.setColor(QPalette::Highlight, QColor("#2f956f"));
    p.setColor(QPalette::HighlightedText, Qt::white);
    p.setColor(QPalette::ToolTipBase, p.color(QPalette::Base));
    p.setColor(QPalette::ToolTipText, text);
    p.setColor(QPalette::Disabled, QPalette::Text, p.color(QPalette::PlaceholderText));
    p.setColor(QPalette::Disabled, QPalette::ButtonText, p.color(QPalette::PlaceholderText));
    qApp->setPalette(p);
}

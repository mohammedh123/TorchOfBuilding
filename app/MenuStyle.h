#pragma once

#include <QIcon>
#include <QString>

class QAction;
class QMenu;
class QPainter;
class QSize;
class QStyleOption;
class QStyleOptionMenuItem;

// How every menu in the app looks (owner, 2026-12-30: the right-click menus looked like Windows'): the right-click ones, the
// toolbar's drop-downs and a text box's Cut / Copy / Paste. HoverStyle draws them with these, so a new QMenu needs nothing.
// The app style sheet (Theme.cpp) must have no QMenu rule: Qt then draws the menu by itself, without all of this.
namespace menustyle {

// An entry with what choosing it does to the DPS on its right, in the gain or loss colour; `change` is a fraction, NaN for none.
QAction* add(QMenu& menu, const QString& text, double change, const QIcon& icon = {});

inline constexpr int kIcon = 24;
void polish(QMenu* menu);   // see-through outside its rounded frame, without Windows' own frame and shadow
void paintPanel(const QStyleOption& o, QPainter* p);
void paintItem(const QStyleOptionMenuItem& o, QPainter* p, const QMenu* menu);
QSize itemSize(const QStyleOptionMenuItem& o, const QSize& text);

}  // namespace menustyle

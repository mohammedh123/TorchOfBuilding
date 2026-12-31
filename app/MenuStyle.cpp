#include "MenuStyle.h"

#include "Theme.h"

#include <QAction>
#include <QMenu>
#include <QPainter>
#include <QStyleOption>

#include <algorithm>
#include <cmath>

namespace menustyle {

namespace {

constexpr const char* kChange = "dpsChange";   // the entry's DPS change, for its colour
constexpr int kRow = 32, kIconRow = 36, kHeading = 30, kRule = 11;
constexpr int kSide = 12, kCheck = 24, kArrow = 18, kGap = 32;   // kGap: between the text and what stands on its right

QFont headingFont(const QStyleOptionMenuItem& o) {
    QFont f = o.font;
    f.setBold(true);
    return f;
}

int textLeft(const QStyleOptionMenuItem& o) {
    return kSide + (o.menuHasCheckableItems ? kCheck : 0) + (o.maxIconWidth > 0 ? kIcon + 10 : 0);
}

}  // namespace

QAction* add(QMenu& menu, const QString& text, double change, const QIcon& icon) {
    QString shown = text;
    if (!std::isnan(change)) shown += QString("\t%1%2% DPS").arg(change >= 0 ? "+" : "").arg(change * 100.0, 0, 'f', 2);
    QAction* a = menu.addAction(icon, shown);
    if (!std::isnan(change)) a->setProperty(kChange, change);
    return a;
}

void polish(QMenu* menu) {
    if (menu->testAttribute(Qt::WA_TranslucentBackground)) return;
    menu->setAttribute(Qt::WA_TranslucentBackground);
    menu->setWindowFlags(menu->windowFlags() | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint);
}

void paintPanel(const QStyleOption& o, QPainter* p) {
    const theme::Tokens& t = theme::current();
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    p->setPen(QPen(t.borderStrong, theme::kBorder));
    p->setBrush(t.panel);
    p->drawRoundedRect(QRectF(o.rect).adjusted(0.5, 0.5, -0.5, -0.5), theme::radius(), theme::radius());
    p->restore();
}

void paintItem(const QStyleOptionMenuItem& o, QPainter* p, const QMenu* menu) {
    const theme::Tokens& t = theme::current();
    const QRect r = o.rect;
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    if (o.menuItemType == QStyleOptionMenuItem::Separator) {
        int left = r.left() + 6;
        if (!o.text.isEmpty()) {   // a section's name, then its line
            p->setFont(headingFont(o));
            p->setPen(t.heading);
            p->drawText(r.adjusted(kSide, 0, -kSide, 0), Qt::AlignVCenter | Qt::AlignLeft, o.text);
            left = r.left() + kSide + p->fontMetrics().horizontalAdvance(o.text) + 10;
        }
        p->setPen(QPen(t.border, 1));
        const qreal y = r.center().y() + 0.5;
        if (left < r.right() - 6) p->drawLine(QPointF(left, y), QPointF(r.right() - 6, y));
        p->restore();
        return;
    }
    const bool enabled = o.state & QStyle::State_Enabled;
    const bool pointed = enabled && (o.state & QStyle::State_Selected);
    if (pointed) {   // a tint and an edge, so the entry's own colours still read
        p->setPen(QPen(t.highlight, 1));
        p->setBrush(QColor(t.highlight.red(), t.highlight.green(), t.highlight.blue(), 60));
        p->drawRoundedRect(QRectF(r).adjusted(1.5, 1.5, -1.5, -1.5), theme::radiusSmall(), theme::radiusSmall());
    }
    int x = r.left() + kSide;
    if (o.menuHasCheckableItems) {
        if (o.checkType != QStyleOptionMenuItem::NotCheckable && o.checked) {
            p->setPen(QPen(theme::readable(t.gold, t.panel), 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            const QPointF c(x + 6, r.center().y() + 0.5);
            p->drawPolyline(QPolygonF({c + QPointF(-5, 0), c + QPointF(-1.5, 4), c + QPointF(5.5, -4.5)}));
        }
        x += kCheck;
    }
    if (o.maxIconWidth > 0) {
        if (!o.icon.isNull())
            o.icon.paint(p, QRect(x, r.center().y() - kIcon / 2 + 1, kIcon, kIcon), Qt::AlignCenter, enabled ? QIcon::Normal : QIcon::Disabled);
        x += kIcon + 10;
    }
    // Greyed ones stay readable: the muted colour, thinner than what can be chosen.
    QColor ink = pointed ? t.textStrong : t.text;
    if (!enabled) {
        ink = t.muted;
        ink.setAlpha(200);
    }
    const QString name = o.text.section('\t', 0, 0), beside = o.text.section('\t', 1);
    const int right = r.right() - kSide - (o.menuItemType == QStyleOptionMenuItem::SubMenu ? kArrow : 0);
    p->setFont(o.font);
    p->setPen(ink);
    p->drawText(QRect(x, r.top(), right - x, r.height()), Qt::AlignVCenter | Qt::AlignLeft | Qt::TextShowMnemonic | Qt::TextSingleLine, name);
    if (!beside.isEmpty()) {   // a shortcut, or a DPS change
        const QAction* action = menu ? menu->actionAt(r.center()) : nullptr;
        const QVariant change = action ? action->property(kChange) : QVariant();
        QColor colour = t.muted;
        if (change.isValid()) colour = theme::readable(QColor(theme::changeColour(change.toDouble())), t.panel);
        p->setPen(enabled ? colour : ink);
        p->drawText(QRect(x, r.top(), right - x, r.height()), Qt::AlignVCenter | Qt::AlignRight | Qt::TextSingleLine, beside);
    }
    if (o.menuItemType == QStyleOptionMenuItem::SubMenu) {
        p->setPen(QPen(ink, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        const QPointF c(r.right() - kSide - 2, r.center().y() + 0.5);
        p->drawPolyline(QPolygonF({c + QPointF(-4, -4), c, c + QPointF(-4, 4)}));
    }
    p->restore();
}

QSize itemSize(const QStyleOptionMenuItem& o, const QSize& text) {
    if (o.menuItemType == QStyleOptionMenuItem::Separator) {
        if (o.text.isEmpty()) return {20, kRule};
        return {QFontMetrics(headingFont(o)).horizontalAdvance(o.text) + 2 * kSide + 40, kHeading};
    }
    int width = textLeft(o) + text.width() + kSide;
    if (o.text.contains('\t')) width += kGap;   // QMenu adds the widest text on the right to every row
    if (o.menuItemType == QStyleOptionMenuItem::SubMenu) width += kArrow;
    const int font = QFontMetrics(o.font).height();
    return {std::max(width, 150), std::max(o.maxIconWidth > 0 ? kIconRow : kRow, font + 12)};
}

}  // namespace menustyle

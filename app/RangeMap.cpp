#include "RangeMap.h"

#include "PositionBox.h"
#include "Theme.h"

#include <QPainter>

#include <algorithm>
#include <cmath>

namespace rangemap {

QFont Scale::small() const {
    QFont f = font;
    f.setPointSizeF(std::max(7.0, font.pointSizeF() - 1.0));
    return f;
}

void panel(QPainter& p, const Scale& s, bool focus) {
    const theme::Tokens& t = theme::current();
    p.setPen(QPen(focus ? t.gold : t.border, 1));
    p.setBrush(t.base);
    p.drawRoundedRect(s.square, theme::radiusSmall(), theme::radiusSmall());
}

void circles(QPainter& p, const Scale& s) {
    const theme::Tokens& t = theme::current();
    const QPointF c = s.square.center();
    const double ppm = s.pixelsPerMetre();
    QColor faint = t.muted;
    faint.setAlpha(90);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(faint, 1, Qt::DotLine));
    p.drawLine(QPointF(s.square.left(), c.y()), QPointF(s.square.right(), c.y()));
    p.drawLine(QPointF(c.x(), s.square.top()), QPointF(c.x(), s.square.bottom()));
    p.setFont(s.small());
    for (double m = s.step(); m <= std::max(s.range, 25.0) && m * ppm <= s.square.width(); m += s.step()) {   // past the range: seen in the corners
        p.setPen(QPen(faint, 1, Qt::DashLine));
        p.drawEllipse(c, m * ppm, m * ppm);
        if (m > s.range) continue;
        p.setPen(t.muted);
        p.drawText(QRectF(c.x() + 4, c.y() - m * ppm, 60, 16), Qt::AlignLeft | Qt::AlignVCenter, PositionBox::tr("%1 m").arg(m));
    }
}

// A tick every fifth of a step, longer and numbered every step, the metres counted from the middle both ways.
void ruler(QPainter& p, const Scale& s) {
    const theme::Tokens& t = theme::current();
    const double y = s.square.bottom() + 5, cx = s.square.center().x(), ppm = s.pixelsPerMetre(), tick = s.step() / 5.0;
    p.setFont(s.small());
    p.setPen(QPen(t.muted, 1));
    p.drawLine(QPointF(cx - s.range * ppm, y), QPointF(cx + s.range * ppm, y));
    const int most = static_cast<int>(std::floor(s.range / tick + 1e-9));
    for (int i = -most; i <= most; ++i) {
        const double x = cx + i * tick * ppm;
        const bool numbered = i % 5 == 0;
        p.setPen(QPen(numbered ? t.text : t.muted, 1));
        p.drawLine(QPointF(x, y), QPointF(x, y + (numbered ? 9 : 5)));
        if (numbered)
            p.drawText(QRectF(x - 24, y + 10, 48, 14), Qt::AlignCenter,
                       i == 0 ? PositionBox::tr("%1 m").arg(0) : QString::number(std::abs(i * tick)));
    }
}

} // namespace rangemap

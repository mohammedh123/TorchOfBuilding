#include "PricelessLook.h"

#include <nlohmann/json.hpp>

#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPixmapCache>
#include <QRadialGradient>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace priceless {

namespace {

// Read off the owner's pictures. A card: its top left, its top right, and what it fades to. A tile: top, middle, bottom, and
// the bar along the bottom.
struct Look {
    QColor edge, glow, name;
    QColor cardTop, cardSide, cardBottom;
    QColor tileTop, tileMiddle, tileBottom, bar;
};

Look lookOf(const QString& rarity) {
    if (rarity == "crafted")
        return {"#fb62e0", "#ffc4fa", "#f98ae6", "#8b2d75", "#5e2753", "#2f2a2e", "#9c4a7e", "#6c3955", "#cc3090", "#ff50c1"};
    if (rarity == "rare")
        return {"#b06cfb", "#eec8ff", "#b09cff", "#442d84", "#2f244e", "#2b2a31", "#5c4f92", "#4a416d", "#6b58ac", "#ad79fa"};
    if (rarity == "magic")
        return {"#74e4ec", "#c4ffff", "#91e4ff", "#2c7487", "#25515b", "#292e2f", "#457c8a", "#38585f", "#2e88a6", "#65cfe3"};
    return {"#cfcfcf", "#ffffff", "#dcdcdc", "#5b5b5b", "#414141", "#2c2c2d", "#777777", "#525252", "#646464", "#9d9d9d"};
}

QColor faded(QColor c, double alpha) {
    c.setAlphaF(static_cast<float>(std::clamp(alpha, 0.0, 1.0)));
    return c;
}

// One thin line round the item: it starts at a small dot and thins out along its way. Angles in degrees, clockwise from the
// right; radii in the pattern's own size.
struct Ring {
    double angle, sweep, from, to, strength;
};

constexpr Ring kTileRings[] = {{-121, -60, 1.17, 1.08, 0.55}, {-62, 70, 1.15, 1.08, 0.55}, {-154, 120, 0.90, 0.72, 0.50},
                               {32, -80, 0.90, 0.84, 0.50},   {113, 75, 1.10, 1.02, 0.50},  {61, 60, 1.16, 1.10, 0.50}};
constexpr Ring kCardRings[] = {{-92, -165, 0.98, 1.22, 0.80}, {-128, -120, 0.84, 1.02, 0.65}, {-128, 62, 0.84, 0.66, 0.45},
                               {-152, -90, 0.66, 0.74, 0.50}, {132, -85, 0.86, 0.92, 0.50},   {178, 110, 0.62, 0.52, 0.45},
                               {-52, 85, 1.12, 1.04, 0.80},   {-32, 58, 1.00, 0.92, 0.80},    {-98, 70, 1.34, 1.24, 0.65}};

QPointF around(const QPointF& centre, double radius, double degrees) {
    const double a = degrees * std::numbers::pi / 180.0;
    return centre + QPointF(radius * std::cos(a), radius * std::sin(a));
}

void drawRings(QPainter& p, const Ring* begin, const Ring* end, const QPointF& centre, double size, const QColor& colour, double dot) {
    p.setBrush(Qt::NoBrush);
    for (const Ring* ring = begin; ring != end; ++ring) {
        constexpr int kSteps = 24;
        const QPointF start = around(centre, ring->from * size, ring->angle);
        QPointF last = start;
        for (int i = 1; i <= kSteps; ++i) {
            const double t = double(i) / kSteps;
            const QPointF next = around(centre, std::lerp(ring->from, ring->to, t) * size, ring->angle + ring->sweep * t);
            // the first piece starts at the dot's edge, not in it
            const QPointF from = i > 1 ? last : last + (next - last) * std::min(0.9, dot / std::max(0.1, std::hypot(next.x() - last.x(), next.y() - last.y())));
            p.setPen(QPen(faded(colour, ring->strength * (1.0 - t)), 1.0, Qt::SolidLine, Qt::FlatCap));
            p.drawLine(from, next);
            last = next;
        }
        p.setPen(QPen(faded(colour, ring->strength), 1.0));
        p.drawEllipse(start, dot, dot);
    }
}

// The line inside the frame: round at the top corners and dipping to a point at the top centre, `half` to each side and
// `depth` down, with the light that comes through the notch.
void drawNotch(QPainter& p, const QRectF& in, double corner, double half, double depth, const Look& look, double strength) {
    const double x = in.center().x(), top = in.top();
    QPainterPath v;
    v.moveTo(x - half, top);
    v.quadTo(x - half * 0.22, top + depth * 0.18, x, top + depth);
    v.quadTo(x + half * 0.22, top + depth * 0.18, x + half, top);
    QLinearGradient light(0, top, 0, top + depth);
    light.setColorAt(0, faded(look.edge, 0.75 * strength));
    light.setColorAt(1, faded(look.edge, 0.10 * strength));
    p.setPen(Qt::NoPen);
    p.setBrush(light);
    p.drawPath(v);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(faded(look.edge, 0.70 * strength), 1.0));
    p.drawPath(v);
    for (const double side : {-1.0, 1.0}) {
        const double edge = side < 0 ? in.left() : in.right();
        QPainterPath arc;
        arc.moveTo(edge, top + corner);
        arc.quadTo(edge, top, edge - side * corner, top);
        p.drawPath(arc);
        QPainterPath outside = arc;   // the corner beyond the line is a little lighter
        outside.lineTo(edge, top);
        outside.closeSubpath();
        p.fillPath(outside, faded(look.edge, 0.22 * strength));
    }
}

// The four-pointed spark on the notch.
void drawSpark(QPainter& p, const QPointF& at, double size, const Look& look) {
    QRadialGradient halo(at, size * 2.6);
    halo.setColorAt(0, faded(look.glow, 0.75));
    halo.setColorAt(1, faded(look.edge, 0.0));
    p.setPen(Qt::NoPen);
    p.setBrush(halo);
    p.drawEllipse(at, size * 2.6, size * 2.6);
    QPainterPath star;
    star.moveTo(at + QPointF(0, -size));
    star.quadTo(at, at + QPointF(size, 0));
    star.quadTo(at, at + QPointF(0, size));
    star.quadTo(at, at + QPointF(-size, 0));
    star.quadTo(at, at + QPointF(0, -size));
    p.fillPath(star, look.glow);
    p.fillPath(star, faded(Qt::white, 0.5));
}

// The bright frame: whole along the top, thinning out down both sides to `end` of the height.
void drawFrame(QPainter& p, const QRectF& r, double top, double side, double end, const Look& look) {
    p.fillRect(QRectF(r.left(), r.top(), r.width(), top), look.edge);
    QLinearGradient down(0, r.top(), 0, r.top() + r.height() * end);
    down.setColorAt(0, look.edge);
    down.setColorAt(0.45, faded(look.edge, 0.85));
    down.setColorAt(1, faded(look.edge, 0.0));
    p.fillRect(QRectF(r.left(), r.top() + top, side, r.height() - top), down);
    p.fillRect(QRectF(r.right() - side, r.top() + top, side, r.height() - top), down);
}

void drawTile(QPainter& p, const QRectF& r, double radius, const Look& look) {
    QPainterPath shape;
    shape.addRoundedRect(r, radius, radius);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillPath(shape, QColor("#171c21"));
    p.setClipPath(shape);
    const double band = std::max(2.0, r.width() * 0.034);
    const QRectF in = r.adjusted(band, band, -band, -1.0);
    QLinearGradient fill(in.topLeft(), in.bottomLeft());
    fill.setColorAt(0, look.tileTop);
    fill.setColorAt(0.42, look.tileMiddle);
    fill.setColorAt(0.72, look.tileMiddle);
    fill.setColorAt(1, look.tileBottom);
    p.fillRect(in, fill);
    const QPointF centre = in.center();
    p.save();
    p.setClipRect(in, Qt::IntersectClip);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(faded(look.edge, 0.10), 1.0));
    for (double ring = 0.62; ring < 1.75; ring += 0.095) p.drawEllipse(centre, ring * in.width() / 2, ring * in.width() / 2 * 1.06);
    drawRings(p, std::begin(kTileRings), std::end(kTileRings), centre, in.width() / 2, look.edge, std::max(1.4, r.width() * 0.024));
    p.restore();
    drawFrame(p, r, band, band, 0.88, look);
    drawNotch(p, in, in.width() * 0.15, in.width() * 0.24, in.width() * 0.17, look, 0.9);
    p.fillRect(QRectF(in.left(), in.bottom() - 2.5, in.width(), 2.5), look.bar);
    drawSpark(p, QPointF(in.center().x(), in.top() + band * 0.4), std::max(3.0, r.width() * 0.045), look);
}

}  // namespace

bool is(const nlohmann::json& item) {
    const auto craft = item.find("craft");
    return craft != item.end() && craft->is_object() && craft->value("kind", "crafted") == "crafted" && craft->value("ilvl", 100) >= 100;
}

QColor nameColour(const QString& rarity) { return lookOf(rarity).name; }

// Kept as a picture: an inventory has many tiles of a few kinds.
void paintTile(QPainter& p, const QRectF& r, double radius, const QString& rarity) {
    const double dpr = p.device()->devicePixelRatioF();
    const QSize size = (r.size() * dpr).toSize();
    const QString key = QString("priceless-%1-%2x%3-%4-%5").arg(rarity).arg(size.width()).arg(size.height()).arg(dpr).arg(radius);
    QPixmap picture;
    if (!QPixmapCache::find(key, &picture)) {
        picture = QPixmap(size);
        picture.setDevicePixelRatio(dpr);
        picture.fill(Qt::transparent);
        QPainter tile(&picture);
        drawTile(tile, QRectF(QPointF(0, 0), r.size()), radius, lookOf(rarity));
        tile.end();
        QPixmapCache::insert(key, picture);
    }
    p.drawPixmap(r.topLeft(), picture);
}

void paintCard(QPainter& p, const QRectF& r, double radius, const QString& rarity, const QPointF& art) {
    const Look look = lookOf(rarity);
    QPainterPath shape;
    shape.addRoundedRect(r, radius, radius);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setClipPath(shape);
    // The colour comes from the top left and is gone at the same depth on every card, however long its text.
    const double w = r.width();
    QLinearGradient fill(r.topLeft(), r.topLeft() + QPointF(w * 0.25, w * 0.63));
    fill.setColorAt(0, look.cardTop);
    fill.setColorAt(0.56, look.cardSide);
    fill.setColorAt(1, look.cardBottom);
    p.fillRect(r, fill);
    // a little below the picture's middle, which sits nearer the top than in game: the rings need the room
    drawRings(p, std::begin(kCardRings), std::end(kCardRings), art + QPointF(-3, 12), w * 0.225, look.edge, 2.1);
    drawFrame(p, r, 2.0, 2.0, 1.0, look);
    const QRectF in = r.adjusted(2.0, 2.0, -2.0, -2.0);
    drawNotch(p, in, w * 0.05, w * 0.085, w * 0.055, look, 0.8);
    drawSpark(p, QPointF(in.center().x(), in.top() + 1.5), 5.0, look);
    p.restore();
}

}  // namespace priceless

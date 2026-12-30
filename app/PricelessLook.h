#pragma once

#include <QColor>
#include <QPointF>
#include <QRectF>
#include <QString>

#include <nlohmann/json_fwd.hpp>

class QPainter;

// The game's look for Priceless gear, crafted gear of item level 100 (owner, 2026-12-30): the rarity's colour over a tile or
// the top of a card, thin rings with small dots behind the item, a bright frame with a notch at its top centre. Drawn here,
// matched to the owner's in-game pictures; GearView's tiles and cards are what use it.
namespace priceless {

// Crafted gear of item level 100, or with none saved (the Crafter opens those as 100). Legendaries never are (the game's own
// words: "non-Legendary gear that has reached Item Lv. 100"); nor is Vorax gear (owner, 2026-12-30).
bool is(const nlohmann::json& item);

QColor nameColour(const QString& rarity);   // the name on a card

// `radius`: the corners', as the App style has them.
void paintTile(QPainter& p, const QRectF& r, double radius, const QString& rarity);
// `art`: the middle of the item's picture, which the rings go round.
void paintCard(QPainter& p, const QRectF& r, double radius, const QString& rarity, const QPointF& art);

}  // namespace priceless

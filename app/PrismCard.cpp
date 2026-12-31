// The cards of Ethereal Prisms and Inverse Images, as the game's (owner's screenshots, 2026-12-31): what they say is made once
// (prismItemCard, inverseItemCard) for the talent page's hover, the inventory and the crafting windows. Each affix has the
// diamond the game gives it in its odds lists.
#include "PrismDialog.h"

#include "GameImages.h"
#include "GearView.h"
#include "Keywords.h"
#include "Lang.h"
#include "TalentEditor.h"
#include "Theme.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QRegularExpression>
#include <QVBoxLayout>

#include <algorithm>

namespace {

QString qs(const std::string& s) { return QString::fromStdString(s); }

const QColor kBlue("#1290d0"), kPurple("#a24cc4"), kOrange("#e08e24"), kRed("#d8402f");
const QColor kBoxFrame("#8f86b8"), kRuleFrame("#55504e"), kEmptyInk("#a8a29a");

// "3x4" -> "3x4 Rectangle", as the game names an area.
QString areaName(const std::string& area) { return TalentEditor::tr("%1 Rectangle").arg(qs(area.empty() ? "1x1" : area)); }

ItemCard::Row areaRow(const std::string& area) {
    ItemCard::Row row{TalentEditor::tr("Effect Area: %1").arg(areaName(area)), QColor(), false, 0};
    row.frame = kBoxFrame;
    return row;
}

// One affix, one diamond, however many lines it has.
QString affix(const QString& english) { return prismLine(english).replace(" | ", "\n"); }

// An affix without its numbers: the same one plain, amplified by a Phantasmagoria or rolled.
QString bare(QString text) {
    static const QRegularExpression numbers("[+\\-0-9.]");
    return text.remove(numbers).simplified();
}

} // namespace

QColor prismInk(const nlohmann::json& prism, bool inverse) {
    return inverse ? QColor("#ff6b62") : prism.value("rarity", "legendary") == "rare" ? QColor("#c9a0f0") : QColor("#f58a42");
}

// Slot 2: blue for the affixes a rare prism can have too, purple for the rest. Slot 3: all orange.
QColor prismMark(const nlohmann::json& prisms, int slot, const QString& text) {
    if (slot == 0) return kRed;
    if (slot == 1) return text == "2x2" ? kBlue : text == "3x4" || text == "4x3" ? kOrange : kPurple;
    if (slot == 3) return kOrange;
    const auto rare = prisms.find("rare_slot2");
    if (rare == prisms.end()) return kPurple;
    const QString own = bare(text);
    return std::any_of(rare->begin(), rare->end(), [&](const auto& t) { return bare(qs(t.template get<std::string>())) == own; }) ? kBlue : kPurple;
}

QPixmap prismDiamond(const QColor& colour) {
    constexpr int size = 72;
    QPixmap out(size, size);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(size / 2.0, size / 2.0);
    p.rotate(45);
    p.setPen(Qt::NoPen);
    p.setBrush(colour);
    p.drawRect(QRectF(-17, -17, 34, 34));
    return out;
}

// Orange for a legendary prism, purple for a rare one; its Effect Area, its Base Affix and its Random Affixes: the area's
// expansion and slots 2 and 3 (a legendary prism rolls 3, a rare one 2), empty ones as "Empty affix".
ItemCard prismItemCard(const nlohmann::json& prism, const nlohmann::json& prisms) {
    ItemCard card;
    card.name = prismShown(prism);
    card.translated = !lang::english();
    const bool legendary = prism.value("rarity", "legendary") != "rare";
    card.rarity = legendary ? "legendary" : "rare";
    card.typeLine = TalentEditor::tr("Prism");
    card.picture = prismPicture(prism);
    card.bands = true;
    card.rows.push_back(areaRow(prism.value("area", "")));
    card.headings[1] = TalentEditor::tr("Base Affix");
    const auto base = [&](const QString& text) { card.rows.push_back({text, prismMark(prisms, 0, {}), false, 1}); };
    if (const QString text = qs(prism.value("base_text", "")); !text.trimmed().isEmpty()) base(affix(text));
    else {   // one saved before its base was kept
        for (const auto& l : prism.value("core_replace", nlohmann::json::array()))
            base(PrismDialog::tr("Replaces the core talent: %1").arg(lang::line(qs(l.get<std::string>()))));
        for (const auto& l : prism.value("core_add", nlohmann::json::array()))
            base(PrismDialog::tr("Core talent gains: %1").arg(lang::line(qs(l.get<std::string>()))));
    }
    std::vector<ItemCard::Row> random;
    if (const std::string area = prism.value("area", ""); !area.empty() && area != "1x1")
        random.push_back({lang::line(qs("The area of effect expands to " + area + " Rectangle")), prismMark(prisms, 1, qs(area)), false, 2});
    if (const QString text = qs(prism.value("slot2", "")); !text.trimmed().isEmpty()) random.push_back({affix(text), prismMark(prisms, 2, text), false, 2});
    if (const QString text = savedSlot3(prism, "slot3"); !text.trimmed().isEmpty()) random.push_back({affix(text), prismMark(prisms, 3, text), false, 2});
    const int most = legendary ? 3 : 2;
    card.headings[2] = (lang::name("Random Affix") + " (%1/%2)").arg(std::min<int>(int(random.size()), most)).arg(most);
    card.rows.insert(card.rows.end(), random.begin(), random.end());
    for (int k = int(random.size()); k < most; ++k) {
        ItemCard::Row empty{TalentEditor::tr("Empty affix"), kOrange, false, 2, kEmptyInk};
        empty.hollow = true;
        card.rows.push_back(empty);
    }
    card.headings[3] = PrismDialog::tr("Other affixes");   // typed in before prisms were crafted
    for (const auto& l : prism.value("lines", nlohmann::json::array())) card.rows.push_back({prismLine(qs(l.get<std::string>())), kEmptyInk, false, 3});
    return card;
}

// Red, its 3x3 area, what it does in orange, and its three effects: a Tempered one framed with a red diamond, another with a
// gold one.
ItemCard inverseItemCard(const nlohmann::json& inverse) {
    ItemCard card;
    card.name = lang::name("Inverse Image");
    card.translated = !lang::english();
    card.rarity = "vorax";
    card.typeLine = TalentEditor::tr("Prism");
    card.picture = prismImage("Inverse Image");
    card.bands = true;
    card.rows.push_back(areaRow("3x3"));
    ItemCard::Row rule{lang::text("Reflects all Talents within the range to the mirrored area. All Talents within the reflected area have no prerequisites."),
                       QColor(), false, 1, QColor("#f0a020")};
    rule.frame = kRuleFrame;
    card.rows.push_back(rule);
    card.headings[2] = lang::name("Fixed Affix");
    const char* const keys[] = {"micro", "medium", "legendary"};
    for (int i = 0; i < 3; ++i) {
        const double effect = inverse.value(keys[i], -100.0);
        ItemCard::Row row{reflectedLine(i, effect), effect > -100.0 ? kRed : QColor("#d08a2c"), false, 2};
        row.frame = effect > -100.0 ? QColor("#46549c") : QColor(Qt::transparent);
        card.rows.push_back(row);
    }
    return card;
}

QFrame* prismCard(const nlohmann::json& prism, bool inverse, const nlohmann::json& prisms) {
    const ItemCard card = inverse ? inverseItemCard(prism) : prismItemCard(prism, prisms);
    const bool legendary = prism.value("rarity", "legendary") != "rare";
    const QString border = inverse ? "#d04848" : legendary ? "#c87a3a" : "#9a6fd0";
    const QString top = inverse ? "#7a2222" : legendary ? "#70421c" : "#4a2f6e";
    auto* frame = new QFrame;
    frame->setObjectName("prismCard");
    frame->setFixedWidth(300);
    frame->setStyleSheet(QString("#prismCard { border: 2px solid %1; border-radius: %3px; background: qlineargradient(x1:0, y1:0, "
                                 "x2:0, y2:1, stop:0 %2, stop:0.35 #2a2622, stop:1 #1d1b1f); }")
                             .arg(border, top).arg(theme::radius()));
    const auto label = [](const QString& text, const QString& style) {
        auto* l = new keywords::Label(text);
        l->setWordWrap(true);
        l->setStyleSheet("QLabel { " + style + " }");
        return l;
    };
    auto* v = new QVBoxLayout(frame);
    // The name and what it is, with its picture on the right.
    auto* head = new QHBoxLayout;
    auto* words = new QVBoxLayout;
    words->addWidget(label(card.name, QString("color: %1; font-size: 18px; font-weight: bold;").arg(prismInk(prism, inverse).name())));
    words->addWidget(label(card.typeLine, "color: #b8bcc4;"));
    words->addStretch(1);
    head->addLayout(words, 1);
    if (!card.picture.isNull()) {
        auto* picture = new QLabel;
        picture->setObjectName("prismCardPicture");
        picture->setPixmap(card.picture.scaled(QSize(68, 68), Qt::KeepAspectRatio, Qt::SmoothTransformation));
        head->addWidget(picture, 0, Qt::AlignTop | Qt::AlignRight);
    }
    v->addLayout(head);
    for (std::size_t i = 0; i < card.rows.size(); ++i) {
        const ItemCard::Row& row = card.rows[i];
        if (const auto band = card.headings.find(row.section); band != card.headings.end() && (i == 0 || card.rows[i - 1].section != row.section))
            v->addWidget(label(band->second, "color: #bdb8b2; padding: 4px 6px; background: rgba(255, 255, 255, 28);"));
        auto* text = label(row.text, QString("color: %1;").arg(row.textColor.isValid() ? row.textColor.name() : "#ece5dc"));
        QFrame* box = cardBox(row);
        auto* line = static_cast<QHBoxLayout*>(box->layout());
        if (row.marker.isValid()) {
            auto* mark = new QLabel(QString::fromUtf8(row.hollow ? "◇" : "◆"));
            mark->setObjectName("prismMark");
            mark->setProperty("mark", row.marker.name());
            mark->setStyleSheet(QString("QLabel { color: %1; }").arg(row.marker.name()));
            line->addWidget(mark, 0, Qt::AlignTop);
        } else if (row.section == 0) {
            text->setAlignment(Qt::AlignCenter);
        }
        line->addWidget(text, 1);
        v->addWidget(box);
    }
    v->addStretch(1);
    return frame;
}

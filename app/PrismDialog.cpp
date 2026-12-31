#include "PrismDialog.h"
#include "CraftBoard.h"
#include "CraftUndo.h"
#include "DpsStrip.h"
#include "GameImages.h"
#include "Keywords.h"
#include "Lang.h"
#include "ModDps.h"
#include "Theme.h"
#include "ValueSlider.h"

#include "CraftDialog.h"

#include <QAbstractItemView>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace {

QString qs(const std::string& s) { return QString::fromStdString(s); }

std::vector<double> valuesOf(const nlohmann::json& j) {
    std::vector<double> v;
    if (j.is_array())
        for (const auto& x : j) v.push_back(x.get<double>());
    return v;
}

QString shortLabel(const QString& text) {
    QString t = text;
    t.replace(" | ", "; ");
    return t.size() > 140 ? t.left(139) + "…" : t;
}

QStringList splitLines(const QString& resolved) {
    QStringList out;
    for (const QString& l : resolved.split(" | "))
        if (!l.trimmed().isEmpty()) out << l.trimmed();
    return out;
}

} // namespace

// A saved slot 3 text as prisms.json has it now: Effortless Command's mutation was tlidb's bare id before 0.12.11.
QString savedSlot3(const nlohmann::json& prism, const char* key) {
    return qs(prism.value(key, "")).replace(QRegularExpression(": 1204411023$"), ": [Effortless Command] +1000 Max Energy");
}

PrismDialog::PrismDialog(const nlohmann::json& prisms, const nlohmann::json& prism, QWidget* parent)
    : QDialog(parent), prisms_(prisms), old_(prism.is_object() ? prism : nlohmann::json::object()) {
    setWindowTitle(old_.empty() ? tr("Craft an Ethereal Prism") : tr("Ethereal Prism affixes"));
    setMinimumSize(760, 480);   // the card goes under the slots there
    resize(1180, 760);
    auto* outer = new QVBoxLayout(this);

    // The choices: lists out of sight, picked on the board.
    auto* lists = new QWidget(this);
    lists->hide();
    auto* hidden = new QVBoxLayout(lists);
    rarity_ = new QComboBox;
    rarity_->addItem(tr("Rare (purple): slots 1 and 2"), "rare");
    rarity_->addItem(tr("Legendary: slots 1, 2 and 3"), "legendary");
    base_ = new QComboBox;
    area_ = new QComboBox;
    area_->addItem(tr("(None)"), QString());
    for (const auto& a : prisms_["area"]) area_->addItem(tr("%1 (columns x rows)").arg(qs(a.get<std::string>())), qs(a.get<std::string>()));
    slot2_ = new QComboBox;
    slot3_ = new QComboBox;
    for (QComboBox* box : {rarity_, base_, area_, slot2_, slot3_}) hidden->addWidget(box);
    baseRoll_ = new RollEditor;
    slot2Roll_ = new RollEditor;
    slot3Roll_ = new RollEditor;
    for (RollEditor* roll : {slot2Roll_, slot3Roll_})
        roll->setPreviewFormat([](const QString& text, const std::vector<double>& values) { return prismLine(RollEditor::resolve(text, values)).replace(" | ", "\n"); });
    for (RollEditor* roll : {baseRoll_, slot2Roll_, slot3Roll_}) roll->showInLanguage();
    extra_ = new QPlainTextEdit;
    extra_->setObjectName("prismExtra");
    extra_->setPlaceholderText(tr("Affixes, one per row, as shown in game"));
    buildBoard(outer);

    undo_ = new CraftUndo(this, [this] { return this->prism(); }, [this](const nlohmann::json& p) {
        load(p);
        edited();
    });
    auto* bottom = new QHBoxLayout;
    bottom->addWidget(undo_->buttons());
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    bottom->addWidget(buttons, 1);
    outer->addLayout(bottom);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    load(old_);
    connect(rarity_, &QComboBox::currentIndexChanged, this, [this] {
        if (loading_) return;
        fillBases();
        fillSlot2();
        fillSlot3();
        updateRolls();
    });
    connect(base_, &QComboBox::currentIndexChanged, this, [this] {
        if (loading_) return;
        fillSlot2();
        fillSlot3();
        updateRolls();
    });
    for (QComboBox* box : {slot2_, slot3_})
        connect(box, &QComboBox::currentIndexChanged, this, [this] {
            if (!loading_) updateRolls();
        });
    for (QComboBox* box : {rarity_, base_, area_, slot2_, slot3_}) connect(box, &QComboBox::currentIndexChanged, this, &PrismDialog::edited);
    for (RollEditor* roll : {baseRoll_, slot2Roll_, slot3Roll_}) connect(roll, &RollEditor::changed, this, &PrismDialog::edited);
    connect(extra_, &QPlainTextEdit::textChanged, this, &PrismDialog::edited);
    undo_->reset();
    opened_ = this->prism();
    refreshBoard();
}

// A saved prism on the board.
void PrismDialog::load(const nlohmann::json& p) {
    loading_ = true;
    const auto& bases = prisms_["base"];
    rarity_->setCurrentIndex(p.value("rarity", "legendary") == "rare" ? 0 : 1);
    base_->setCurrentIndex(0);
    fillBases();
    for (int i = 0; i < base_->count(); ++i)
        if (base_->itemData(i).toInt() >= 0 && bases[base_->itemData(i).toInt()].value("text", "") == p.value("base_text", "")) base_->setCurrentIndex(i);
    area_->setCurrentIndex(std::max(0, area_->findData(qs(p.value("area", "")))));
    fillSlot2();
    fillSlot3();
    // A saved affix its base does not offer (picked before 2026-12-31) stays as it is.
    const auto put = [](QComboBox* box, const QString& text, bool known) {
        if (known && box->findData(text) < 0) box->addItem(shortLabel(prismLine(text)), text);
        box->setCurrentIndex(std::max(0, box->findData(text)));
    };
    const QString slot2 = qs(p.value("slot2_text", "")).replace(QRegularExpression(": 26\\.5% Numbed Effect$"), ": +26% Numbed Effect"),   // tlidb's number, before 2026-12-31
                  slot3 = savedSlot3(p, "slot3_text");
    const auto &all2 = prisms_["slot2"], &all3 = prisms_["slot3"];
    put(slot2_, slot2, std::any_of(all2.begin(), all2.end(), [&](const auto& s) { return qs(s.template get<std::string>()) == slot2; }));
    put(slot3_, slot3, std::any_of(all3.begin(), all3.end(), [&](const auto& s) { return s.value("kind", "") != "mutation" && qs(s.value("text", "")) == slot3; }));
    QStringList extra;
    for (const auto& l : p.value("lines", nlohmann::json::array())) extra << qs(l.get<std::string>());
    if (extra_->toPlainText() != extra.join('\n')) extra_->setPlainText(extra.join('\n'));
    updateRolls();
    baseRoll_->setText(baseRoll_->text(), valuesOf(p.value("base_values", nlohmann::json())));
    slot2Roll_->setText(slot2Roll_->text(), valuesOf(p.value("slot2_values", nlohmann::json())));
    slot3Roll_->setText(slot3Roll_->text(), valuesOf(p.value("slot3_values", nlohmann::json())));
    loading_ = false;
}

void PrismDialog::edited() {
    if (loading_) return;
    refreshBoard();
    if (modDps_) modDps_->refresh();
    undo_->note();
}

// The base affixes a prism of this rarity can roll (owner): the ones that add to the core talent (Haze types)
// only come on rare prisms, a Phantasmagoria is always legendary (2026-12-31); replacements such as Spell Ripple or Hare's Agility on either.
void PrismDialog::fillBases() {
    const int keep = base_->count() ? base_->currentData().toInt() : -1;
    const bool legendary = rarity_->currentData().toString() == "legendary";
    const QSignalBlocker block(base_);
    base_->clear();
    base_->addItem(tr("(None / not crafted)"), -1);
    const auto& bases = prisms_["base"];
    for (std::size_t i = 0; i < bases.size(); ++i) {
        const std::string kind = bases[i].value("kind", "");
        if (legendary ? kind == "addition" : kind == "amplify") continue;
        QStringList added;
        if (kind == "addition")
            for (const auto& l : bases[i]["lines"]) added << lang::line(qs(l.get<std::string>()));
        QString label = kind == "replacement" ? tr("Replace core talent with %1").arg(lang::name(qs(bases[i].value("core", ""))))
                        : kind == "addition" ? tr("Add to core talent: %1").arg(added.join(","))
                                             : prismLine(qs(bases[i].value("text", "")));
        base_->addItem(shortLabel(label), static_cast<int>(i));
    }
    base_->setCurrentIndex(std::max(0, base_->findData(keep)));
}

// A Phantasmagoria's affixes have its +75% in their numbers already; every other prism has the plain ones (owner,
// 2026-12-31; tlidb lists them apart: prisms.json "amplified", plain -> boosted).
bool PrismDialog::offered(int base, const QString& text) const { return forBase(base, text) == text; }

QString PrismDialog::forBase(int base, const QString& text) const {
    const auto twins = prisms_.find("amplified");
    if (twins == prisms_.end() || text.isEmpty()) return text;
    const std::string from = text.toStdString();
    if (base >= 0 && prisms_["base"][base].value("kind", "") == "amplify") return qs(twins->value(from, from));
    for (const auto& [plain, boosted] : twins->items())
        if (boosted == from) return qs(plain);
    return text;
}

// Slot 2's effects, on a rare prism the 32 it can roll (owner, 2026-12-31); the one chosen keeps its place when the base
// affix changes its numbers.
void PrismDialog::fillSlot2() {
    const int b = base_->currentData().toInt();
    const QString keep = forBase(b, slot2_->currentData().toString());
    const QSignalBlocker block(slot2_);
    slot2_->clear();
    slot2_->addItem(tr("(None)"), QString());
    const bool rare = rarity_->currentData().toString() == "rare" && prisms_.contains("rare_slot2");
    for (const auto& s : prisms_[rare ? "rare_slot2" : "slot2"])
        if (const QString text = qs(s.get<std::string>()); offered(b, text)) slot2_->addItem(shortLabel(prismLine(text)), text);
    slot2_->setCurrentIndex(std::max(0, slot2_->findData(keep)));
}

// Slot 3's legendary effects (owner): a core talent mutation only for the core talent the base affix brings
// ("[Spell Ripple] ..." with "Replace core talent with Spell Ripple"); the other effects with any base.
void PrismDialog::fillSlot3() {
    const int b = base_->currentData().toInt();
    const QString keep = forBase(b, slot3_->currentData().toString());
    const std::string core = b >= 0 && prisms_["base"][b].value("kind", "") == "replacement" ? prisms_["base"][b].value("core", "") : "";
    const QSignalBlocker block(slot3_);
    slot3_->clear();
    slot3_->addItem(tr("(None)"), QString());
    for (const auto& s : prisms_["slot3"]) {
        const std::string text = s.value("text", "");
        if (s.value("kind", "") == "mutation" && (core.empty() || text.find("[" + core + "]") == std::string::npos)) continue;
        if (!offered(b, qs(text))) continue;
        slot3_->addItem(shortLabel(prismLine(qs(text))), qs(text));
    }
    slot3_->setCurrentIndex(std::max(0, slot3_->findData(keep)));
}

QString PrismDialog::baseLines(int b) const {
    if (b < 0) return {};
    const auto& base = prisms_["base"][b];
    QStringList lines;
    if (base.value("kind", "") == "addition") {
        for (const auto& l : base["lines"]) lines << qs(l.get<std::string>());
    } else if (base.value("kind", "") == "replacement" && prisms_["replacements"].contains(base.value("core", ""))) {
        for (const auto& l : prisms_["replacements"][base.value("core", "")]) lines << qs(l.get<std::string>());
    }
    return lines.join(" | ");
}

void PrismDialog::updateRolls() {
    const QString baseText = baseLines(base_->currentData().toInt());
    if (baseText != baseRoll_->text()) baseRoll_->setText(baseText);
    if (slot2_->currentData().toString() != slot2Roll_->text()) slot2Roll_->setText(slot2_->currentData().toString());
    const bool legendary = rarity_->currentData().toString() == "legendary";
    slot3_->setEnabled(legendary);
    const QString slot3 = legendary ? slot3_->currentData().toString() : QString();
    if (slot3 != slot3Roll_->text()) slot3Roll_->setText(slot3);
}

nlohmann::json PrismDialog::prism() const { return prismOf(choice()); }

nlohmann::json PrismDialog::accepted() const {
    nlohmann::json now = prism();
    return !old_.empty() && now == opened_ ? old_ : now;
}

PrismDialog::Choice PrismDialog::choice() const {
    Choice c;
    c.rarity = rarity_->currentData().toString().toStdString();
    c.base = base_->currentData().toInt();
    c.baseText = baseRoll_->text();
    c.baseValues = baseRoll_->values();
    c.area = area_->currentData().toString();
    c.slot2 = slot2_->currentData().toString();
    c.slot2Values = slot2Roll_->values();
    if (slot3_->isEnabled()) c.slot3 = slot3_->currentData().toString();
    c.slot3Values = slot3Roll_->values();
    for (const QString& l : extra_->toPlainText().split('\n'))
        if (!l.trimmed().isEmpty()) c.extra << l.trimmed();
    return c;
}

nlohmann::json PrismDialog::prismOf(const Choice& c) const {
    nlohmann::json p = {{"rarity", c.rarity}};
    if (old_.contains("slot")) p["slot"] = old_["slot"];   // an installed prism stays where it is
    p["lines"] = nlohmann::json::array();
    for (const QString& l : c.extra) p["lines"].push_back(l.toStdString());

    const std::string slot3Raw = c.slot3.toStdString();
    const bool mutation = slot3Raw.find("Mutated Core Talents") != std::string::npos;
    const int b = c.base;
    if (b >= 0) {
        const auto& base = prisms_["base"][b];
        const std::string kind = base.value("kind", "");
        p["base_text"] = base.value("text", "");
        p["base_values"] = c.baseValues;
        nlohmann::json lines = nlohmann::json::array();
        for (const QString& l : splitLines(RollEditor::resolve(c.baseText, c.baseValues))) lines.push_back(l.toStdString());
        if (kind == "amplify") p["amplify"] = true;
        // A replacement core talent replaces the page's core talent; with a mutation in slot 3 it is
        // added on top instead, once (owner): the mutation's own text below brings it.
        else if (kind == "replacement" && !mutation) p["core_replace"] = lines;
        else if (kind != "replacement") p["core_add"] = lines;
        if (kind == "replacement" && !mutation) p["core"] = base.value("core", "");   // the page's only core option
    }
    if (!c.area.isEmpty()) p["area"] = c.area.toStdString();
    if (!c.slot2.isEmpty()) {
        p["slot2_text"] = c.slot2.toStdString();
        p["slot2_values"] = c.slot2Values;
        p["slot2"] = RollEditor::resolve(c.slot2, c.slot2Values).toStdString();
    }
    if (!slot3Raw.empty()) {
        p["slot3_text"] = slot3Raw;
        p["slot3_values"] = c.slot3Values;
        p["slot3"] = RollEditor::resolve(c.slot3, c.slot3Values).toStdString();
        // A mutation adds its named core talent's effect to the page's core talent.
        if (mutation) {
            static const QRegularExpression named(R"(\[[^\]]+\]\s*(.*)$)");
            const auto m = named.match(RollEditor::resolve(c.slot3, c.slot3Values));
            if (m.hasMatch()) {
                if (!p.contains("core_add")) p["core_add"] = nlohmann::json::array();
                for (const QString& l : splitLines(m.captured(1))) p["core_add"].push_back(l.toStdString());
            }
        }
    }
    // Named as in game: after the core talent a replacement brings, "Phantasmagoria" for the one that amplifies its
    // Random Affixes (tlidb's Ethereal_Prism_Phantasmagoria), "Haze" for the ones that add to the core talent, else
    // plain "Ethereal Prism".
    p["name"] = old_.value("name", "Ethereal Prism");
    if (b >= 0 && prisms_["base"][b].value("kind", "") == "replacement")
        p["name"] = "Ethereal Prism: " + prisms_["base"][b].value("core", "");
    else if (b >= 0 && prisms_["base"][b].value("kind", "") == "amplify")
        p["name"] = "Ethereal Prism: Phantasmagoria";
    else if (b >= 0 && prisms_["base"][b].value("kind", "") == "addition")
        p["name"] = "Ethereal Prism: Haze";
    else if (old_.value("name", "").rfind("Ethereal Prism: ", 0) == 0 && old_.value("base_text", "") != p.value("base_text", ""))
        p["name"] = "Ethereal Prism";
    return p;
}

// --- DPS values ----------------------------------------------------------------------------------

namespace {

// Nothing is worked out with the prism nowhere on the tree.
void useDps(ModDps* modDps, const PrismDps& dps, std::function<ModDpsPass()> collect) {
    if (dps.with && dps.dps) modDps->setFunctions(dps.dps, std::move(collect));
}

// The strip under the board: against the prism as it was when the window opened.
void useStrip(DpsStrip* strip, const PrismDps& dps, std::function<nlohmann::json()> now) {
    if (!dps.with || !dps.dps) return;
    strip->setFunctions(dps.dps, [with = dps.with, now] { return with(now()); });
    strip->setBase(dps.with(now()), PrismDialog::tr("Before these changes"));
}

} // namespace

void PrismDialog::setDps(PrismDps dps) {
    dps_ = std::move(dps);
    if (!modDps_) {
        modDps_ = new ModDps(this);
        findChild<QDialogButtonBox*>()->addButton(ModDps::ownBox(), QDialogButtonBox::ResetRole);
    }
    useDps(modDps_, dps_, [this] { return modDpsPass(); });
    useStrip(strip_, dps_, [this] { return prism(); });
    refreshBoard();
}

ModDpsPass PrismDialog::modDpsPass() {
    const Choice now = choice();
    ModDpsPass pass;
    pass.key = prismOf(now).dump();
    pass.build = [this, now] { return dps_.with(prismOf(now)); };
    const auto ask = [&](const QString& id, const Choice& c, bool own) {
        ModDpsAsk a;
        a.id = id;
        a.own = own;
        const nlohmann::json p = prismOf(c);
        a.key = p.dump();
        a.build = [this, p] { return dps_.with(p); };
        return a;
    };
    const auto own = [&](const QString& id, const Choice& c, QWidget* at, std::function<void(const ModDpsValue&)> show) {
        ModDpsAsk a = ask(id, c, true);
        a.show = std::move(show);
        a.onScreen = ModDps::onScreen(at);
        pass.asks.push_back(std::move(a));
    };
    const auto entry = [&](const QString& id, const Choice& c, QComboBox* box, int k) {
        const QString text = box->itemText(k);
        ModDpsAsk a = ask(id + " " + text, c, false);
        if (k == box->currentIndex()) a.key = pass.key;
        const int slot = box == base_ ? 0 : box == area_ ? 1 : box == slot2_ ? 2 : 3;
        a.show = [this, slot, k](const ModDpsValue& v) { showEntryDps(slot, k, v); };
        a.onScreen = [this, slot, k] {
            if (slot == 1) return slot_ == 1;
            PickRow* row = rowFor(slot, k);
            return row && !row->visibleRegion().isEmpty();
        };
        pass.asks.push_back(std::move(a));
    };
    const auto ownOf = [this](int slot, RollEditor* roll) {
        return [this, slot, roll](const ModDpsValue& v) {
            slots_[slot]->setDps(v);
            if (roll) roll->setDps(v);
        };
    };
    // The base affix; one that brings no core talent takes a mutation of it out of slot 3 (fillSlot3).
    const auto based = [&](int b) {
        Choice c = now;
        c.base = b;
        c.baseText = baseLines(b);
        c.baseValues = RollEditor::defaults(c.baseText);
        for (auto [text, values] : {std::pair{&c.slot2, &c.slot2Values}, std::pair{&c.slot3, &c.slot3Values}})
            if (const QString own = forBase(b, *text); own != *text) {   // Phantasmagoria's numbers, or the plain ones
                *text = own;
                *values = RollEditor::defaults(own);
            }
        const std::string core = b >= 0 && prisms_["base"][b].value("kind", "") == "replacement" ? prisms_["base"][b].value("core", "") : "";
        for (const auto& s : prisms_["slot3"])
            if (s.value("kind", "") == "mutation" && qs(s.value("text", "")) == c.slot3 &&
                (core.empty() || !c.slot3.contains("[" + qs(core) + "]")))
                c.slot3.clear();
        return c;
    };
    if (now.base >= 0) own("base", based(-1), slots_[0], ownOf(0, baseRoll_));
    else slots_[0]->clearDps();
    for (int k = 0; k < base_->count(); ++k) entry("base", based(base_->itemData(k).toInt()), base_, k);
    const auto areaed = [&](const QString& area) {
        Choice c = now;
        c.area = area;
        return c;
    };
    if (now.area.isEmpty()) slots_[1]->clearDps();
    else own("area", areaed({}), slots_[1], ownOf(1, nullptr));
    for (int k = 0; k < area_->count(); ++k) entry("area", areaed(area_->itemData(k).toString()), area_, k);
    for (const bool second : {true, false}) {
        QComboBox* box = second ? slot2_ : slot3_;
        RollEditor* roll = second ? slot2Roll_ : slot3Roll_;
        if (!box->isEnabled()) {
            slots_[3]->clearDps();
            continue;
        }
        const QString id = second ? "slot2" : "slot3";
        const auto with = [&](const QString& text) {
            Choice c = now;
            (second ? c.slot2 : c.slot3) = text;
            (second ? c.slot2Values : c.slot3Values) = RollEditor::defaults(text);
            return c;
        };
        if (!(second ? now.slot2 : now.slot3).isEmpty()) own(id, with({}), slots_[second ? 2 : 3], ownOf(second ? 2 : 3, roll));
        else slots_[second ? 2 : 3]->clearDps();
        for (int k = 0; k < box->count(); ++k) entry(id, with(box->itemData(k).toString()), box, k);
    }
    return pass;
}

ModDpsValue PrismDialog::shownDps(const QString& id) const { return modDps_ ? modDps_->last(id) : ModDpsValue{}; }

// --- Prism inventory -----------------------------------------------------------------------------

QString prismName(const nlohmann::json& prism) {
    // A Phantasmagoria or a Haze saved before it had its name goes by its base: "+75% to the effects of Random Affixes on
    // this Prism", "Adds an additional effect to the Core Talent on the ...".
    const std::string name = prism.value("name", "Ethereal Prism");
    if (name == "Ethereal Prism") {
        const std::string base = prism.value("base_text", "");
        if (base.find("to the effects of Random Affixes on this Prism") != std::string::npos) return "Ethereal Prism: Phantasmagoria";
        if (base.starts_with("Adds an additional effect to the Core Talent")) return "Ethereal Prism: Haze";
    }
    return qs(name);
}

QPixmap prismPicture(const nlohmann::json& prism) { return prismImage(prismName(prism).toStdString(), prism.value("rarity", "legendary") == "rare"); }

QString prismShown(const nlohmann::json& prism) {
    const QString name = prismName(prism);
    return name == "Ethereal Prism" ? PrismDialog::tr("Ethereal Prism") : lang::name(name);
}

QString prismLine(const QString& english) {
    if (lang::english()) {
        // tlidb leaves the plus off a Phantasmagoria's amplified numbers; the game shows it: "+3.5% Defense" (owner, 2026-12-31).
        static const QRegularExpression unsigned_(R"((also gain: | \| )(\d+\.\d))");
        return english.contains("also gain: ") ? QString(english).replace(unsigned_, "\\1+\\2") : english;
    }
    // A mutation as the prism names it, "... Talent Panel: [Effortless Command] +1000 Max Energy": the game text has the parts.
    static const QRegularExpression named(R"(^(.*: )\[([^\]]+)\]\s*(.*)$)");
    QStringList out;
    for (const QString& part : english.split(" | ")) {
        QString shown = lang::text(part);
        if (const auto m = named.match(part); shown == part && m.hasMatch())
            if (QString lead = lang::line(m.captured(1) + "1"); lead.endsWith('1') && !lead.startsWith(m.captured(1)))
                shown = lead.chopped(1) + "[" + lang::name(m.captured(2)) + "] " + lang::line(m.captured(3));
        out << shown;
    }
    const QString whole = lang::text(english);   // two parts that are one line together
    return whole.count(" | ") < out.size() - 1 ? whole : out.join(" | ");
}

QStringList prismSummary(const nlohmann::json& prism) {
    QStringList out;
    out << (prism.value("rarity", "legendary") == "rare" ? PrismDialog::tr("Rare prism") : PrismDialog::tr("Legendary prism"));
    out << PrismDialog::tr("Effect Area: %1").arg(prism.contains("area") ? qs(prism.value("area", "")) : PrismDialog::tr("none"));
    if (prism.value("amplify", false)) out << PrismDialog::tr("Base: %1").arg(prismLine(qs(prism.value("base_text", ""))));
    for (const auto& l : prism.value("core_replace", nlohmann::json::array()))
        out << PrismDialog::tr("Replaces the core talent: %1").arg(lang::line(qs(l.get<std::string>())));
    for (const auto& l : prism.value("core_add", nlohmann::json::array()))
        out << PrismDialog::tr("Core talent gains: %1").arg(lang::line(qs(l.get<std::string>())));
    if (prism.contains("slot2")) out << prismLine(qs(prism.value("slot2", "")));
    if (prism.contains("slot3")) out << prismLine(savedSlot3(prism, "slot3"));
    for (const auto& l : prism.value("lines", nlohmann::json::array())) out << prismLine(qs(l.get<std::string>()));
    return out;
}

PrismInventoryDialog::PrismInventoryDialog(const nlohmann::json& prisms, nlohmann::json& inventory, bool inverse,
                                           const QString& installed, bool canInstall, QWidget* parent)
    : QDialog(parent), prisms_(prisms), inventory_(inventory), inverse_(inverse), canInstall_(canInstall) {
    setWindowTitle(inverse ? tr("Select the Inverse Image") : tr("Select the Prism"));
    resize(1000, 560);
    setStyleSheet(QString("QDialog { background: %1; } QLabel { color: %2; }")
                      .arg(theme::current().window.name(), theme::current().text.name()));
    auto* layout = new QVBoxLayout(this);
    auto* note = new QLabel(!installed.isEmpty() ? installed
                            : inverse ? tr("Pick an Inverse Image and press Install, then click a talent to place it.")
                                      : tr("Pick a prism and press Install, then click a talent to place it."));
    note->setWordWrap(true);
    layout->addWidget(note);
    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setStyleSheet("QScrollArea { background: transparent; border: none; }");
    cards_ = new QWidget;
    cards_->setObjectName("prismCards");
    cards_->setStyleSheet("#prismCards { background: transparent; }");
    new QHBoxLayout(cards_);
    scroll->setWidget(cards_);
    layout->addWidget(scroll, 1);
    auto* buttons = new QHBoxLayout;
    auto* craft = new QPushButton(inverse ? tr("Add an Inverse Image...") : tr("Craft a new prism..."));
    auto* close = new QPushButton(tr("Close"));
    buttons->addWidget(craft);
    buttons->addStretch(1);
    buttons->addWidget(close);
    layout->addLayout(buttons);
    connect(craft, &QPushButton::clicked, this, [this] {
        if (inverse_) {
            InverseDialog dialog(nlohmann::json::object(), this);
            dialog.setDps(dps_);
            if (dialog.exec() != QDialog::Accepted) return;
            inventory_.push_back(dialog.inverse());
        } else {
            PrismDialog dialog(prisms_, nlohmann::json::object(), this);
            dialog.setDps(dps_);
            if (dialog.exec() != QDialog::Accepted) return;
            inventory_.push_back(dialog.prism());
        }
        showCards();
    });
    connect(close, &QPushButton::clicked, this, &QDialog::reject);
    showCards();
}

void PrismInventoryDialog::showCards() {
    auto* row = static_cast<QHBoxLayout*>(cards_->layout());
    while (QLayoutItem* item = row->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    if (inventory_.empty()) {
        auto* empty = new QLabel(inverse_ ? tr("No Inverse Images yet. Add one to install it.") : tr("No prisms yet. Craft one to install it."));
        empty->setStyleSheet(QString("QLabel { color: %1; font-size: 15px; }").arg(theme::current().muted.name()));
        row->addWidget(empty);
    }
    for (int i = 0; i < static_cast<int>(inventory_.size()); ++i) {
        const nlohmann::json& prism = inventory_[i];
        QFrame* card = prismCard(prism, inverse_, prisms_);
        auto* v = static_cast<QVBoxLayout*>(card->layout());
        auto* actions = new QHBoxLayout;
        auto* edit = new QPushButton(tr("Edit"));
        auto* drop = new QPushButton(tr("Delete"));
        auto* install = new QPushButton(tr("Install"));
        install->setObjectName(QString("install%1").arg(i));
        install->setEnabled(canInstall_);
        install->setStyleSheet(QString("QPushButton { color: #1b1b1b; font-weight: bold; padding: 6px 18px; border: none; "
                                       "border-radius: %1px; background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #f0c040, "
                                       "stop:1 #e0a020); } QPushButton:hover { background: qlineargradient(x1:0, y1:0, x2:1, y2:0, "
                                       "stop:0 #ffd866, stop:1 #f4b838); } QPushButton:pressed { background: #c88a10; } "
                                       "QPushButton:disabled { color: #6a6e76; background: #3a3d44; }")
                                   .arg(theme::radiusSmall()));
        install->setCursor(Qt::PointingHandCursor);
        actions->addWidget(edit);
        actions->addWidget(drop);
        actions->addStretch(1);
        actions->addWidget(install);
        v->addLayout(actions);
        connect(edit, &QPushButton::clicked, this, [this, i] {
            if (inverse_) {
                InverseDialog dialog(inventory_[i], this);
                dialog.setDps(dps_);
                if (dialog.exec() != QDialog::Accepted) return;
                inventory_[i] = dialog.inverse();
            } else {
                PrismDialog dialog(prisms_, inventory_[i], this);
                dialog.setDps(dps_);
                if (dialog.exec() != QDialog::Accepted) return;
                inventory_[i] = dialog.accepted();
            }
            showCards();
        });
        connect(drop, &QPushButton::clicked, this, [this, i] {
            inventory_.erase(inventory_.begin() + i);
            showCards();
        });
        connect(install, &QPushButton::clicked, this, [this, i] {
            chosen_ = i;
            accept();
        });
        row->addWidget(card);
    }
    row->addStretch(1);
}

// --- Inverse Image -------------------------------------------------------------------------------

namespace {
const char* kInverseKeys[] = {"micro", "medium", "legendary"};
const int kInverseMax[] = {200, 100, 50};   // Tempered ranges (owner): -100 up to these
} // namespace

// The game text has the line with its minus sign only ("-#% all reflected ...").
QString reflectedLine(int i, double value) {
    static const char* const kinds[] = {"Micro", "Medium", "Legendary Medium"};
    const QString line = lang::line(QString("-100% all reflected %1 Talent Effects").arg(kinds[i]));
    return QString(line).replace("-100%", QString("%1%2%").arg(value >= 0 ? "+" : "").arg(value));
}

InverseDialog::InverseDialog(const nlohmann::json& inverse, QWidget* parent)
    : QDialog(parent), old_(inverse.is_object() ? inverse : nlohmann::json::object()) {
    setWindowTitle(tr("Inverse Image affixes"));
    resize(900, 540);
    auto* layout = new QVBoxLayout(this);
    auto* board = new QHBoxLayout;
    board->setSpacing(14);
    auto* column = new QVBoxLayout;
    column->setSpacing(10);
    buildHead(column);
    auto* note = new QLabel(tr("Reflected talents' effect: -100% (nothing) unless the affix is Tempered."));
    note->setWordWrap(true);
    column->addWidget(note);
    const QString reflected[] = {tr("Reflected Micro talents"), tr("Reflected Medium talents"), tr("Reflected Legendary Medium talents")};
    for (int i = 0; i < 3; ++i) {
        auto* panel = new QFrame;
        panel->setObjectName("inversePanel");
        theme::onChange(panel, [panel] {
            const theme::Tokens& t = theme::current();
            panel->setStyleSheet(QString("#inversePanel { background: %1; border: 1px solid %2; border-radius: %3px; }")
                                     .arg(t.panel.name(), t.border.name()).arg(theme::radius()));
        });
        auto* inside = new QVBoxLayout(panel);
        auto* head = new QHBoxLayout;
        auto* icon = new QLabel;
        icon->setPixmap(talentOrb(i).scaled(30, 30, Qt::KeepAspectRatio, Qt::SmoothTransformation));
        auto* title = new QLabel(reflected[i]);
        QFont bold = title->font();
        bold.setBold(true);
        title->setFont(bold);
        effectDps_[i] = new ModDpsLabel;
        tempered_[i] = new QCheckBox(tr("Tempered"));
        tempered_[i]->setObjectName(QString("inverseTempered%1").arg(i));
        head->addWidget(icon);
        head->addWidget(title, 1);
        head->addWidget(effectDps_[i]);
        head->addWidget(tempered_[i]);
        inside->addLayout(head);
        auto* row = new QHBoxLayout;
        effect_[i] = new ValueSlider;
        effect_[i]->setObjectName(QString("inverseEffect%1").arg(i));
        effect_[i]->setRange(-100, kInverseMax[i]);
        effect_[i]->setSuffix("%");
        effect_[i]->setSigned(true);
        auto* low = new QLabel("-100%");
        auto* high = new QLabel(QString("+%1%").arg(kInverseMax[i]));
        for (QLabel* end : {low, high}) theme::onChange(end, [end] { end->setStyleSheet("color: " + theme::current().muted.name()); });
        row->addWidget(low);
        row->addWidget(effect_[i], 1);
        row->addWidget(high);
        inside->addLayout(row);
        column->addWidget(panel);
        const auto edited = [this] {
            refresh();
            if (modDps_) modDps_->refresh();
            undo_->note();
        };
        connect(effect_[i], &ValueSlider::changed, this, [this, i, edited](int value) {
            const QSignalBlocker quiet(tempered_[i]);
            tempered_[i]->setChecked(value > -100);
            edited();
        });
        connect(tempered_[i], &QCheckBox::toggled, this, [this, i, edited](bool on) {
            if (!on) last_[i] = effect_[i]->value();
            effect_[i]->setValue(on ? last_[i] : -100);
            edited();
        });
    }
    column->addStretch(1);
    board->addLayout(column, 1);
    cardColumn_ = new QVBoxLayout;
    cardColumn_->addStretch(1);
    board->addLayout(cardColumn_);
    layout->addLayout(board, 1);
    strip_ = new DpsStrip;
    strip_->setTitle(tr("DPS with this Inverse Image"));
    layout->addWidget(strip_);
    undo_ = new CraftUndo(this, [this] { return this->inverse(); }, [this](const nlohmann::json& was) {
        load(was);
        refresh();
        if (modDps_) modDps_->refresh();
    });
    auto* bottom = new QHBoxLayout;
    bottom->addWidget(undo_->buttons());
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    bottom->addWidget(buttons, 1);
    layout->addLayout(bottom);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    load(old_);
    undo_->reset();
    refresh();
}

void InverseDialog::load(const nlohmann::json& inverse) {
    for (int i = 0; i < 3; ++i) {
        const double saved = inverse.value(kInverseKeys[i], -100.0);
        const QSignalBlocker quiet(tempered_[i]);
        tempered_[i]->setChecked(saved > -100.0);
        effect_[i]->setValue(static_cast<int>(saved));
    }
}

// Each Tempered effect's DPS: against it at -100%, as untempered.
void InverseDialog::setDps(PrismDps dps) {
    dps_ = std::move(dps);
    if (!modDps_) {
        modDps_ = new ModDps(this);
        findChild<QDialogButtonBox*>()->addButton(ModDps::ownBox(), QDialogButtonBox::ResetRole);
    }
    useStrip(strip_, dps_, [this] { return inverse(); });
    useDps(modDps_, dps_, [this] {
        ModDpsPass pass;
        const nlohmann::json now = inverse();
        pass.key = now.dump();
        pass.build = [this, now] { return dps_.with(now); };
        for (int i = 0; i < 3; ++i) {
            if (now.value(kInverseKeys[i], -100.0) <= -100.0) {
                effectDps_[i]->clearValue();
                continue;
            }
            nlohmann::json without = now;
            without[kInverseKeys[i]] = -100.0;
            ModDpsAsk ask;
            ask.id = kInverseKeys[i];
            ask.own = true;
            ask.key = without.dump();
            ask.build = [this, without] { return dps_.with(without); };
            ask.show = [label = effectDps_[i]](const ModDpsValue& v) { label->setValue(v); };
            pass.asks.push_back(std::move(ask));
        }
        return pass;
    });
}

nlohmann::json InverseDialog::inverse() const {
    nlohmann::json j = {{"name", "Inverse Image"}};
    if (old_.contains("slot")) j["slot"] = old_["slot"];   // an installed one stays where it is
    for (int i = 0; i < 3; ++i) j[kInverseKeys[i]] = tempered_[i]->isChecked() ? static_cast<double>(effect_[i]->value()) : -100.0;
    return j;
}

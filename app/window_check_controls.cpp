// The window check's controls area (owner, 2026-12-30): every right-click menu in the app's own look, gear Energy on its slider,
// the prism and Inverse Image crafting windows and the Undetermined Fate tiles. Dev: TOB_CONTROLS_SHOT=<folder> saves
// each one's picture.
#include "window_check.h"

#include "BuildBrowser.h"
#include "CaptureCopies.h"
#include "CraftBoard.h"
#include "CraftDialog.h"
#include "CraftUndo.h"
#include "Editors.h"
#include "GearView.h"
#include "MainWindow.h"
#include "ModDps.h"
#include "PactEditor.h"
#include "Preferences.h"
#include "PrismDialog.h"
#include "SlateEditor.h"
#include "SummaryPage.h"
#include "TalentEditor.h"
#include "Theme.h"
#include "ValueSlider.h"

#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QDir>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMouseEvent>
#include <QSlider>
#include <QSpinBox>
#include <QTabWidget>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>

#include <fstream>
#include <memory>

namespace windowcheck {

namespace {

void save(const QPixmap& picture, const QString& name) {
    const QString dir = qEnvironmentVariable("TOB_CONTROLS_SHOT");
    if (!dir.isEmpty()) picture.save(QDir(dir).filePath(name + ".png"));
}

void openTab(QWidget* page) {
    for (QWidget* w = page; w; w = w->parentWidget())
        if (auto* tabs = qobject_cast<QTabWidget*>(w->parentWidget() ? w->parentWidget()->parentWidget() : nullptr); tabs && tabs->indexOf(w) >= 0)
            tabs->setCurrentWidget(w);
    wait(100);
}

// The menu as MenuStyle draws it: see-through at the corner (Soft), the panel's colour behind its entries, each at least 30 px.
QString drawnBy(QMenu& menu) {
    for (QAction* a : menu.actions())
        if (a->isEnabled() && !a->isSeparator()) {
            menu.setActiveAction(a);
            break;
        }
    const QImage image = menu.grab().toImage();
    const QColor ground = image.pixelColor(image.width() / 2, 3);
    if (ground.rgb() != theme::current().panel.rgb()) return "its ground is " + ground.name();
    if (theme::radius() > 0 && image.pixelColor(0, 0).rgb() == ground.rgb()) return "its corners are square";
    for (QAction* a : menu.actions())
        if (!a->isSeparator() && a->isVisible() && menu.actionGeometry(a).height() < 30) return a->text() + " is squeezed";
    if (!(menu.windowFlags() & Qt::NoDropShadowWindowHint)) return "Windows' shadow is on it";
    return {};
}

void sendMenu(QWidget* w, const QPoint& at) {
    QContextMenuEvent e(QContextMenuEvent::Mouse, at, w->mapToGlobal(at));
    QApplication::sendEvent(w, &e);
}

struct Menus {
    Run& run;
    int seen = 0;
    QStringList wrong;
    // Opens one as a right-click does, looks at it and closes it.
    void look(const QString& name, const std::function<void()>& open) {
        bool shown = false;
        QTimer::singleShot(0, [&] {
            auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
            if (!menu) return;
            shown = true;
            if (const QString why = drawnBy(*menu); !why.isEmpty()) wrong << name + ": " + why;
            save(menu->grab(), "menu_" + name);
            menu->close();
        });
        open();
        QApplication::processEvents();
        if (shown) ++seen;
        else wrong << name + ": none opened";
    }
};

void checkMenus(Run& run) {
    MainWindow& w = run.w;
    Menus menus{run};
    auto* gear = w.findChild<GearEditor*>();
    openTab(gear);
    ItemTile *worn = nullptr, *kept = nullptr;
    for (ItemTile* tile : gear->findChildren<ItemTile*>()) {
        if (!tile->isVisible() || tile->id() <= 0) continue;
        bool inBag = false;
        for (QWidget* p = tile; p; p = p->parentWidget()) inBag = inBag || dynamic_cast<TileGrid*>(p);
        ItemTile*& place = inBag ? kept : worn;
        if (!place) place = tile;
    }
    menus.look("gear_slot", [&] { if (worn) emit worn->menuRequested(worn->mapToGlobal(QPoint(5, 5))); });
    menus.look("gear_item", [&] { if (kept) emit kept->menuRequested(kept->mapToGlobal(QPoint(5, 5))); });
    auto* skills = w.findChild<SkillsEditor*>();
    openTab(skills);
    int hexes = 0;
    for (QAbstractButton* b : skills->findChildren<QAbstractButton*>())
        if (b->isVisible() && b->contextMenuPolicy() == Qt::CustomContextMenu && ++hexes <= 2)
            menus.look(hexes == 1 ? "skill" : "support", [&] { emit b->customContextMenuRequested(QPoint(20, 20)); });
    nlohmann::json slates = {{"slates", nlohmann::json::array()}};
    SlateEditor page(gear->craftData().slates);
    page.setBuild(&slates);
    page.resize(1200, 800);
    page.show();
    page.addSlate(page.newSlate("god", "God of Machines", "L", ""));
    menus.look("slate", [&] {
        for (ItemTile* tile : page.findChildren<ItemTile*>())
            if (tile->id() == 1) return emit tile->menuRequested(page.mapToGlobal(QPoint(50, 50)));
    });
    page.hide();
    auto* talents = w.findChild<TalentEditor*>();
    openTab(talents);
    const nlohmann::json tree = w.build().value("talents", nlohmann::json::array());
    for (std::size_t p = 0; p < tree.size(); ++p)
        for (const char* key : {"prism", "inverse"}) {
            if (!tree[p].contains(key) || !tree[p][key].contains("slot")) continue;
            talents->showPage(static_cast<int>(p));
            const auto& at = tree[p][key]["slot"];
            for (QAbstractButton* b : talents->findChildren<QAbstractButton*>())
                if (b->isVisible() && b->property("page") == static_cast<int>(p) && b->property("col") == at[0].get<int>() && b->property("row") == at[1].get<int>())
                    menus.look(key, [&] { emit b->customContextMenuRequested(QPoint(5, 5)); });
        }
    talents->showPage(0);
    auto* summary = w.findChild<SummaryPage*>();
    openTab(summary);
    menus.look("summary", [&] { sendMenu(summary, {50, 50}); });
    QLineEdit words("text");
    words.show();
    words.selectAll();
    menus.look("text_box", [&] { sendMenu(&words, {5, 5}); });
    for (QToolButton* b : w.findChildren<QToolButton*>())
        if (b->menu() && !b->objectName().startsWith("upgrade")) menus.look("bar_" + b->text().section(' ', 0, 0), [&] { b->menu()->popup(w.mapToGlobal(QPoint(0, 30))); });
    if (auto* keep = w.findChild<QToolButton*>("upgradeKeep")) menus.look("keep", [&] { keep->menu()->popup(w.mapToGlobal(QPoint(0, 30))); });
    QTimer::singleShot(0, [&] {
        auto* b = qobject_cast<BuildBrowser*>(QApplication::activeModalWidget());
        if (!b) return;
        auto* list = b->findChild<QTreeWidget*>();
        const QPoint at = list->visualItemRect(list->topLevelItem(0)).center();
        menus.look("build", [&] { emit list->customContextMenuRequested(at); });
        b->reject();
    });
    if (QAction* open = action(w, "Open...")) open->trigger();
    run.lines << QString("     %1 menus looked at").arg(menus.seen);
    run.check(menus.seen >= 12 && menus.wrong.isEmpty(), "every right-click menu and drop-down has the app's own look " + menus.wrong.join("; "));

    // Settings > Hover cards: a menu is in the window's picture too.
    prefs::setCaptureHovers(true);
    capturecopies::apply();
    std::size_t copies = 0;
    QMenu menu(&w);
    menu.addAction("One");
    menu.popup(w.mapToGlobal(QPoint(200, 200)));
    wait(60);
    copies = capturecopies::shown().size();
    menu.close();
    PrismDialog prism(gear->craftData().prisms, nlohmann::json::object(), &w);
    prism.show();
    wait(80);
    const std::size_t windows = capturecopies::shown().size();
    prism.close();
    prefs::setCaptureHovers(false);
    capturecopies::apply();
    run.check(copies == 1 && windows == 1, QString("with the OBS setting on, a menu and the prism window are in the window's picture (%1, %2)").arg(copies).arg(windows));
}

void press(QWidget* w, int key) {
    QKeyEvent down(QEvent::KeyPress, key, Qt::NoModifier), up(QEvent::KeyRelease, key, Qt::NoModifier);
    QApplication::sendEvent(w, &down);
    QApplication::sendEvent(w, &up);
}

void mouse(QWidget* w, QEvent::Type type, const QPoint& at) {
    QMouseEvent e(type, at, w->mapToGlobal(at), type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                  type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(w, &e);
}

void checkEnergy(Run& run) {
    MainWindow& w = run.w;
    auto* gear = w.findChild<GearEditor*>();
    openTab(gear);
    const auto energies = [&] {
        std::vector<int> out;
        for (const auto& item : w.build().value("inventory", nlohmann::json::array())) out.push_back(item.value("energy", 0));
        return out;
    };
    const std::vector<int> before = energies();
    auto* energy = gear->findChild<ValueSlider*>("gearEnergy");
    if (!energy) return run.check(false, "the Gear tab has its Energy slider");
    QSlider* slider = energy->slider();
    int edits = 0;
    const auto counted = QObject::connect(gear, &GearEditor::changed, &w, [&] { ++edits; });
    const int y = slider->height() / 2;
    mouse(slider, QEvent::MouseButtonPress, {slider->width() / 2, y});
    const int half = energy->value();
    mouse(slider, QEvent::MouseMove, {slider->width() * 3 / 4, y});
    mouse(slider, QEvent::MouseMove, {slider->width() - 1, y});
    const int dragged = edits;
    mouse(slider, QEvent::MouseButtonRelease, {slider->width() - 1, y});
    QObject::disconnect(counted);
    run.check(std::abs(half - energy->maximum() / 2) <= 2 && dragged == 0 && edits == 1 && energy->value() == energy->maximum() && energies() != before,
              QString("a click on the Energy slider goes there and a drag is one edit (%1, then %2 of %3)").arg(half).arg(energy->value()).arg(energy->maximum()));
    wait(400);
    run.undo->trigger();
    wait(100);
    run.check(energies() == before, "one Undo takes the drag back");
    press(slider, Qt::Key_Right);
    const int step = energy->value();
    energy->box()->setValue(37);
    run.check(step == before[0] + 1 && energy->value() == 37 && slider->value() == 37, "the arrow keys step by 1, and a typed value is taken");
    while (w.recalculationWaits()) QApplication::processEvents(QEventLoop::AllEvents, 20);
    for (int i = 0; i < 6 && energies() != before; ++i) {
        run.undo->trigger();
        wait(60);
    }
    run.check(energies() == before, "and Undo brings the saved Energy back");

    // While an item is made: full at first, following the base's hands, one step of the window's own Undo.
    const CraftData& data = gear->craftData();
    CraftDialog chest(data, "Chest", gear->withFullEnergy({{"slot", "Chest"}}));
    chest.resize(1200, 800);
    chest.show();
    wait(30);
    save(chest.grab(), "crafter");
    auto* made = chest.findChild<ValueSlider*>("craftEnergy");
    run.check(made && made->maximum() == 122 && chest.item().value("energy", 0) == 122, "a new chest starts at 122 Energy in the crafting window");
    if (made) {
        made->box()->setValue(40);
        wait(20);
        const bool set = chest.item().value("energy", 0) == 40;
        chest.undoHistory()->undo();
        run.check(set && chest.item().value("energy", 0) == 122 && made->value() == 122, "Energy set there is on the item, and its Undo takes it back");
    }
    run.check(!CraftDialog(data, "Ring", {{"slot", "Ring"}}).findChild<ValueSlider*>("craftEnergy"), "a ring has no Energy to set");
}

void checkPrisms(Run& run) {
    auto* gear = run.w.findChild<GearEditor*>();
    auto* talents = run.w.findChild<TalentEditor*>();
    const nlohmann::json& prisms = gear->craftData().prisms;
    // Every prism and Inverse Image of the builds in the folder, opened and saved untouched.
    int same = 0;
    QStringList changed;
    const QStringList files = QDir(run.w.dataFolder() + "/builds").entryList({"*.json"});
    for (const QString& file : files) {
        std::ifstream in((run.w.dataFolder() + "/builds/" + file).toStdString());
        const nlohmann::json build = nlohmann::json::parse(in, nullptr, false);
        if (!build.is_object()) continue;
        std::vector<std::pair<bool, nlohmann::json>> all;
        for (const auto& page : build.value("talents", nlohmann::json::array()))
            for (const char* key : {"prism", "inverse"})
                if (page.contains(key)) all.emplace_back(std::string(key) == "inverse", page[key]);
        for (const auto& p : build.value("prism_inventory", nlohmann::json::array())) all.emplace_back(false, p);
        for (const auto& p : build.value("inverse_inventory", nlohmann::json::array())) all.emplace_back(true, p);
        for (auto& [inverse, saved] : all) {
            if (inverse && !saved.contains("name")) saved["name"] = "Inverse Image";   // older ones have none; nothing reads it
            const nlohmann::json now = inverse ? InverseDialog(saved).inverse() : PrismDialog(prisms, saved).accepted();
            if (now == saved) ++same;
            else changed << file + " " + QString::fromStdString(nlohmann::json::diff(saved, now).dump());
        }
    }
    run.check(same >= 5 && changed.isEmpty(), QString("%1 saved prisms and Inverse Images open and save unchanged %2").arg(same).arg(changed.join(", ")));

    openTab(talents);
    const nlohmann::json start = {{"rarity", "legendary"}, {"area", "3x4"}, {"slot2_text", "All Medium Talent within the area also gain: 10.5% Attack Damage"},
                                  {"base_text", prisms["base"][0]["text"]},   // a Phantasmagoria
                                  {"slot3_text", "All Legendary Medium Talent within the area can ignore prerequisite point requirements"}};
    PrismDialog dialog(prisms, start);
    dialog.setDps(talents->prismDps(false));
    dialog.show();
    const nlohmann::json first = dialog.prism();
    const auto settle = [&] {
        for (int i = 0; i < 400 && (i < 4 || (dialog.modDps() && dialog.modDps()->pending())); ++i) wait(20);
        wait(300);
    };
    dialog.selectSlot(2);
    settle();
    save(dialog.grab(), "prism_slot2");
    bool sorted = true;
    double last = 1e300;
    for (PickRow* row : dialog.pickRows()) {
        if (!row->dps().known) continue;
        sorted = sorted && row->dps().change <= last;
        last = row->dps().change;
    }
    run.check(dialog.pickRows().size() == prisms["slot2"].size() / 2 && sorted && last < 1e300, "a prism slot lists every affix once, best DPS first");
    PickRow* best = dialog.pickRows().front();
    emit best->clicked();
    wait(20);
    const bool picked = dialog.prism().value("slot2_text", "") == best->text().toStdString();
    dialog.undoHistory()->undo();
    const bool undone = dialog.prism() == first;
    dialog.undoHistory()->redo();
    run.check(picked && undone && dialog.prism().value("slot2_text", "") == best->text().toStdString(), "one click picks an affix, with Undo and Redo");
    auto* search = dialog.findChild<QLineEdit*>("prismSearch");
    search->setText("micro mana");
    int shown = 0;
    for (PickRow* row : dialog.pickRows()) shown += row->isVisible();
    press(search, Qt::Key_Down);
    wait(10);
    const QString found = QString::fromStdString(dialog.prism().value("slot2_text", ""));
    run.check(shown > 0 && shown < 20 && found.contains("Micro") && found.contains("Mana"), "the search narrows the list and Down picks from it: " + found);
    for (const int slot : {0, 1, 3}) {
        dialog.selectSlot(slot);
        settle();
        save(dialog.grab(), QString("prism_slot%1").arg(slot));
    }
    {   // the game's diamonds, from the owner's screenshots of its odds lists (2026-12-31)
        const auto mark = [&](int slot, const char* text) { return prismMark(prisms, slot, text).name(); };
        const QString blue = mark(1, "2x2"), purple = mark(1, "2x4"), orange = mark(1, "3x4"), micro = "All Micro Talent within the area also gain: ";
        const auto slot2 = [&](const char* rest) { return prismMark(prisms, 2, micro + rest).name(); };
        run.check(blue != purple && purple != orange && slot2("+7% Fire Resistance") == blue && slot2("10.5% Attack Damage") == blue &&
                      slot2("+10 Strength") == purple && prismMark(prisms, 2, "All Legendary Medium Talent within the area also gain: +6% Aura Effect").name() == purple &&
                      mark(3, "When activating 2 Legendary Medium Talent within the area, +1 to Max Focus Blessing Stacks") == orange,
                  "a prism's affixes have the game's diamonds: " + blue + " " + purple + " " + orange);
        QStringList marks;
        const nlohmann::json own = {{"rarity", "legendary"}, {"base_text", prisms["base"][0]["text"]}, {"area", "2x4"},
                                    {"slot2", "All Micro Talent within the area also gain: +3.5% Defense"}};
        std::unique_ptr<QFrame> card(prismCard(own, false, prisms));
        for (const QLabel* l : card->findChildren<QLabel*>("prismMark")) marks << l->property("mark").toString() + l->text();
        run.check(prismLine("All Micro Talent within the area also gain: 3.5% Defense").endsWith("+3.5% Defense") && marks == QStringList({prismMark(prisms, 0, {}).name() + QString::fromUtf8("◆"), purple + QString::fromUtf8("◆"), blue + QString::fromUtf8("◆"),
                                        orange + QString::fromUtf8("◇")}),
                  "the owner's Phantasmagoria has its card's diamonds: " + marks.join(" "));
        card->ensurePolished();
        card->adjustSize();
        save(card->grab(), "prism_owner_card");
    }
    run.check(!dialog.findChild<QWidget*>("prismSlot4")->isVisible() && (dialog.findChild<QLabel*>("prismCardPicture") || prismPicture(dialog.prism()).isNull()),
              "no Other affixes slot on a crafted prism, and its card has its picture");
    {
        bool third = false;
        const auto shown = [&](nlohmann::json from, const QString& name) {
            PrismDialog other(prisms, from);
            other.show();
            wait(80);
            other.selectSlot(0);
            wait(40);
            if (!name.isEmpty()) save(other.grab(), name);
            third |= other.findChild<QWidget*>("prismSlot3")->isVisible();
            return other.findChild<QWidget*>("prismSlot4")->isVisible();
        };
        const bool rare = shown({{"rarity", "rare"}, {"base_text", prisms["base"].back()["text"]}, {"area", "3x3"}}, "prism_rare");
        run.check(!rare && shown({{"rarity", "rare"}, {"lines", {"+5% Max Life"}}}, {}), "an old prism's typed affixes still show");
        run.check(!third && dialog.findChild<QWidget*>("prismSlot3")->isVisible(), "only a legendary prism has a third slot");
    }
    dialog.resize(800, 560);
    wait(60);
    save(dialog.grab(), "prism_small");
    run.check(dialog.width() <= 800, "the prism window fits 800 x 560");

    InverseDialog inverse(nlohmann::json{{"micro", 49.0}, {"medium", 30.0}});
    inverse.setDps(talents->prismDps(true));
    inverse.show();
    wait(100);
    save(inverse.grab(), "inverse");
    auto* legendary = inverse.findChild<ValueSlider*>("inverseEffect2");
    legendary->box()->setValue(20);
    wait(20);
    const bool tempered = inverse.inverse().value("legendary", 0.0) == 20.0;
    inverse.undoHistory()->undo();
    run.check(tempered && inverse.inverse().value("legendary", 0.0) == -100.0 && inverse.inverse().value("micro", 0.0) == 49.0,
              "setting an Inverse Image's effect tempers that line, and Undo takes it back");
    // Owner, 2026-12-31: back at -100% it is not Tempered, and the card shows which are, as the game's does.
    QCheckBox* tick = inverse.findChild<QCheckBox*>("inverseTempered0");
    ValueSlider* micro = inverse.findChild<ValueSlider*>("inverseEffect0");
    const auto framed = [&] {
        QString out;
        for (const QFrame* box : inverse.findChildren<QFrame*>("cardBox"))
            if (box->isVisible() && box->findChild<QLabel*>("prismMark")) out += box->property("tempered").toBool() ? '1' : '0';
        return out;
    };
    wait(20);
    const QString before = framed();
    micro->slider()->setValue(-100);
    wait(20);
    const bool off = !tick->isChecked() && framed() == "010";
    save(inverse.grab(), "inverse_untempered");
    micro->slider()->setValue(-93);
    wait(20);
    const bool on = tick->isChecked() && framed() == "110";
    tick->click();
    const bool ticked = !tick->isChecked() && micro->value() == -100;
    tick->click();
    run.check(before == "110" && off && on && ticked && tick->isChecked() && micro->value() == -93,
              "an Inverse Image's line is Tempered above -100% only, and its card frames those: " + before);
}

void checkUndetermined(Run& run) {
    auto* pacts = run.w.findChild<PactEditor*>();
    openTab(pacts);
    const nlohmann::json before = run.w.build().value("pactspirits", nlohmann::json::array());
    pacts->select({0, PactEditor::Part::Undetermined, 0});
    pacts->waitForRanks();
    wait(60);
    save(run.w.grab(), "pacts_undetermined");
    auto* list = pacts->findChild<QListWidget*>("undetermined");
    auto* search = pacts->findChild<QLineEdit*>("variantSearch");
    if (!list || !search) return run.check(false, "the Undetermined Fates are tiles");
    bool plain = true;   // no DPS change on them: each opens with empty slots (owner, 2026-12-31)
    for (int i = 0; i < list->count(); ++i) plain &= list->item(i)->data(Qt::UserRole + 10).toString().isEmpty();
    run.check(plain, "the Undetermined Fates show no DPS change");
    search->setText("2 medium 1 micro");
    emit search->returnPressed();
    const auto now = [&] {
        return QString::fromStdString(run.w.build()["pactspirits"][0].value("undetermined", nlohmann::json::object()).value("variant", ""));
    };
    const QString typed = now();
    search->clear();
    for (int i = 0; i < list->count(); ++i)
        if (list->item(i)->data(Qt::UserRole) == "3 Micro") {
            emit list->itemClicked(list->item(i));
            break;
        }
    run.check(list->count() == 12 && typed == "2 Medium + 1 Micro" && now() == "3 Micro", "an Undetermined Fate is one click, or typed and Enter: " + typed + ", " + now());
    for (int i = 0; i < 4 && run.w.build().value("pactspirits", nlohmann::json::array()) != before; ++i) {
        wait(300);
        run.undo->trigger();
        wait(60);
    }
    run.check(run.w.build().value("pactspirits", nlohmann::json::array()) == before, "and Undo takes it back");
}

}  // namespace

void controls(Run& run) {
    checkMenus(run);
    checkEnergy(run);
    checkPrisms(run);
    checkUndetermined(run);
}

}  // namespace windowcheck

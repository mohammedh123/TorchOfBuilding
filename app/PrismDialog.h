#pragma once

#include <QColor>
#include <QDialog>
#include <QPixmap>

#include <nlohmann/json.hpp>

#include <functional>
#include <string>
#include <vector>

#include "ModDps.h"

struct ItemCard;   // GearView.h
class BoardSlot;
class CraftUndo;
class DpsStrip;
class PickRow;
class QAbstractButton;
class QCheckBox;
class QFrame;
class QLabel;
class QLineEdit;
class QPushButton;
class QScrollArea;
class QStackedWidget;
class QTabBar;
class QTimer;
class QVBoxLayout;
class ValueSlider;
class QComboBox;
class QPlainTextEdit;
class RollEditor;

// The DPS of a prism (or Inverse Image) being crafted, for the value beside each of its mods (owner, 2026-12-10): the
// build with it on the talent tree, where one is installed. Empty functions: no values.
struct PrismDps {
    std::function<nlohmann::json(const nlohmann::json& prism)> with;   // window's thread
    std::function<double(const nlohmann::json& build)> dps;            // worker threads
};

// Crafts an Ethereal Prism (owner's rules): rarity (Rare/purple or Legendary), a base affix (core talent
// addition, replacement, or +75% to slot 2), slot 1 area, slot 2 "within the area" effect and, on Legendary
// prisms only, slot 3. Gives the prism object with the resolved lines the engine reads ("core_add",
// "core_replace", "slot2", "slot3", "amplify"); an installed prism keeps its "slot".
class PrismDialog : public QDialog {
    Q_OBJECT

public:
    PrismDialog(const nlohmann::json& prisms, const nlohmann::json& prism, QWidget* parent = nullptr);
    nlohmann::json prism() const;
    nlohmann::json accepted() const;   // for OK: prism(), or the saved one exactly as it was when nothing was changed
    void setDps(PrismDps dps);
    ModDps* modDps() const { return modDps_; }   // null until setDps
    ModDpsValue shownDps(const QString& id) const;   // self-test: "base", "area", "slot2", "slot3", or "slot2 <entry's text>"
    void selectSlot(int slot);   // 0 the base affix, 1 the area, 2 and 3 the random affixes, 4 the other affixes
    CraftUndo* undoHistory() const { return undo_; }
    std::vector<PickRow*> pickRows() const { return rowOf_; }   // the chosen slot's, in order

protected:
    void showEvent(QShowEvent* e) override;
    void resizeEvent(QResizeEvent* e) override;
    bool eventFilter(QObject* watched, QEvent* e) override;

private:
    // What the boxes hold: prism() makes the prism of it, and the DPS values of one with a mod changed.
    struct Choice {
        std::string rarity;
        int base = -1;
        QString baseText;
        std::vector<double> baseValues;
        QString area;
        QString slot2;
        std::vector<double> slot2Values;
        QString slot3;
        std::vector<double> slot3Values;
        QStringList extra;
    };
    Choice choice() const;
    nlohmann::json prismOf(const Choice& c) const;
    QString baseLines(int base) const;   // a base affix's lines, " | " between
    ModDpsPass modDpsPass();
    ModDps* modDps_ = nullptr;
    PrismDps dps_;
    void updateRolls();
    void fillBases();   // the base affixes this rarity can roll
    void fillSlot2();   // a rare prism has fewer
    void fillSlot3();   // slot 3 effects, mutations only for the base's core talent
    bool offered(int base, const QString& text) const;    // in slot 2 or 3 of a prism with this base affix
    QString forBase(int base, const QString& text) const;   // the same affix with the numbers this base gives it

    const nlohmann::json& prisms_;
    nlohmann::json old_;
    QComboBox* rarity_;
    QComboBox* base_;
    RollEditor* baseRoll_;
    QComboBox* area_;
    QComboBox* slot2_;
    RollEditor* slot2Roll_;
    QComboBox* slot3_;
    RollEditor* slot3Roll_;
    QPlainTextEdit* extra_;

    // The board (PrismBoard.cpp).
    static constexpr int kSlots = 5;
    void load(const nlohmann::json& prism);
    void edited();   // a choice or a roll changed
    void buildBoard(QVBoxLayout* outer);
    QComboBox* boxOf(int slot) const;
    void fillRows();
    void filterRows();
    void sortRows();
    void refreshBoard();
    void showCard();
    PickRow* rowFor(int slot, int entry) const;
    void showEntryDps(int slot, int entry, const ModDpsValue& v);
    int slot_ = 0;
    bool loading_ = false;
    BoardSlot* slots_[kSlots] = {};
    std::vector<PickRow*> rowOf_;
    std::vector<QAbstractButton*> areaTiles_;
    QString rowsKey_;   // what the rows were made for
    QLabel* picture_ = nullptr;
    QLabel* name_ = nullptr;
    QLabel* info_ = nullptr;
    QPushButton* rarityButton_[2] = {};
    QVBoxLayout* slotColumn_ = nullptr;
    QVBoxLayout* cardColumn_ = nullptr;
    QFrame* card_ = nullptr;
    bool cardUnder_ = false;
    QFrame* detail_ = nullptr;
    QStackedWidget* rolls_ = nullptr;
    QPushButton* remove_ = nullptr;
    QTabBar* tabs_ = nullptr;
    QLineEdit* search_ = nullptr;
    QPushButton* sort_ = nullptr;
    QTimer* sortPause_ = nullptr;
    QLabel* nothing_ = nullptr;
    QWidget* heads_[kSlots] = {};   // the slots' headings
    QWidget* areas_ = nullptr;
    QVBoxLayout* rows_ = nullptr;
    QScrollArea* rowsScroll_ = nullptr;
    DpsStrip* strip_ = nullptr;
    CraftUndo* undo_ = nullptr;
    nlohmann::json opened_;   // prism() as the window opened
};

// The crafted prisms (the build's "prism_inventory") or Inverse Images ("inverse_inventory"), as cards in the
// game's style (prisms gold or purple, Inverse Images red): craft, edit or delete them, or pick one to install.
class PrismInventoryDialog : public QDialog {
    Q_OBJECT

public:
    PrismInventoryDialog(const nlohmann::json& prisms, nlohmann::json& inventory, bool inverse, const QString& installed,
                         bool canInstall, QWidget* parent = nullptr);
    void setDps(PrismDps dps) { dps_ = std::move(dps); }   // for the crafting windows it opens
    int chosen() const { return chosen_; }   // the prism to install, -1 for none

private:
    void showCards();

    const nlohmann::json& prisms_;
    nlohmann::json& inventory_;
    bool inverse_;
    bool canInstall_;
    int chosen_ = -1;
    PrismDps dps_;
    QWidget* cards_;
};

// A prism's affixes as the game lists them: its name, then "Effect Area", base and random affix lines.
QString prismName(const nlohmann::json& prism);
QPixmap prismPicture(const nlohmann::json& prism);   // by its name and rarity
// The same in the app's language (Lang.h): the name, and an affix's text with the core talent it names.
QString prismShown(const nlohmann::json& prism);
QString prismLine(const QString& english);
// An Inverse Image's affix for kind i (Micro, Medium, Legendary Medium) at this effect, in the app's language.
QString reflectedLine(int i, double value);
QStringList prismSummary(const nlohmann::json& prism);
QString savedSlot3(const nlohmann::json& prism, const char* key);
ItemCard prismItemCard(const nlohmann::json& prism, const nlohmann::json& prisms);   // prisms: prisms.json
ItemCard inverseItemCard(const nlohmann::json& inverse);
QFrame* prismCard(const nlohmann::json& prism, bool inverse, const nlohmann::json& prisms);   // the same as a widget; more can be added under it
QColor prismInk(const nlohmann::json& prism, bool inverse);   // its name's colour
QColor prismMark(const nlohmann::json& prisms, int slot, const QString& text);   // the game's diamond for a base, area or affix (slot 0 to 3)
QPixmap prismDiamond(const QColor& colour);
QPixmap talentOrb(int kind);   // 0 a Micro, 1 a Medium, 2 a Legendary Medium talent

// An Inverse Image's fixed affixes: for Micro / Medium / Legendary Medium, whether that line is Tempered and its
// rolled effect on a slider (moving one tempers it, back at -100% it is not; untempered: -100%, nothing). An installed one keeps its "slot".
class InverseDialog : public QDialog {
    Q_OBJECT

public:
    InverseDialog(const nlohmann::json& inverse, QWidget* parent = nullptr);
    nlohmann::json inverse() const;
    void setDps(PrismDps dps);
    ModDps* modDps() const { return modDps_; }
    CraftUndo* undoHistory() const { return undo_; }

private:
    void buildHead(QVBoxLayout* column);
    void refresh();   // the head, the card and the DPS for the values as they are
    void load(const nlohmann::json& inverse);
    ModDps* modDps_ = nullptr;
    PrismDps dps_;
    ModDpsLabel* effectDps_[3];
    nlohmann::json old_;
    QCheckBox* tempered_[3];
    ValueSlider* effect_[3];
    int last_[3] = {0, 0, 0};   // the effect Tempered was last ticked off at: ticking it again brings it back
    QLabel* picture_ = nullptr;
    QLabel* name_ = nullptr;
    QLabel* info_ = nullptr;
    QFrame* card_ = nullptr;
    QVBoxLayout* cardColumn_ = nullptr;
    DpsStrip* strip_ = nullptr;
    CraftUndo* undo_ = nullptr;
};

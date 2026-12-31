// The prism and Inverse Image crafting windows' look (owner, 2026-12-30: laid out as the gear Crafter): the slots on the left, what
// the chosen one can hold on the right, the finished card beside them. The choices themselves are PrismDialog's lists, out of
// sight (PrismDialog.cpp), so a prism is read and saved as before.
#include "PrismDialog.h"

#include "CraftBoard.h"
#include "CraftDialog.h"
#include "CraftUndo.h"
#include "DpsStrip.h"
#include "GameImages.h"
#include "Keywords.h"
#include "Lang.h"
#include "ModDps.h"
#include "Theme.h"

#include <QAbstractButton>
#include <QButtonGroup>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QStackedWidget>
#include <QTabBar>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace {

QString qs(const std::string& s) { return QString::fromStdString(s); }

constexpr int kNarrow = 1040;   // a narrower window puts the card under the slots

// Which talents a line is about; the picker's tabs.
enum Kind { All = -1, Micro, Medium, Legendary, Mutation, Replace, Add, Other };
Kind kindOf(const QString& text) {
    if (text.contains("Mutated Core Talents")) return Mutation;
    if (text.contains("Legendary Medium Talent")) return Legendary;
    if (text.contains("Medium Talent")) return Medium;
    if (text.contains("Micro Talent")) return Micro;
    return Other;
}

// An area as the talent page has it: its talents in columns and rows, on the page's 7 by 5.
class AreaTile : public QAbstractButton {
public:
    AreaTile(QString area, const QColor& mark) : area_(std::move(area)), mark_(mark) {
        setCheckable(true);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::StrongFocus);
        setFixedSize(132, 124);
        setAccessibleName(area_);
    }
    void setDps(const ModDpsValue& v) {
        dps_ = v;
        setToolTip(v.tip(false));
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const theme::Tokens& t = theme::current();
        const QRectF r = QRectF(rect()).adjusted(1, 1, -1, -1);
        p.setPen(QPen(isChecked() ? t.gold : hasFocus() ? t.highlight : underMouse() ? t.borderStrong : t.border, isChecked() || hasFocus() ? 2 : 1));
        p.setBrush(underMouse() ? t.barHover : t.alternate);
        p.drawRoundedRect(r, theme::radiusSmall(), theme::radiusSmall());
        const int columns = area_.section('x', 0, 0).toInt(), rows = area_.section('x', 1).toInt();
        constexpr double step = 14.0;
        const QPointF first(r.center().x() - 3 * step, r.top() + 14);
        const int left = (7 - columns) / 2, top = (5 - rows) / 2;
        for (int c = 0; c < 7; ++c)
            for (int y = 0; y < 5; ++y) {
                const bool in = c >= left && c < left + columns && y >= top && y < top + rows;
                p.setPen(Qt::NoPen);
                p.setBrush(in ? t.gold : t.border);
                const double size = in ? 4.6 : 2.2;
                p.drawEllipse(first + QPointF(c * step, y * step), size, size);
            }
        QFont f = font();
        f.setBold(true);
        p.setFont(f);
        p.setPen(t.textStrong);
        const QRectF words(r.left() + 6, r.bottom() - 40, r.width() - 12, 18);
        p.drawText(words, Qt::AlignCenter, area_);
        p.drawPixmap(QRectF(words.center().x() - p.fontMetrics().horizontalAdvance(area_) / 2.0 - 21, words.center().y() - 9, 18, 18), prismDiamond(mark_), QRectF(0, 0, 72, 72));
        if (dps_.known || dps_.old) {
            f.setBold(false);
            p.setFont(f);
            p.setPen(dps_.colour(t.alternate));
            p.drawText(words.translated(0, 18), Qt::AlignCenter, dps_.percent());
        }
    }
    void enterEvent(QEnterEvent*) override { update(); }
    void leaveEvent(QEvent*) override { update(); }

private:
    QString area_;
    QColor mark_;   // the game's diamond for it
    ModDpsValue dps_;
};

QLabel* heading(const QString& text) {
    auto* l = new QLabel(text);
    QFont f = l->font();
    f.setPointSizeF(f.pointSizeF() * 1.1);
    l->setFont(f);
    return l;
}

// The game's art on the top of both windows: picture, name, what it is.
void fillHead(QLabel* picture, QLabel* name, QLabel* info, const nlohmann::json& prism, bool inverse) {
    const QPixmap art = inverse ? prismImage("Inverse Image") : prismPicture(prism);
    picture->setPixmap(art.isNull() ? QPixmap() : art.scaled(72, 72, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    name->setText(inverse ? lang::name("Inverse Image") : prismShown(prism));
    name->setStyleSheet(QString("color: %1;").arg(theme::readable(prismInk(prism, inverse), theme::current().window).name()));
    info->setText(inverse ? PrismDialog::tr("Effect Area: %1").arg("3x3") : prismSummary(prism).mid(0, 2).join("  |  "));
}

QHBoxLayout* headRow(QLabel*& picture, QLabel*& name, QLabel*& info) {
    auto* row = new QHBoxLayout;
    picture = new QLabel;
    picture->setFixedSize(84, 84);
    picture->setAlignment(Qt::AlignCenter);
    theme::onChange(picture, [picture] {
        const theme::Tokens& t = theme::current();
        picture->setStyleSheet(QString("QLabel { background: %1; border: 1px solid %2; border-radius: %3px; }")
                                   .arg(t.alternate.name(), t.border.name()).arg(theme::radius()));
    });
    row->addWidget(picture);
    auto* words = new QVBoxLayout;
    words->setSpacing(2);
    words->addStretch();
    name = new QLabel;
    QFont f = name->font();
    f.setPointSizeF(f.pointSizeF() * 1.35);
    f.setBold(true);
    name->setFont(f);
    name->setWordWrap(true);
    words->addWidget(name);
    info = new QLabel;
    words->addWidget(info);
    words->addStretch();
    row->addLayout(words, 1);
    return row;
}

void clearLayout(QLayout* layout) {
    while (QLayoutItem* item = layout->takeAt(0)) {
        if (QWidget* w = item->widget()) {   // later: one of them may be what was just clicked
            w->hide();
            w->deleteLater();
        }
        delete item;
    }
}

} // namespace

QPixmap talentOrb(int kind) {
    static const QColor colours[] = {QColor("#6fb7e8"), QColor("#c3a2f0"), QColor("#f0c060")};
    constexpr int size = 72;
    QPixmap out(size, size);
    out.fill(Qt::transparent);
    if (kind < 0 || kind > 2) return out;
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing);
    const double radius = kind == 0 ? 17 : kind == 1 ? 24 : 31;
    QRadialGradient g(QPointF(30, 28), radius * 1.3);
    g.setColorAt(0, colours[kind].lighter(150));
    g.setColorAt(1, colours[kind].darker(210));
    p.setBrush(g);
    p.setPen(QPen(colours[kind], 5));
    p.drawEllipse(QPointF(36, 36), radius, radius);
    return out;
}

// --- The prism's board -----------------------------------------------------------------------------

void PrismDialog::buildBoard(QVBoxLayout* outer) {
    auto* top = new QHBoxLayout;
    top->addLayout(headRow(picture_, name_, info_), 1);
    // Rarity, as two buttons; the list behind them has it.
    auto* rarities = new QButtonGroup(this);
    for (int i = 0; i < 2; ++i) {
        auto* b = new QPushButton(i == 0 ? tr("Rare") : tr("Legendary"));
        b->setObjectName(i == 0 ? "prismRare" : "prismLegendary");
        b->setToolTip(rarity_->itemText(i));
        b->setCheckable(true);
        b->setMinimumWidth(110);
        theme::onChange(b, [b, i] { b->setStyleSheet(theme::colouredButton(QColor(i == 0 ? "#c9a0f0" : "#f5cc55"))); });
        rarities->addButton(b, i);
        rarityButton_[i] = b;
        top->addWidget(b, 0, Qt::AlignVCenter);
        connect(b, &QPushButton::clicked, this, [this, i] { rarity_->setCurrentIndex(i); });
    }
    outer->addLayout(top);

    auto* board = new QHBoxLayout;
    board->setSpacing(14);
    auto* left = new QWidget;
    slotColumn_ = new QVBoxLayout(left);
    slotColumn_->setContentsMargins(0, 0, 6, 0);
    slotColumn_->setSpacing(6);
    const QString heads[kSlots] = {tr("Base affix"), tr("Slot 1: area"), tr("Slot 2: effect in the area"), tr("Slot 3: legendary effect"),
                                   tr("Other affixes")};
    for (int i = 0; i < kSlots; ++i) {
        heads_[i] = heading(heads[i]);
        slotColumn_->addWidget(heads_[i]);
        slots_[i] = new BoardSlot;
        slots_[i]->setObjectName(QString("prismSlot%1").arg(i));
        slots_[i]->setFocusPolicy(Qt::StrongFocus);
        connect(slots_[i], &BoardSlot::clicked, this, [this, i] { selectSlot(i); });
        slotColumn_->addWidget(slots_[i]);
    }
    // Typed lines from before prisms were crafted here: no new prism has them (owner, 2026-12-31), an old one shows what it holds.
    const bool others = !old_.value("lines", nlohmann::json::array()).empty();
    heads_[4]->setVisible(others);
    slots_[4]->setVisible(others);
    slotColumn_->addStretch(1);
    auto* leftScroll = new QScrollArea;
    leftScroll->setWidgetResizable(true);
    leftScroll->setFrameShape(QFrame::NoFrame);
    leftScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    leftScroll->setWidget(left);
    leftScroll->setMinimumWidth(300);
    leftScroll->setMaximumWidth(372);
    board->addWidget(leftScroll, 1);

    // What the chosen slot can hold.
    auto* right = new QVBoxLayout;
    right->setSpacing(8);
    detail_ = new QFrame;
    detail_->setFrameShape(QFrame::StyledPanel);
    auto* detail = new QVBoxLayout(detail_);
    rolls_ = new QStackedWidget;
    rolls_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    for (QWidget* page : {static_cast<QWidget*>(baseRoll_), new QWidget, static_cast<QWidget*>(slot2Roll_), static_cast<QWidget*>(slot3Roll_)})
        rolls_->addWidget(page);
    detail->addWidget(rolls_);
    remove_ = new QPushButton(tr("Remove this affix"));
    remove_->setObjectName("prismRemove");
    connect(remove_, &QPushButton::clicked, this, [this] { boxOf(slot_)->setCurrentIndex(0); });
    detail->addWidget(remove_, 0, Qt::AlignRight);
    right->addWidget(detail_);
    tabs_ = new QTabBar;
    tabs_->setObjectName("prismKinds");
    tabs_->setExpanding(true);
    connect(tabs_, &QTabBar::currentChanged, this, [this] { filterRows(); });
    right->addWidget(tabs_);
    auto* tools = new QHBoxLayout;
    search_ = new QLineEdit;
    search_->setObjectName("prismSearch");
    search_->setPlaceholderText(tr("Search affixes"));
    search_->setClearButtonEnabled(true);
    search_->installEventFilter(this);   // Up and Down go through the list
    connect(search_, &QLineEdit::textChanged, this, [this] { filterRows(); });
    tools->addWidget(search_, 1);
    sort_ = new QPushButton(tr("Sort by DPS%"));
    sort_->setObjectName("prismSort");
    sort_->setCheckable(true);
    sort_->setChecked(true);
    QFont bold = sort_->font();   // as it is when ticked: the button is measured before
    bold.setWeight(QFont::DemiBold);
    sort_->setMinimumWidth(QFontMetrics(bold).horizontalAdvance(sort_->text()) + 34);
    sort_->hide();
    theme::onChange(sort_, [b = sort_] { b->setStyleSheet(theme::colouredButton(theme::current().gain)); });
    connect(sort_, &QPushButton::toggled, this, [this] { sortRows(); });
    tools->addWidget(sort_);
    right->addLayout(tools);
    nothing_ = new QLabel;
    nothing_->setAlignment(Qt::AlignCenter);
    nothing_->setWordWrap(true);
    right->addWidget(nothing_);
    area_->setVisible(false);
    areas_ = new QWidget;
    auto* areaGrid = new QGridLayout(areas_);
    areaGrid->setContentsMargins(0, 0, 0, 0);
    auto* areaGroup = new QButtonGroup(this);
    for (int k = 1; k < area_->count(); ++k) {
        auto* tile = new AreaTile(area_->itemData(k).toString(), prismMark(prisms_, 1, area_->itemData(k).toString()));
        tile->setObjectName("prismArea");
        areaGroup->addButton(tile, k);
        areaGrid->addWidget(tile, (k - 1) / 3, (k - 1) % 3);
        connect(tile, &QAbstractButton::clicked, this, [this, k] { area_->setCurrentIndex(k); });
        areaTiles_.push_back(tile);
    }
    areaGrid->setColumnStretch(3, 1);
    right->addWidget(areas_);
    right->addWidget(extra_);
    auto* rowsHost = new QWidget;
    rows_ = new QVBoxLayout(rowsHost);
    rows_->setContentsMargins(0, 0, 6, 0);
    rows_->setSpacing(6);
    rowsScroll_ = new QScrollArea;
    rowsScroll_->setWidgetResizable(true);
    rowsScroll_->setFrameShape(QFrame::NoFrame);
    rowsScroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    rowsScroll_->setWidget(rowsHost);
    right->addWidget(rowsScroll_, 1);
    right->addStretch(0);
    board->addLayout(right, 2);
    cardColumn_ = new QVBoxLayout;
    board->addLayout(cardColumn_);
    outer->addLayout(board, 1);

    strip_ = new DpsStrip;
    strip_->setTitle(tr("DPS with this prism"));
    outer->addWidget(strip_);
    sortPause_ = new QTimer(this);
    sortPause_->setSingleShot(true);
    sortPause_->setInterval(250);
    connect(sortPause_, &QTimer::timeout, this, [this] {
        if (modDps_ && modDps_->pending()) sortPause_->start();   // rows move once, when every value is in
        else sortRows();
    });
}

QComboBox* PrismDialog::boxOf(int slot) const {
    QComboBox* const boxes[] = {base_, area_, slot2_, slot3_};
    return slot >= 0 && slot < 4 ? boxes[slot] : nullptr;
}

void PrismDialog::selectSlot(int slot) {
    slot_ = slot;
    search_->clear();
    fillRows();
    refreshBoard();
    if (modDps_) modDps_->refresh();   // the rows shown are worked out first
}

// The chosen slot's rows: one for each entry of its list. Made again only when the list changed.
void PrismDialog::fillRows() {
    if (!isVisible()) return;   // showEvent
    QComboBox* box = slot_ == 1 || slot_ == 4 ? nullptr : boxOf(slot_);
    QString key = QString::number(slot_) + (rarity_->currentIndex() == 0 ? "rare" : "");
    if (box)
        for (int k = 1; k < box->count(); ++k) key += "|" + box->itemText(k);
    if (key == rowsKey_) return;
    rowsKey_ = key;
    clearLayout(rows_);
    rowOf_.clear();
    std::vector<int> kinds;
    if (box)
        for (int k = 1; k < box->count(); ++k) {
            const QString text = slot_ == 0 ? qs(prisms_["base"][box->itemData(k).toInt()].value("text", "")) : box->itemData(k).toString();
            int kind = kindOf(text);
            QPixmap icon = slot_ ? prismDiamond(prismMark(prisms_, slot_, text)) : QPixmap();   // as the game's list has it
            QString shown = prismLine(text);
            if (slot_ == 0) {
                const auto& base = prisms_["base"][box->itemData(k).toInt()];
                const std::string how = base.value("kind", "");
                kind = how == "replacement" ? Replace : how == "addition" ? Add : Other;
                icon = prismImage(how == "replacement" ? "Ethereal Prism: " + base.value("core", "")
                                  : how == "addition"  ? "Ethereal Prism: Haze"
                                                       : "Ethereal Prism: Phantasmagoria",
                                  rarity_->currentIndex() == 0);
                shown = box->itemText(k);
                // What the core talent does, under its name.
                if (how == "replacement") shown += "\n" + prismLine(baseLines(box->itemData(k).toInt())).replace(" | ", "\n");
            }
            auto* row = new PickRow;
            row->setObjectName("prismRow");
            row->setContent(text, {}, {}, true);
            row->setShown(shown.replace(" | ", "\n"), {});
            row->setIcon(icon);
            row->setProperty("entry", k);
            row->setProperty("kind", kind);
            row->setProperty("words", (text + " " + shown + " " + box->itemText(k)).toLower());
            connect(row, &PickRow::clicked, this, [box, k] { box->setCurrentIndex(k); });
            rows_->addWidget(row);
            rowOf_.push_back(row);
            if (std::find(kinds.begin(), kinds.end(), kind) == kinds.end()) kinds.push_back(kind);
        }
    rows_->addStretch(1);
    const QSignalBlocker quiet(tabs_);
    while (tabs_->count()) tabs_->removeTab(0);
    const std::pair<Kind, QString> names[] = {{Mutation, tr("Core talent")}, {Replace, tr("Replaces the core talent")}, {Add, tr("Adds to the core talent")},
                                              {Micro, tr("Micro")}, {Medium, tr("Medium")}, {Legendary, tr("Legendary Medium")}, {Other, tr("Other")}};
    tabs_->setTabData(tabs_->addTab(tr("All")), int(All));
    for (const auto& [kind, name] : names)
        if (std::find(kinds.begin(), kinds.end(), int(kind)) != kinds.end()) tabs_->setTabData(tabs_->addTab(name), int(kind));
    tabs_->setVisible(tabs_->count() > 2);
    filterRows();
}

void PrismDialog::filterRows() {
    const QStringList words = search_->text().toLower().split(' ', Qt::SkipEmptyParts);
    const int kind = tabs_->tabData(tabs_->currentIndex()).toInt();
    int shown = 0;
    for (PickRow* row : rowOf_) {
        const QString text = row->property("words").toString();
        const bool on = (kind == All || tabs_->count() < 2 || row->property("kind").toInt() == kind) &&
                        std::all_of(words.begin(), words.end(), [&](const QString& w) { return text.contains(w); });
        row->setVisible(on);
        shown += on;
    }
    nothing_->setText(tr("No affix matches the search."));
    nothing_->setVisible(boxOf(slot_) && slot_ != 1 && (shown == 0 || !boxOf(slot_)->isEnabled()));
}

// The rows by their DPS, best first, or in the list's own order.
void PrismDialog::sortRows() {
    const bool byDps = sort_->isChecked() && !sort_->isHidden();
    std::stable_sort(rowOf_.begin(), rowOf_.end(), [&](const PickRow* a, const PickRow* b) {
        const int x = a->property("entry").toInt(), y = b->property("entry").toInt();
        if (!byDps) return x < y;
        const auto good = [](const PickRow* r) { return r->dps().known && !std::isnan(r->dps().change); };
        if (good(a) != good(b)) return good(a);
        return good(a) && a->dps().change != b->dps().change ? a->dps().change > b->dps().change : x < y;
    });
    for (std::size_t i = 0; i < rowOf_.size(); ++i)
        if (rows_->itemAt(static_cast<int>(i))->widget() != rowOf_[i]) rows_->insertWidget(static_cast<int>(i), rowOf_[i]);
}

// Everything on the board, for the choices as they are.
void PrismDialog::refreshBoard() {
    if (!strip_) return;
    const nlohmann::json now = prism();
    fillHead(picture_, name_, info_, now, false);
    const bool legendary = rarity_->currentIndex() == 1;
    rarityButton_[legendary]->setChecked(true);
    heads_[3]->setVisible(legendary);   // a rare prism has no third slot (owner)
    slots_[3]->setVisible(legendary);
    if (slot_ == 3 && !legendary) slot_ = 2;
    const QColor ink = prismInk(now, false);
    const auto put = [&](int slot, const QString& text, const QString& shown, const QPixmap& icon, const QString& empty) {
        slots_[slot]->setContent(text.isEmpty() ? empty : text, {}, ink, text.isEmpty() ? QPixmap() : icon, text.isEmpty());
        if (!text.isEmpty()) slots_[slot]->setShown(shown);
        slots_[slot]->setSelected(slot == slot_);
    };
    const QString none = tr("Empty affix");
    const auto mark = [&](int slot, const QComboBox* box) { return prismDiamond(prismMark(prisms_, slot, box->currentData().toString())); };
    put(0, base_->currentIndex() > 0 ? base_->currentText() : QString(), base_->currentText(), prismPicture(now), none);
    put(1, area_->currentData().toString(), tr("%1 (columns x rows)").arg(area_->currentData().toString()), mark(1, area_), none);
    const auto rolled = [](RollEditor* roll) { return prismLine(roll->resolved()).replace(" | ", "\n"); };
    put(2, slot2_->currentData().toString(), rolled(slot2Roll_), mark(2, slot2_), none);
    put(3, slot3_->isEnabled() ? slot3_->currentData().toString() : QString(), rolled(slot3Roll_), mark(3, slot3_), none);
    const QStringList extra = extra_->toPlainText().split('\n', Qt::SkipEmptyParts);
    put(4, extra.join("\n"), extra.join("\n"), {}, tr("None"));

    const QComboBox* box = boxOf(slot_);
    const bool filled = box && box->isEnabled() && box->currentIndex() > 0;
    detail_->setVisible(filled);
    rolls_->setVisible(slot_ != 1);
    if (box) rolls_->setCurrentIndex(slot_);
    // A page of its own height: the stack would keep the tallest one's.
    for (int i = 0; i < rolls_->count(); ++i)
        rolls_->widget(i)->setSizePolicy(QSizePolicy::Preferred, i == rolls_->currentIndex() ? QSizePolicy::Maximum : QSizePolicy::Ignored);
    fillRows();
    const bool listed = slot_ == 0 || slot_ == 2 || (slot_ == 3 && legendary);
    rowsScroll_->setVisible(listed);
    search_->setVisible(listed);
    sort_->setVisible(listed && modDps_ && modDps_->active());
    if (!listed) tabs_->hide();
    areas_->setVisible(slot_ == 1);
    extra_->setVisible(slot_ == 4);
    for (PickRow* row : rowOf_) row->setSelected(box && row->property("entry").toInt() == box->currentIndex());
    for (std::size_t i = 0; i < areaTiles_.size(); ++i) {
        areaTiles_[i]->setCheckable(true);
        const bool on = area_->currentIndex() == static_cast<int>(i) + 1;
        if (on) areaTiles_[i]->setChecked(true);
        else if (areaTiles_[i]->isChecked()) {   // none chosen: a group keeps its last one otherwise
            areaTiles_[i]->group()->setExclusive(false);
            areaTiles_[i]->setChecked(false);
            areaTiles_[i]->group()->setExclusive(true);
        }
    }
    showCard();
    strip_->schedule();
}

void PrismDialog::showCard() {
    if (!isVisible()) return;
    const bool under = width() < kNarrow;
    QFrame* card = prismCard(prism(), false, prisms_);
    if (card_) {
        card_->hide();
        card_->deleteLater();
    }
    card_ = card;
    if (under) {
        card->setMinimumWidth(0);
        card->setMaximumWidth(QWIDGETSIZE_MAX);
        slotColumn_->insertWidget(slotColumn_->count() - 1, card);
    } else {
        cardColumn_->insertWidget(0, card, 0, Qt::AlignTop);
    }
    cardUnder_ = under;
}

void PrismDialog::showEvent(QShowEvent* e) {
    QDialog::showEvent(e);
    refreshBoard();
}

void PrismDialog::resizeEvent(QResizeEvent* e) {
    QDialog::resizeEvent(e);
    if (card_ && cardUnder_ != (width() < kNarrow)) showCard();
}

// Up and Down in the search box go through the rows it leaves.
bool PrismDialog::eventFilter(QObject* watched, QEvent* e) {
    if (watched == search_ && e->type() == QEvent::KeyPress) {
        const int key = static_cast<QKeyEvent*>(e)->key();
        QComboBox* box = boxOf(slot_);
        if ((key == Qt::Key_Down || key == Qt::Key_Up) && box) {
            std::vector<PickRow*> shown;
            for (PickRow* row : rowOf_)
                if (!row->isHidden()) shown.push_back(row);
            if (shown.empty()) return true;
            const auto now = std::find_if(shown.begin(), shown.end(), [&](const PickRow* r) { return r->property("entry").toInt() == box->currentIndex(); });
            auto next = shown.begin();
            if (now != shown.end()) next = key == Qt::Key_Down ? (now + 1 == shown.end() ? now : now + 1) : (now == shown.begin() ? now : now - 1);
            box->setCurrentIndex((*next)->property("entry").toInt());
            rowsScroll_->ensureWidgetVisible(*next);
            return true;
        }
    }
    return QDialog::eventFilter(watched, e);
}

PickRow* PrismDialog::rowFor(int slot, int entry) const {
    if (slot != slot_) return nullptr;
    for (PickRow* row : rowOf_)
        if (row->property("entry").toInt() == entry) return row;
    return nullptr;
}

void PrismDialog::showEntryDps(int slot, int entry, const ModDpsValue& v) {
    if (slot == 1 && entry > 0 && entry <= static_cast<int>(areaTiles_.size())) static_cast<AreaTile*>(areaTiles_[entry - 1])->setDps(v);
    if (PickRow* row = rowFor(slot, entry)) {
        row->setDps(v);
        if (!sortPause_->isActive()) sortPause_->start();
    }
}

// --- Inverse Image ---------------------------------------------------------------------------------

void InverseDialog::buildHead(QVBoxLayout* column) { column->addLayout(headRow(picture_, name_, info_)); }

void InverseDialog::refresh() {
    const nlohmann::json now = inverse();
    fillHead(picture_, name_, info_, now, true);
    QFrame* card = prismCard(now, true, nlohmann::json::object());
    if (card_) {
        card_->hide();
        card_->deleteLater();
    }
    card_ = card;
    cardColumn_->insertWidget(0, card, 0, Qt::AlignTop);
    if (strip_) strip_->schedule();
}

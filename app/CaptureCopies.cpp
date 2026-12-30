#include "CaptureCopies.h"

#include "Preferences.h"
#include "Theme.h"

#include <QApplication>
#include <QCursor>
#include <QElapsedTimer>
#include <QEvent>
#include <QHash>
#include <QPainter>
#include <QPixmap>
#include <QPointer>
#include <QTimer>
#include <QWidget>

#include <algorithm>

namespace capturecopies {

namespace {

double g_lastMs = 0.0;

bool isPopup(const QWidget* w) {
    const Qt::WindowType type = w->windowType();
    return w->isWindow() && (type == Qt::ToolTip || type == Qt::Popup);
}

// The crafting and picker windows, Settings and the app's other windows over its main one.
bool isDialog(const QWidget* w) { return w->isWindow() && w->windowType() == Qt::Dialog; }

// The main window, the one OBS records: the last of the parents, else any window that is no popup or dialog.
QWidget* mainOf(const QWidget* w) {
    QWidget* top = w->window();
    while (top->parentWidget()) top = top->parentWidget()->window();
    if (!isPopup(top) && !isDialog(top)) return top;
    for (QWidget* any : QApplication::topLevelWidgets())
        if (any->isVisible() && any->windowType() == Qt::Window) return any;
    return nullptr;
}

// The app window a popup belongs to: its parents' first that is no popup itself (a keyword card's parent is a card), else the
// active one, else any.
QWidget* hostOf(const QWidget* popup) {
    for (const QWidget* w = popup; w; w = w->window()->parentWidget())
        if (!isPopup(w->window())) return w->window();
    if (QWidget* active = QApplication::activeWindow(); active && !isPopup(active)) return active;
    QWidget* any = nullptr;
    for (QWidget* w : QApplication::topLevelWidgets())
        if (w->isVisible() && !isPopup(w) && (!any || w->geometry().contains(popup->geometry().center()))) any = w;
    return any;
}

// Not 0: Windows sends the mouse through a window that is fully see-through, and a held card must take it.
constexpr double kUnseen = 0.01;

QRect areaOf(const QWidget* host) { return {host->mapToGlobal(QPoint(0, 0)), host->size()}; }

// Where a card goes to lie inside `area`: moved in, but beside the pointer when that would put it on it (the card would take the
// mouse from what it is for). False: no room.
bool fitIn(QRect& card, const QRect& area, const QPoint& mouse) {
    if (area.contains(card)) return true;
    if (card.width() > area.width() || card.height() > area.height()) return false;
    constexpr int kGap = 12;
    card.moveLeft(std::clamp(card.left(), area.left(), area.right() - card.width() + 1));
    card.moveTop(std::clamp(card.top(), area.top(), area.bottom() - card.height() + 1));
    if (!card.contains(mouse)) return true;
    const QPoint in = card.topLeft();
    for (const QPoint& at : {QPoint(mouse.x() - kGap - card.width(), in.y()), QPoint(mouse.x() + kGap, in.y()),
                             QPoint(in.x(), mouse.y() - kGap - card.height()), QPoint(in.x(), mouse.y() + kGap)}) {
        card.moveTopLeft(at);
        if (area.contains(card)) return true;
    }
    return false;
}

// A hover card's own window: inside the app's and unseen, or as ever when it has no room there.
void settle(QWidget* popup) {
    if (popup->windowType() != Qt::ToolTip) return;
    const QWidget* host = hostOf(popup);
    QRect at = popup->geometry();
    const bool inside = host && fitIn(at, areaOf(host), QCursor::pos());
    popup->setWindowOpacity(inside ? kUnseen : 1.0);
    if (inside && at != popup->geometry()) popup->move(popup->pos() + at.topLeft() - popup->geometry().topLeft());   // pos() has a frame, if any
}

// Where a window's picture is drawn. A card inside a dialog: in the dialog, whose own picture then has it. A dropdown list or a
// card with no room in the dialog, which may reach past its edge, and a dialog itself: in the main window.
QWidget* canvasOf(const QWidget* w) {
    QWidget* host = isDialog(w) ? nullptr : hostOf(w);
    if (host && (!isDialog(host) || w->windowOpacity() < 1.0)) return host;
    QWidget* top = mainOf(w);
    return top ? top : host;
}

// As it opens, a dialog comes inside the main window, smaller if it must be and can be; how the user sizes and places it later
// is theirs. One that has no room even so keeps its top left corner in sight.
void bringIn(QWidget* dialog, const QWidget* host) {
    if (dialog->isMaximized() || !host->isVisible() || host->isMinimized()) return;
    const QRect area = areaOf(host);
    const int bar = std::max(0, dialog->geometry().top() - dialog->frameGeometry().top());   // its title bar
    if (area.contains(dialog->geometry().adjusted(0, -bar, 0, 0))) return;
    const QSize least = dialog->minimumSizeHint().expandedTo(dialog->minimumSize());
    const QSize size = dialog->size().boundedTo(area.size() - QSize(0, bar)).expandedTo(least);
    if (size != dialog->size()) dialog->resize(size);
    const QPoint now = dialog->geometry().topLeft();
    const QPoint to(std::max(area.left(), std::min(now.x(), area.right() - size.width() + 1)),
                    std::max(area.top() + bar, std::min(now.y(), area.bottom() - size.height() + 1)));
    if (to != now) dialog->move(dialog->pos() + to - now);
}

class Copy : public QWidget {
public:
    Copy(QWidget* popup, QWidget* host) : QWidget(host), popup_(popup) {
        setObjectName("captureCopy");
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_NoSystemBackground);
        setFocusPolicy(Qt::NoFocus);
        take();
        follow();
        show();
        raise();
    }
    void follow() {
        if (!popup_) return;
        QRect at(parentWidget()->mapFromGlobal(popup_->geometry().topLeft()), popup_->size());
        bar_ = isDialog(popup_) ? std::max(0, popup_->geometry().top() - popup_->frameGeometry().top()) : 0;
        at.setTop(at.top() - bar_);
        const bool was = inSight();
        setGeometry(at);
        if (!was && inSight()) takeSoon();   // it was not kept up to date while out of sight
    }
    // Once for all the changes of this turn of the event loop. A dialog that keeps changing (a live Dummy run, moving slates)
    // is drawn at most 30 times a second, and for at most a fifth of the time.
    void takeSoon() {
        if (waiting_ || taking_) return;
        waiting_ = true;
        const int gap = popup_ && isDialog(popup_) ? std::max(33, static_cast<int>(5.0 * cost_)) : 0;
        const int wait = last_.isValid() ? std::max(0, gap - static_cast<int>(last_.elapsed())) : 0;
        QTimer::singleShot(wait, this, [this] {
            waiting_ = false;
            if (!inSight()) return;
            take();
            update();
        });
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.drawPixmap(0, bar_, picture_);
        if (!popup_ || !isDialog(popup_)) return;
        const theme::Tokens& t = theme::current();
        if (bar_ > 0) {   // Windows draws the real one, which is no part of the picture
            const QRect bar(0, 0, width(), bar_);
            p.fillRect(bar, t.panel);
            p.setPen(t.text);
            p.drawText(bar.adjusted(10, 0, -10, 0), Qt::AlignVCenter | Qt::AlignLeft, popup_->windowTitle());
        }
        p.setPen(t.borderStrong);
        p.drawRect(rect().adjusted(0, 0, -1, -1));
    }

private:
    void take() {
        if (!popup_) return;
        QElapsedTimer clock;
        clock.start();
        taking_ = true;   // drawing it may ask it to draw again
        picture_ = popup_->grab();
        taking_ = false;
        g_lastMs = cost_ = clock.nsecsElapsed() / 1e6;
        last_.start();
    }
    bool inSight() const { return parentWidget()->isVisible() && !parentWidget()->isMinimized() && geometry().intersects(parentWidget()->rect()); }
    QPointer<QWidget> popup_;
    int bar_ = 0;         // a dialog's title bar, over the picture
    double cost_ = 0.0;   // ms the last picture took
    QElapsedTimer last_;
    QPixmap picture_;
    bool waiting_ = false;
    bool taking_ = false;
};

class Watcher : public QObject {
public:
    using QObject::QObject;
    ~Watcher() override {
        for (auto it = copies_.begin(); it != copies_.end(); ++it) {
            if (isPopup(it.key())) it.key()->setWindowOpacity(1.0);
            delete it.value();
        }
    }
    // A window just shown, or open as the setting went on.
    void start(QWidget* w) {
        if (!w->isVisible() || copies_.value(w)) return;
        if (isPopup(w)) settleNow(w);   // a skill card sets its own opacity as it first shows
        QWidget* host = canvasOf(w);
        if (!host || host == w) {
            if (isPopup(w)) w->setWindowOpacity(1.0);
            return;
        }
        if (isDialog(w)) bringIn(w, host);
        auto* copy = new Copy(w, host);
        copies_[w] = copy;
        connect(w, &QObject::destroyed, copy, [this, gone = w] { delete copies_.take(gone); });
    }
    std::vector<QWidget*> shown() const {
        std::vector<QWidget*> out;
        for (const QPointer<Copy>& c : copies_)
            if (c) out.push_back(c);
        return out;
    }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        switch (event->type()) {
            case QEvent::Show: case QEvent::Hide: case QEvent::Move: case QEvent::Resize: case QEvent::UpdateRequest: break;
            default: return false;
        }
        if (!watched->isWidgetType()) return false;
        auto* w = static_cast<QWidget*>(watched);
        if (!isPopup(w) && !isDialog(w)) return false;
        if (settling_) return false;
        if (event->type() == QEvent::Show) {
            if (event->spontaneous()) return false;
            settleNow(w);   // before it is on the screen
            QTimer::singleShot(0, this, [this, popup = QPointer<QWidget>(w)] {   // once it is laid out and in its place
                if (popup) start(popup);
            });
            return false;
        }
        const auto it = copies_.find(w);
        if (it == copies_.end()) return false;
        if (event->type() == QEvent::Hide || !it.value()) {
            delete it.value();
            copies_.erase(it);
            if (isPopup(w)) w->setWindowOpacity(1.0);
        } else {
            if (event->type() != QEvent::UpdateRequest) {
                settleNow(w);
                it.value()->follow();
                // The screen's own word on where the window went may come after, with the place it was first moved to.
                QTimer::singleShot(0, it.value().data(), [this, w, copy = it.value().data()] {
                    settleNow(w);
                    copy->follow();
                });
            }
            if (event->type() != QEvent::Move) it.value()->takeSoon();
        }
        return false;
    }

private:
    void settleNow(QWidget* popup) {
        settling_ = true;
        settle(popup);
        settling_ = false;
    }
    QHash<QWidget*, QPointer<Copy>> copies_;
    bool settling_ = false;   // moving a card is what brought this event
};

QPointer<Watcher> g_watcher;

}  // namespace

void apply() {
    if (prefs::captureHovers() == !g_watcher.isNull()) return;
    if (g_watcher) {
        delete g_watcher;
        return;
    }
    g_watcher = new Watcher(qApp);
    qApp->installEventFilter(g_watcher);
    for (QWidget* w : QApplication::topLevelWidgets())   // Settings itself, where it was just switched on
        if (isDialog(w)) g_watcher->start(w);
}

std::vector<QWidget*> shown() { return g_watcher ? g_watcher->shown() : std::vector<QWidget*>(); }
double lastMs() { return g_lastMs; }

}  // namespace capturecopies

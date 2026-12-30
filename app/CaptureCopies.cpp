#include "CaptureCopies.h"

#include "Preferences.h"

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
        if (popup_) setGeometry(QRect(parentWidget()->mapFromGlobal(popup_->geometry().topLeft()), popup_->size()));
    }
    // Once for all the changes of this turn of the event loop.
    void takeSoon() {
        if (waiting_ || taking_) return;
        waiting_ = true;
        QTimer::singleShot(0, this, [this] {
            waiting_ = false;
            take();
            update();
        });
    }

protected:
    void paintEvent(QPaintEvent*) override { QPainter(this).drawPixmap(0, 0, picture_); }

private:
    void take() {
        if (!popup_) return;
        QElapsedTimer clock;
        clock.start();
        taking_ = true;   // drawing it may ask it to draw again
        picture_ = popup_->grab();
        taking_ = false;
        g_lastMs = clock.nsecsElapsed() / 1e6;
    }
    QPointer<QWidget> popup_;
    QPixmap picture_;
    bool waiting_ = false;
    bool taking_ = false;
};

class Watcher : public QObject {
public:
    using QObject::QObject;
    ~Watcher() override {
        for (auto it = copies_.begin(); it != copies_.end(); ++it) {
            it.key()->setWindowOpacity(1.0);
            delete it.value();
        }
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
        if (!w->isWindow() || !isPopup(w)) return false;
        if (settling_) return false;
        if (event->type() == QEvent::Show) {
            if (event->spontaneous()) return false;
            settleNow(w);   // before it is on the screen
            QTimer::singleShot(0, this, [this, popup = QPointer<QWidget>(w)] {   // once it is laid out and in its place
                if (!popup || !popup->isVisible() || copies_.value(popup)) return;
                QWidget* host = hostOf(popup);
                if (!host) return popup->setWindowOpacity(1.0);
                settleNow(popup);   // a skill card sets its own opacity as it first shows
                auto* copy = new Copy(popup, host);
                copies_[popup] = copy;
                connect(popup, &QObject::destroyed, copy, [this, gone = popup.data()] { delete copies_.take(gone); });
            });
            return false;
        }
        const auto it = copies_.find(w);
        if (it == copies_.end()) return false;
        if (event->type() == QEvent::Hide || !it.value()) {
            delete it.value();
            copies_.erase(it);
            w->setWindowOpacity(1.0);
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
}

std::vector<QWidget*> shown() { return g_watcher ? g_watcher->shown() : std::vector<QWidget*>(); }
double lastMs() { return g_lastMs; }

}  // namespace capturecopies

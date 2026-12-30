#include "DpsRank.h"

#include "DpsAsk.h"
#include "Theme.h"

#include <QCoreApplication>
#include <QMetaObject>
#include <QThread>
#include <QThreadPool>

#include <algorithm>
#include <cmath>
#include <limits>

void DpsRanker::rank(const QString& key, const std::function<Job()>& make) {
    if (key == key_) return;
    cancel(false);
    key_ = key;
    if (const Changes* changes = known(key)) {
        if (show) show(*changes);
        return;
    }
    Job job = make();
    if (!job) return;
    auto cancelled = std::make_shared<std::atomic<bool>>(false);
    auto done = std::make_shared<std::atomic<bool>>(false);
    run_ = {std::thread([this, job = std::move(job), cancelled, done, key] {
                struct Done {
                    std::atomic<bool>& flag;
                    ~Done() { flag = true; }
                } finished{*done};
                Changes changes = job(*cancelled);
                if (*cancelled) return;
                // Back on the window's thread (dropped with this: the destructor joins every run first).
                QMetaObject::invokeMethod(this, [this, changes = std::move(changes), key]() mutable {
                    keep(key, std::move(changes));
                    if (key == key_ && show) show(known_[key]);
                }, Qt::QueuedConnection);
            }),
            cancelled, done};
}

void DpsRanker::keep(const QString& key, Changes changes) {
    constexpr std::size_t kMost = 200;   // states; a list changes with every edit of the build
    if (known_.size() >= kMost) known_.clear();
    known_[key] = std::move(changes);
}

const DpsRanker::Changes* DpsRanker::known(const QString& key) const {
    const auto it = known_.find(key);
    return it == known_.end() ? nullptr : &it->second;
}

void DpsRanker::stop(bool all) {
    cancel(all);
    key_.clear();
}

void DpsRanker::cancel(bool all) {
    if (run_.cancel) *run_.cancel = true;
    if (run_.thread.joinable()) cancelled_.push_back(std::move(run_));
    run_ = {};
    // The window never waits for a cancelled run: finished ones join at once, the others later or when closing.
    std::erase_if(cancelled_, [all](Run& run) {
        if (!all && !*run.done) return false;
        run.thread.join();
        return true;
    });
}

void DpsRanker::wait() {
    if (run_.thread.joinable()) run_.thread.join();
    QCoreApplication::sendPostedEvents(this);
}

namespace dpsrank {

double dpsOrNaN(const std::function<double(const nlohmann::json&)>& dps, const nlohmann::json& build) {
    try {
        return dps(build);
    } catch (...) {
        return std::numeric_limits<double>::quiet_NaN();
    }
}

void onWorkers(std::size_t count, const std::atomic<bool>& cancel, const std::function<void(std::size_t)>& work, unsigned most) {
    // At low priority: the app's own DPS (the results panel, the hovers) and the window come first.
    QThreadPool pool;
    pool.setThreadPriority(QThread::LowPriority);
    const std::size_t workers = std::clamp<std::size_t>(std::thread::hardware_concurrency(), 1, most);
    pool.setMaxThreadCount(static_cast<int>(workers));
    for (std::size_t w = 0; w < workers; ++w)
        pool.start([&, w] {
            for (std::size_t i = w; i < count && !cancel; i += workers) {
                try {
                    work(i);
                } catch (...) {   // its value stays unknown
                }
            }
        });
    pool.waitForDone();
}

bool none(double change) { return std::abs(change) < 0.00005; }

QString text(double change, bool hover) {
    if (std::isnan(change)) return {};
    if (none(change)) return QString::fromUtf8("±0%");
    if (hover) return dpsPercent(change);
    return QString("%1%2%").arg(change > 0 ? "+" : "").arg(change * 100.0, 0, 'f', std::abs(change) < 0.1 ? 2 : 1);
}

QColor colour(double change) {
    const theme::Tokens& t = theme::current();
    return change > 0.00005 ? t.gain : change < -0.00005 ? t.loss : t.muted;
}

bool before(double a, double b) {
    if (std::isnan(a) || std::isnan(b)) return !std::isnan(a) && std::isnan(b);
    return a > b;
}

QRectF paintPill(QPainter& p, QPointF at, const QString& text, QColor colour, bool stale) {
    const theme::Tokens& t = theme::current();
    const QFontMetrics fm(p.font());
    const QRectF pill(at, QSizeF(fm.horizontalAdvance(text) + 10, fm.height() + 2));
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(t.base.red(), t.base.green(), t.base.blue(), 220));
    p.drawRoundedRect(pill, theme::radiusSmall(), theme::radiusSmall());
    if (stale) colour.setAlpha(110);
    p.setPen(colour);
    p.drawText(pill, Qt::AlignCenter, text);
    return pill;
}

}  // namespace dpsrank

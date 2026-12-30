#pragma once

#include <QColor>
#include <QObject>
#include <QPainter>
#include <QString>

#include <nlohmann/json.hpp>

#include <atomic>
#include <cstddef>
#include <functional>
#include <map>
#include <memory>
#include <thread>
#include <utility>
#include <vector>

// The lists sorted by what each entry would do to the DPS (the skill and support pickers, the Pactspirits tab's
// inventories): every entry worked out in the background at once, then shown and sorted in one go.

// Keeps a list's DPS changes: rank() for the state it shows now (key). A state known already shows at once; else its job
// runs on another thread and a run for an older state is cancelled. The window never waits for a run.
class DpsRanker : public QObject {
public:
    using Changes = std::map<QString, double>;   // by the entry's name, as a fraction (NaN: cannot be worked out)
    // Made on the window's thread (it copies what it needs), run on another, stopping early when `cancel` is set.
    using Job = std::function<Changes(const std::atomic<bool>& cancel)>;

    explicit DpsRanker(QObject* parent = nullptr) : QObject(parent) {}
    ~DpsRanker() override { stop(true); }

    std::function<void(const Changes&)> show;   // on the window's thread: the changes of the state asked for last

    void rank(const QString& key, const std::function<Job()>& make);   // make: only called when they must be worked out
    void keep(const QString& key, Changes changes);                    // known without a run
    const Changes* known(const QString& key) const;
    const QString& key() const { return key_; }                        // the state asked for last
    // Cancels the run and forgets the state asked for; all: also waits until every run has ended (for closing).
    void stop(bool all = false);
    void clear() {   // another DPS function: nothing known holds
        stop();
        known_.clear();
    }
    void wait();   // for the run, and shows what it found (checks)

private:
    struct Run {
        std::thread thread;
        std::shared_ptr<std::atomic<bool>> cancel, done;
    };
    void cancel(bool all);
    QString key_;
    std::map<QString, Changes> known_;
    Run run_;
    std::vector<Run> cancelled_;
};

namespace dpsrank {

// A build's DPS; NaN when it cannot be worked out (an error would end the worker thread).
double dpsOrNaN(const std::function<double(const nlohmann::json&)>& dps, const nlohmann::json& build);
// Runs `work` for 0 to count - 1 on at most `most` worker threads, no new one once `cancel` is set.
void onWorkers(std::size_t count, const std::atomic<bool>& cancel, const std::function<void(std::size_t)>& work, unsigned most = 16);

bool none(double change);   // shown as ±0%
// "+3.21%", "+12.3%", "±0%"; empty for NaN. hover: with the two decimals the hover cards have, whatever its size.
QString text(double change, bool hover = false);
QColor colour(double change);                      // gain, loss or muted
bool before(double a, double b);                   // the order of the lists: the highest first, NaN last
// The number in its pill at `at`, in the painter's font (small, bold); stale: dimmed, being worked out again.
QRectF paintPill(QPainter& p, QPointF at, const QString& text, QColor colour, bool stale);

}  // namespace dpsrank

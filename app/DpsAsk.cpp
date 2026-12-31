#include "DpsAsk.h"

#include "Theme.h"

#include <QCoreApplication>
#include <QMetaObject>

#include <algorithm>
#include <cmath>
#include <string>

namespace {

QString words(const char* text) { return QCoreApplication::translate("DpsAsk", text); }

// Whole points, as the game's lines have them: enough to get there, and no more than can be lost.
QString points(double bonus) { return QString::number(std::ceil(bonus - 1e-6), 'f', 0) + "%"; }
QString spare(double bonus) { return QString::number(std::floor(bonus + 1e-6), 'f', 0) + "%"; }

// The same frames counted: with another Finisher in it a combo is longer, not slower.
bool sameKind(const std::optional<tob::CastBreakpoint>& from, const std::optional<tob::CastBreakpoint>& to) {
    return from && to && from->trigger == to->trigger && from->attacks == to->attacks;
}

bool towards(const std::optional<tob::CastBreakpoint>& from, const std::optional<tob::CastBreakpoint>& to) {
    return sameKind(from, to) && from->frames == to->frames && to->speed > from->speed * (1.0 + 1e-9) && to->toNext;
}

// Gale Slash's combo: Attack Speed's words.
QString attackNote(const tob::CastBreakpoint& from, const tob::CastBreakpoint& to) {
    if (to.frames < from.frames) return words(QT_TRANSLATE_NOOP("DpsAsk", "reaches an Attack Speed breakpoint"));
    if (to.frames > from.frames) return words(QT_TRANSLATE_NOOP("DpsAsk", "falls below an Attack Speed breakpoint"));
    if (towards(from, to)) return words(QT_TRANSLATE_NOOP("DpsAsk", "+%1 Attack Speed to next breakpoint")).arg(points(*to.toNext));
    if (to.speed < from.speed * (1.0 - 1e-9)) return words(QT_TRANSLATE_NOOP("DpsAsk", "%1 Attack Speed to spare")).arg(spare(to.spare));
    return {};
}

} // namespace

QString DpsLine::text() const { return label.arg(dpsPercent(change)) + (note.isEmpty() ? QString() : " (" + note + ")"); }

QString breakpointNote(const std::optional<tob::CastBreakpoint>& from, const std::optional<tob::CastBreakpoint>& to) {
    if (!sameKind(from, to)) return {};
    if (from->attacks) return attackNote(*from, *to);
    if (to->frames < from->frames) return words(QT_TRANSLATE_NOOP("DpsAsk", "reaches a Cast Speed breakpoint"));
    if (to->frames > from->frames) return words(QT_TRANSLATE_NOOP("DpsAsk", "falls below a Cast Speed breakpoint"));
    if (towards(from, to)) return words(QT_TRANSLATE_NOOP("DpsAsk", "+%1 Cast Speed to next breakpoint")).arg(points(*to->toNext));
    if (to->speed < from->speed * (1.0 - 1e-9)) return words(QT_TRANSLATE_NOOP("DpsAsk", "%1 Cast Speed to spare")).arg(spare(to->spare));
    return {};
}

QString dpsPercent(double change) { return (change >= 0 ? "+" : "") + QString::number(change * 100.0, 'f', 2) + "%"; }

QString dpsColourName(double change) {
    return change > 1e-9 ? theme::current().gain.name() : change < -1e-9 ? theme::current().loss.name() : "";
}

QString dpsChangeHtml(double change) {
    const QString text = dpsPercent(change), colour = dpsColourName(change);
    return colour.isEmpty() ? text : "<span style='color:" + colour + "'>" + text + "</span>";
}

DpsLines dpsLines(const DpsAsk& ask, const DpsOfAsk& found) {
    const std::vector<double>& dps = found.dps;
    DpsLines out;
    if (dps.size() != ask.builds.size() || dps.empty() || !(dps[0] > 0.0)) return out;
    for (int i = 0; i < ask.labels.size(); ++i)
        out.push_back({ask.labels[i], dps[static_cast<std::size_t>(i) + 1] / dps[0] - 1.0,
                       breakpointNote(found.breakpoints[0], found.breakpoints[static_cast<std::size_t>(i) + 1])});
    if (found.atNext > 0.0)
        out.foot = words(found.breakpoints[0]->attacks ? QT_TRANSLATE_NOOP("DpsAsk", "Next breakpoint: +%1 Attack Speed for %2 DPS")
                                                       : QT_TRANSLATE_NOOP("DpsAsk", "Next breakpoint: +%1 Cast Speed for %2 DPS")).arg(points(found.needed), dpsPercent(found.atNext / dps[0] - 1.0));
    return out;
}

DpsOfAsk dpsOfAll(const DpsAsk& ask, const std::function<double(const nlohmann::json&)>& dps) {
    DpsOfAsk out;
    out.dps.resize(ask.builds.size());
    out.breakpoints.resize(ask.builds.size());
    if (ask.builds.empty()) return out;
    const auto work = [&](std::size_t i) {
        tob::BreakpointLook look;
        out.dps[i] = dps(ask.builds[i]);
        out.breakpoints[i] = look.found;
    };
    std::vector<std::future<void>> jobs;
    for (std::size_t i = 1; i < ask.builds.size(); ++i)
        jobs.push_back(std::async(std::launch::async, [&, i] { work(i); }));
    work(0);
    for (auto& j : jobs) j.wait();
    // A line that only moves towards the breakpoint shows no gain: what reaching it would give.
    const auto& now = out.breakpoints[0];
    if (std::any_of(out.breakpoints.begin() + 1, out.breakpoints.end(), [&](const auto& to) { return towards(now, to); }) && now->toNext) {
        nlohmann::json there = ask.builds[0];
        if (!there.contains("extra_lines") || !there["extra_lines"].is_array()) there["extra_lines"] = nlohmann::json::array();
        there["extra_lines"].push_back("+" + points(*now->toNext).toStdString() + (now->attacks ? " Attack Speed" : " Cast Speed"));
        tob::BreakpointLook look;
        const double reached = dps(there);
        if (look.found && look.found->frames < now->frames) {
            out.needed = *now->toNext;
            out.atNext = reached;
        }
    }
    return out;
}

QString dpsLinesHtml(const DpsLines& lines) {
    QStringList parts;
    const auto muted = [](const QString& text) { return "<span style='color:" + theme::current().muted.name() + "'>" + text + "</span>"; };
    for (const DpsLine& l : lines) parts << l.label.arg(dpsChangeHtml(l.change)) + (l.note.isEmpty() ? QString() : " " + muted("(" + l.note + ")"));
    if (!lines.foot.isEmpty()) parts << muted(lines.foot);
    return parts.join("<br>");
}

QString dpsLinesText(const DpsLines& lines) {
    QStringList parts;
    for (const DpsLine& l : lines) parts << l.text();
    if (!lines.foot.isEmpty()) parts << lines.foot;
    return parts.join("\n");
}

std::optional<DpsLines> DpsAsker::ask(const nlohmann::json& build, const QString& key, const std::function<DpsAsk()>& make) {
    if (!dps_) return DpsLines{};
    const std::size_t hash = std::hash<std::string>{}(build.dump());
    if (hash != build_) {   // the build changed: earlier lines no longer hold
        lines_.clear();
        build_ = hash;
    }
    if (auto it = lines_.find(key); it != lines_.end()) return it->second;
    if (running_) return std::nullopt;   // one at a time: done() asks again for the latest hover
    DpsAsk ask = make();
    if (ask.builds.empty()) return lines_[key] = DpsLines{};
    running_ = true;
    if (job_.valid()) job_.wait();
    job_ = std::async(std::launch::async, [this, dps = dps_, ask = std::move(ask), key, hash] {
        DpsLines lines = dpsLines(ask, dpsOfAll(ask, dps));
        // Back on the asker's thread (dropped if it is gone; its destructor waits for this job first).
        QMetaObject::invokeMethod(this, [this, key, hash, lines = std::move(lines)] {
            running_ = false;
            if (hash == build_) lines_[key] = lines;
            if (done) done();
        }, Qt::QueuedConnection);
    });
    return std::nullopt;
}

void DpsAsker::wait() {
    if (job_.valid()) job_.wait();
}

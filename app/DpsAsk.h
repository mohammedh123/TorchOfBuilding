#pragma once

#include <QColor>
#include <QObject>
#include <QString>
#include <QStringList>

#include <nlohmann/json.hpp>

#include <cstddef>
#include <functional>
#include <future>
#include <map>
#include <optional>
#include <vector>

#include "tob/Breakpoint.h"

// The pages' hover DPS (the Talent and Pactspirit pages): what taking or dropping a pick would change, worked out
// with the main window's DPS function on the build and on one variant per line.

// What a hover's lines compare: the build itself first, then one variant per label. Each label has a %1 for the
// change ("Allocating <b>one</b> point: %1 DPS").
struct DpsAsk {
    QStringList labels;
    std::vector<nlohmann::json> builds;
};

// One line: its label and its variant's change against the build (0.011 is +1.10%).
struct DpsLine {
    QString label;
    double change = 0.0;
    QString note;   // what the change does to the distance to a Cast or Attack Speed breakpoint (breakpointNote), or empty
    QString text() const;   // the label with its change, plain
};
struct DpsLines : std::vector<DpsLine> {
    QString foot;   // under them: the build's next Cast Speed breakpoint and its DPS, when a line only moves towards it
};

// The DPS of each build of an ask, and the Cast Speed breakpoints (tob/Breakpoint.h) of those cast on whole frames.
struct DpsOfAsk {
    std::vector<double> dps;
    std::vector<std::optional<tob::CastBreakpoint>> breakpoints;
    double needed = 0.0, atNext = 0.0;   // the Cast Speed Bonus (%) to the first build's next breakpoint, and its DPS there
};

// What going from one build to the other does on the way to a breakpoint: "+75% Cast Speed to next breakpoint",
// "reaches a Cast Speed breakpoint", ...; empty when neither is cast on whole frames or its Cast Speed stays.
QString breakpointNote(const std::optional<tob::CastBreakpoint>& from, const std::optional<tob::CastBreakpoint>& to);

QString dpsPercent(double change);       // "+1.10%", "-2.00%"
QString dpsColourName(double change);    // green for a gain, red for a loss, empty for none
QString dpsChangeHtml(double change);    // the percentage in its colour (rich text)
// The lines from the DPS of the ask's builds (the build first); none when the build's DPS is not positive.
DpsLines dpsLines(const DpsAsk& ask, const DpsOfAsk& found);
// The DPS of every build of an ask, the variants side by side (the editors' DPS function is safe on worker threads).
DpsOfAsk dpsOfAll(const DpsAsk& ask, const std::function<double(const nlohmann::json&)>& dps);
QString dpsLinesHtml(const DpsLines& lines);   // one per row (<br>), each change in its colour
QString dpsLinesText(const DpsLines& lines);   // one per row ("\n"), plain

// Works the hovers' asks out off the UI thread, one at a time, and keeps their lines for the build they were worked
// out for (by its text's hash: an edit anywhere drops them). ask() never waits: while a job runs it says "not yet",
// and once a job ends done() runs on the asker's thread, where the page asks again for what is hovered then.
class DpsAsker : public QObject {
public:
    using Dps = std::function<double(const nlohmann::json&)>;
    explicit DpsAsker(QObject* parent = nullptr) : QObject(parent) {}
    ~DpsAsker() override { wait(); }   // a job's queued result is dropped with the asker

    void setDps(Dps dps) { dps_ = std::move(dps); }
    const Dps& dps() const { return dps_; }
    // The lines for key under build (none without a DPS function or when make() asks nothing), or nullopt while they
    // are worked out. make() is called only when they must be.
    std::optional<DpsLines> ask(const nlohmann::json& build, const QString& key, const std::function<DpsAsk()>& make);
    void wait();   // for the job running, if any

    std::function<void()> done;

private:
    Dps dps_;
    std::map<QString, DpsLines> lines_;   // worked out for the build `build_` hashes to
    std::size_t build_ = 0;
    std::future<void> job_;
    bool running_ = false;
};

#pragma once

#include "tob/AreaMap.h"

#include "RangeMap.h"

#include <QScrollArea>

#include <vector>

class QLabel;
class QVBoxLayout;

// The circles of a build's skills round one middle, at one scale in metres, seen from above as the Config tab's Position
// map is. Each has its colour and its radius written on it; a dashed one is a reach (tob::AreaCircle::Kind).
class AreaDiagram : public QWidget {
    Q_OBJECT

public:
    explicit AreaDiagram(QWidget* parent = nullptr);
    void setCircles(std::vector<tob::AreaMap::Circle> circles);   // the biggest first
    rangemap::Scale scale() const;
    static QColor colour(int index);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    void drawCircles(QPainter& p) const;
    void drawRadii(QPainter& p) const;   // the metres on each circle, kept apart

    std::vector<tob::AreaMap::Circle> circles_;
};

// The Sheet's Area tab (owner, 2026-12-29): the diagram, a row for each circle, and the skills whose radius is not known.
// It shows the radii the calculation worked out (tob::areaMap) and works out none itself.
class AreaPage : public QScrollArea {
    Q_OBJECT

public:
    explicit AreaPage(QWidget* parent = nullptr);
    // anySkill: the build has a main skill that could be worked out.
    void setMap(const tob::AreaMap& map, bool anySkill);

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    void restyle();
    void fillRows();

    tob::AreaMap map_;
    AreaDiagram* diagram_ = nullptr;
    QLabel* message_ = nullptr;   // in the diagram's place when there is nothing to draw
    QLabel* hint_ = nullptr;
    QWidget* rows_ = nullptr;
    QVBoxLayout* rowsLayout_ = nullptr;
    QLabel* unknown_ = nullptr;
};

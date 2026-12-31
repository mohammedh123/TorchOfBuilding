#pragma once

#include <QString>
#include <QWidget>

#include <nlohmann/json_fwd.hpp>

class QLabel;
class QSlider;
class QSpinBox;
struct CraftData;

// A whole number on a slider with its exact value in a box beside it, to type in (owner, 2026-12-30: an item's Energy was only a
// number box). A click on the groove goes straight there, the arrow keys step by 1 and Page Up / Down by a tenth; the mouse
// wheel turns it only once it was clicked, so scrolling a page past it changes nothing.
class ValueSlider : public QWidget {
    Q_OBJECT

public:
    explicit ValueSlider(QWidget* parent = nullptr);
    void setRange(int low, int high);
    void setSuffix(const QString& suffix);
    void setSigned(bool on);   // "+49"
    void setValue(int value);   // says nothing: for showing what is saved
    int value() const;
    int maximum() const;
    QSlider* slider() const { return slider_; }
    QSpinBox* box() const;

signals:
    void changed(int value);   // by the user, also while the slider is dragged
    void settled(int value);   // the same, a drag only once it is let go: one edit

private:
    void take(int value, bool held);
    class SignedBox;
    QSlider* slider_;
    SignedBox* box_;
    int told_ = 0;   // the value settled last
};

// Which gear has Energy and how much (owner): weapons, shields, helmets, chests, gloves and boots; 122 at most on a chest or a
// two-handed weapon, 61 on the rest. Rings, necklaces and belts have none.
namespace gearenergy {

bool twoHanded(const CraftData& data, const nlohmann::json& item);
bool holds(const nlohmann::json& item);
int most(const CraftData& data, const nlohmann::json& item);

}  // namespace gearenergy

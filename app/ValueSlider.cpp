#include "ValueSlider.h"

#include "CraftDialog.h"

#include <QHBoxLayout>
#include <QMouseEvent>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QStyle>
#include <QStyleOptionSlider>
#include <QWheelEvent>

#include <algorithm>
#include <string>

namespace {

// Qt's own moves a page towards a click on the groove; this one goes to it and is dragged on from there.
class JumpSlider : public QSlider {
public:
    JumpSlider() : QSlider(Qt::Horizontal) { setFocusPolicy(Qt::StrongFocus); }

protected:
    void mousePressEvent(QMouseEvent* e) override {
        QStyleOptionSlider o;
        initStyleOption(&o);
        const QRect handle = style()->subControlRect(QStyle::CC_Slider, &o, QStyle::SC_SliderHandle, this);
        if (e->button() == Qt::LeftButton && !handle.contains(e->position().toPoint())) {
            const QRect groove = style()->subControlRect(QStyle::CC_Slider, &o, QStyle::SC_SliderGroove, this);
            const int span = groove.width() - handle.width();
            const int at = static_cast<int>(e->position().x()) - groove.left() - handle.width() / 2;
            setSliderDown(true);   // before it moves: this is the start of a drag
            setSliderPosition(QStyle::sliderValueFromPosition(minimum(), maximum(), at, span));
        }
        QSlider::mousePressEvent(e);   // on the handle now
    }
    void wheelEvent(QWheelEvent* e) override {
        if (hasFocus()) QSlider::wheelEvent(e);
        else e->ignore();
    }
};

}  // namespace

class ValueSlider::SignedBox : public QSpinBox {
public:
    bool plus = false;

protected:
    QString textFromValue(int v) const override { return (plus && v >= 0 ? "+" : "") + QSpinBox::textFromValue(v); }
    void wheelEvent(QWheelEvent* e) override {
        if (hasFocus()) QSpinBox::wheelEvent(e);
        else e->ignore();
    }
};

ValueSlider::ValueSlider(QWidget* parent) : QWidget(parent) {
    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(10);
    slider_ = new JumpSlider;
    slider_->setMinimumWidth(90);
    box_ = new SignedBox;
    box_->setFocusPolicy(Qt::StrongFocus);
    box_->setAlignment(Qt::AlignRight);
    box_->setKeyboardTracking(false);   // "61" is one edit, not 6 and then 61
    row->addWidget(slider_, 1);
    row->addWidget(box_);
    setFocusProxy(slider_);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    connect(slider_, &QSlider::valueChanged, this, [this](int v) {
        const QSignalBlocker quiet(box_);
        box_->setValue(v);
        take(v, slider_->isSliderDown());
    });
    connect(slider_, &QSlider::sliderReleased, this, [this] {
        if (told_ != value()) emit settled(told_ = value());
    });
    connect(box_, &QSpinBox::valueChanged, this, [this](int v) {
        const QSignalBlocker quiet(slider_);
        slider_->setValue(v);
        take(v, false);
    });
}

void ValueSlider::take(int v, bool held) {
    emit changed(v);
    if (!held && told_ != v) emit settled(told_ = v);
}

void ValueSlider::setRange(int low, int high) {
    const QSignalBlocker a(slider_), b(box_);
    slider_->setRange(low, high);
    slider_->setPageStep(std::max(1, (high - low) / 10));
    box_->setRange(low, high);
    told_ = value();
}

void ValueSlider::setSuffix(const QString& suffix) { box_->setSuffix(suffix); }

void ValueSlider::setSigned(bool on) {
    box_->plus = on;
    box_->setPrefix(QString());   // shows it again
}

void ValueSlider::setValue(int v) {
    if (slider_->isSliderDown() && v == value()) return;
    const QSignalBlocker a(slider_), b(box_);
    slider_->setValue(v);
    box_->setValue(v);
    told_ = value();
}

QSpinBox* ValueSlider::box() const { return box_; }
int ValueSlider::value() const { return slider_->value(); }
int ValueSlider::maximum() const { return slider_->maximum(); }

namespace gearenergy {

bool twoHanded(const CraftData& data, const nlohmann::json& item) {
    const auto craft = item.value("craft", nlohmann::json::object());
    std::string type = craft.value("type", "");
    std::string base = craft.value("base", "");
    if (craft.value("kind", "") == "legendary") {
        // A legendary's gear type comes from the type pages that list it.
        const std::string name = craft.value("legendary", nlohmann::json::object()).value("name", "");
        if (!data.legendaries.contains(name)) return false;
        const std::string slug = data.legendaries[name].value("slug", "");
        for (auto it = data.gearTypes.begin(); it != data.gearTypes.end(); ++it) {
            const auto& slugs = it->value("legendaries", nlohmann::json::array());
            if (std::find(slugs.begin(), slugs.end(), slug) != slugs.end()) type = it.key();
        }
        base.clear();
    }
    if (!data.gearTypes.contains(type)) return false;
    for (const auto& b : data.gearTypes[type]["bases"])
        if (base.empty() || b.value("name", "") == base)
            return QString::fromStdString(b.value("category", "")).contains("two", Qt::CaseInsensitive);
    return false;
}

namespace {
bool inSlot(const nlohmann::json& item, std::initializer_list<const char*> starts) {
    const QString slot = QString::fromStdString(item.value("slot", "")).toLower();
    return std::any_of(starts.begin(), starts.end(), [&](const char* s) { return slot.startsWith(s); });
}
}  // namespace

bool holds(const nlohmann::json& item) { return inSlot(item, {"main", "off", "weapon", "helm", "chest", "glove", "boot"}); }

int most(const CraftData& data, const nlohmann::json& item) { return inSlot(item, {"chest"}) || twoHanded(data, item) ? 122 : 61; }

}  // namespace gearenergy

// The window check's settings area: the Settings window (owner, 2026-12-24) holds every app setting, its panes and the
// default roll's slider and box work together, and the menus it replaced are gone.
#include "window_check.h"

#include "BuildFiles.h"
#include "CaptureCopies.h"
#include "CraftDialog.h"
#include "DummyPage.h"
#include "Editors.h"
#include "Effects.h"
#include "GameLogWatcher.h"
#include "GearView.h"
#include "MainWindow.h"
#include "Preferences.h"
#include "SettingsDialog.h"
#include "SummaryPage.h"
#include "Theme.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <array>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QSettings>
#include <QSlider>
#include <QSpinBox>
#include <QToolButton>
#include <QPushButton>
#include <QTimer>
#include <QToolTip>

namespace {

using windowcheck::Check;

QByteArray textOf(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly | QIODevice::Text) ? file.readAll() : QByteArray();
}
void pick(QComboBox* box, int value) { box->setCurrentIndex(box->findData(value)); }

// Saving through a temporary file, and the versions Save keeps (BuildFiles.h).
void checkBuildFiles(const Check& check) {
    const QDir dir(prefs::dataFolder());
    const QString path = dir.filePath("saved.json");
    bool ok = buildfiles::write(path, "one\n");
    check(ok && textOf(path) == "one\n" && dir.entryList({"saved*"}, QDir::Files) == QStringList{"saved.json"},
          "a build file is written whole, with no temporary file left");
    for (const char* text : {"two\n", "two\n", "three\n", "four\n"}) {
        ok = ok && buildfiles::backUp(path, text, 2) && buildfiles::write(path, text);
        windowcheck::wait(5);   // backups are named to the millisecond
    }
    const QDir kept(buildfiles::backupsFolderOf(path));
    const QStringList names = kept.entryList({"*.json"}, QDir::Files, QDir::Name);
    check(ok && names.size() == 2 && textOf(kept.filePath(names[0])) == "two\n" && textOf(kept.filePath(names[1])) == "three\n",
          "Save keeps the versions it replaces, the newest 2 of 3 when 2 are kept, none for the same text");
    check(names.size() == 2 && buildfiles::isBackup(kept.filePath(names[0])) && !buildfiles::isBackup(path), "a backup is told from a build");
    // A folder in the file's place: it cannot be replaced.
    dir.mkpath("folder.json/inside");
    QString why;
    check(!buildfiles::write(dir.filePath("folder.json"), "x", &why) && !why.isEmpty(), "a save that fails says so: " + why);
}

// Maximized the first time, then as it was left.
void checkPlace(const Check& check) {
    QSettings().remove("window/geometry");
    QWidget first;
    prefs::placeWindow(first);
    check(first.isMaximized(), "the window opens maximized the first time");
    QWidget left;
    left.setGeometry(40, 60, 500, 400);
    prefs::keepWindow(left);
    QWidget again;
    prefs::placeWindow(again);
    check(!again.isMaximized() && again.geometry() == left.geometry(), "then where and as big as it was left");
    QSettings().remove("window/geometry");
}

// The main window's own picture has `dialog` as it looks now, in its place. Tried for a while: a text cursor blinks, and a
// change is drawn a moment later.
bool capturedAsIs(MainWindow& w, QWidget* dialog) {
    for (int k = 0; k < 15; ++k) {
        windowcheck::wait(40);
        const QRect in = dialog->rect().adjusted(2, 2, -2, -2);
        const QRect at(w.mapFromGlobal(dialog->mapToGlobal(in.topLeft())), in.size());
        if (w.rect().contains(at) && w.grab(at).toImage().convertToFormat(QImage::Format_RGB32) ==
                                         dialog->grab(in).toImage().convertToFormat(QImage::Format_RGB32))
            return true;
    }
    return false;
}

// The app's other windows in OBS's Window Capture (the same streamer: the skill picker and the crafting window were left out).
void checkCaptureWindows(MainWindow& w, SettingsDialog* settings, const Check& check) {
    const QString dir = qEnvironmentVariable("TOB_SETTINGS_SHOT");
    auto* on = settings->findChild<QCheckBox*>("settingCaptureHovers");
    on->setChecked(false);
    settings->show();
    windowcheck::wait(60);
    check(capturecopies::shown().empty(), "off, Settings is not in the window's picture");
    on->setChecked(true);
    check(capturedAsIs(w, settings) && settings->windowOpacity() == 1.0, "switched on, Settings itself is, and is seen as ever");
    settings->close();
    windowcheck::wait(30);
    check(capturecopies::shown().empty(), "and goes as it closes");

    auto* skills = w.findChild<SkillsEditor*>();
    const auto picker = skills->skillPicker("active", 0);
    picker->show();
    check(capturedAsIs(w, picker.get()), QString("the skill picker is in the window's picture (drawing it took %1 ms)").arg(capturecopies::lastMs(), 0, 'f', 1));
    if (!dir.isEmpty()) w.grab().save(QDir(dir).filePath("capture_picker.png"));
    picker->move(picker->pos() + QPoint(30, 20));
    check(capturedAsIs(w, picker.get()), "it moves with the window");
    QWidget* tip = nullptr;
    QToolTip::showText(picker->mapToGlobal(QPoint(60, 60)), "A card in the picker", picker.get());
    windowcheck::wait(60);
    for (QWidget* t : QApplication::topLevelWidgets())
        if (t->inherits("QTipLabel") && t->isVisible()) tip = t;
    check(tip && tip->windowOpacity() < 0.02 && capturecopies::shown().size() == 2 && capturedAsIs(w, picker.get()),
          "a hover card over it is in both");
    QToolTip::hideText();
    windowcheck::wait(400);
    QComboBox box(picker.get());
    for (int i = 0; i < 8; ++i) box.addItem(QString("Choice %1").arg(i));
    box.move(picker->width() - 120, picker->height() - 30);
    box.show();
    box.showPopup();
    windowcheck::wait(80);
    const std::vector<QWidget*> two = capturecopies::shown();
    check(two.size() == 2 && two[0]->parentWidget() == &w && two[1]->parentWidget() == &w, "a dropdown list past its edge is drawn whole");
    box.hidePopup();
    picker->close();
    windowcheck::wait(30);
    check(capturecopies::shown().empty(), "the picker's picture goes with it");

    // The crafting window, opened with the selected item's Edit button.
    auto* gear = w.findChild<GearEditor*>();
    ItemTile* worn = nullptr;
    for (ItemTile* t : gear->findChildren<ItemTile*>())
        if (!worn && t->id() > 0) worn = t;
    bool seen = false;
    QTimer::singleShot(150, &w, [&] {
        auto* craft = qobject_cast<CraftDialog*>(QApplication::activeModalWidget());
        if (!craft) return;
        seen = capturedAsIs(w, craft);
        if (!dir.isEmpty()) w.grab().save(QDir(dir).filePath("capture_craft.png"));
        craft->reject();
    });
    QTimer::singleShot(8000, &w, [] {
        if (QWidget* left = QApplication::activeModalWidget()) left->close();
    });
    if (worn) emit worn->clicked();   // selects it
    if (auto* edit = gear->findChild<QPushButton*>("gearEditItem")) edit->click();
    check(seen, QString("so is the crafting window (drawing it took %1 ms)").arg(capturecopies::lastMs(), 0, 'f', 1));
    windowcheck::wait(30);
    check(capturecopies::shown().empty() && !w.findChild<QWidget*>("captureCopy"), "nothing is left in the window");
}

// A tooltip and a dropdown list, as OBS's Window Capture sees them: the main window's own picture (a streamer's report, 2026-12-30).
void checkCapture(MainWindow& w, SettingsDialog* dialog, const Check& check) {
    auto* on = dialog->findChild<QCheckBox*>("settingCaptureHovers");
    check(on && !on->isChecked(), "drawing hover cards for Window Capture is off at first");
    if (!on) return;
    dialog->close();
    const QPoint at = w.mapToGlobal(QPoint(w.width() / 2, w.height() / 2));
    QWidget* tip = nullptr;
    auto open = [&](const QString& text) {
        QToolTip::showText(at, text, &w);
        windowcheck::wait(60);
        tip = nullptr;
        for (QWidget* t : QApplication::topLevelWidgets())
            if (t->inherits("QTipLabel") && t->isVisible()) tip = t;
    };
    auto same = [&] {   // the middle of the card, inside its rounded corners
        if (!tip) return false;
        const QRect in = tip->rect().adjusted(8, 4, -8, -4);
        return w.grab(QRect(w.mapFromGlobal(tip->mapToGlobal(in.topLeft())), in.size())).toImage().convertToFormat(QImage::Format_RGB32) ==
               tip->grab(in).toImage().convertToFormat(QImage::Format_RGB32);
    };
    open("Hover card one");
    check(tip && !same() && capturecopies::shown().empty(), "off, the window's picture has no hover card");
    QToolTip::hideText();
    windowcheck::wait(400);
    on->setChecked(true);
    open("Hover card two");
    check(same() && capturecopies::shown().size() == 1, "on, the window's picture has the hover card in its place");
    check(tip && tip->windowOpacity() < 0.02, "its own window is not seen");
    check(QApplication::widgetAt(at) != nullptr && !capturecopies::shown().empty() &&
              w.childAt(w.mapFromGlobal(tip->mapToGlobal(tip->rect().center()))) != capturecopies::shown().front(),
          "the mouse goes through it");
    open("Hover card three, a longer one that takes the place of the last");
    check(same(), "another text in the card is drawn again");
    if (tip) tip->move(tip->pos() + QPoint(40, 30));
    windowcheck::wait(30);
    check(same(), "it moves with the card");
    const QRect area(w.mapToGlobal(QPoint(0, 0)), w.size());
    if (tip) tip->move(area.right() - 20, area.bottom() - 5);
    windowcheck::wait(30);
    check(tip && area.contains(tip->geometry()) && same(),
          "a card past the window's edge comes inside");
    QToolTip::hideText();
    windowcheck::wait(400);
    check(capturecopies::shown().empty() && !w.findChild<QWidget*>("captureCopy"), "it goes with the card");
    QComboBox box(&w);
    for (int i = 0; i < 8; ++i) box.addItem(QString("Choice %1").arg(i));
    box.move(w.width() / 2, w.height() / 2);
    box.show();
    box.showPopup();
    windowcheck::wait(60);
    check(capturecopies::shown().size() == 1 && capturecopies::shown().front()->window() == &w && box.view()->window()->windowOpacity() == 1.0,
          "a dropdown's list is drawn too, and stays seen itself");
    if (const QString dir = qEnvironmentVariable("TOB_SETTINGS_SHOT"); !dir.isEmpty()) w.grab().save(QDir(dir).filePath("capture_dropdown.png"));
    box.hidePopup();
    windowcheck::wait(30);
    on->setChecked(false);
    open("Hover card four");
    check(capturecopies::shown().empty() && tip && tip->windowOpacity() == 1.0, "off again, none is drawn and the card is seen as ever");
    QToolTip::hideText();
    windowcheck::wait(400);
    on->setChecked(true);   // for Reset to defaults below
    dialog->show();
}

void checkNewSettings(MainWindow& w, SettingsDialog* dialog, const Check& check) {
    auto* start = dialog->findChild<QComboBox*>("settingStart");
    auto* autosave = dialog->findChild<QComboBox*>("settingAutosave");
    auto* scale = dialog->findChild<QComboBox*>("settingScale");
    auto* backups = dialog->findChild<QSpinBox*>("settingBackups");
    auto* watch = dialog->findChild<QCheckBox*>("settingWatchLog");
    auto* folder = dialog->findChild<QLabel*>("settingBuildsFolder");
    auto* restart = dialog->findChild<QWidget*>("settingRestart");
    auto* mode = dialog->findChild<QComboBox*>("settingDummyMode");
    auto* speed = dialog->findChild<QComboBox*>("settingDummySpeed");
    auto* seconds = dialog->findChild<QSpinBox*>("settingDummySeconds");
    auto* runs = dialog->findChild<QSpinBox*>("settingDummyRuns");
    auto* cap = dialog->findChild<QCheckBox*>("settingDummyCap");
    auto* use = dialog->findChild<QComboBox*>("settingUpgradesUse");
    auto* pact = dialog->findChild<QComboBox*>("settingPactLevel");
    auto* page = w.findChild<DummyPage*>("dummyPage");
    auto* summary = w.findChild<SummaryPage*>();
    const bool all = pact && start && autosave && scale && backups && watch && folder && restart && mode && speed && seconds && runs && cap && use && page && summary;
    check(all, "the start, builds, size, log and Dummy settings are there");
    if (!all) return;
    auto* pageSeconds = page->findChild<QSpinBox*>("dummySeconds");
    auto* pageSpeed = page->findChild<QComboBox*>("dummySpeed");
    auto* pageMode = page->findChild<QComboBox*>("dummyMode");
    auto* pageRuns = page->findChild<QSpinBox*>("dummyRuns");
    auto* pageCap = page->findChild<QCheckBox*>("dummyCap");
    auto usual = [&] {
        return start->currentData() == 0 && autosave->currentData() == 60 && scale->currentData() == 100 && backups->value() == 10 &&
               watch->isChecked() && mode->currentData() == 0 && speed->currentData() == 1 && seconds->value() == 60 && runs->value() == 200 &&
               !cap->isChecked() && use->currentData() == 1 && pact->currentData() == 6 && prefs::pactLevel() == 6 && restart->parentWidget()->isHidden() &&
               pageSeconds->value() == 60 && pageSpeed->currentData() == 1 && pageMode->currentIndex() == 0 && pageRuns->value() == 200 && !pageCap->isChecked();
    };
    check(usual(), "each starts at its default");

    pageRuns->setValue(150);   // the player's own on the tab
    seconds->setValue(90);
    pick(speed, 5);
    pick(mode, 1);
    cap->setChecked(true);
    check(pageSeconds->value() == 90 && pageSpeed->currentData() == 5 && pageMode->currentIndex() == 1 && pageCap->isChecked() && pageRuns->value() == 150,
          "Dummy defaults reach the open tab, which keeps what was picked there");
    const DummyPage fresh(true);
    check(fresh.findChild<QSpinBox*>("dummySeconds")->value() == 90 && fresh.findChild<QComboBox*>("dummySpeed")->currentData() == 5 &&
              fresh.findChild<QSpinBox*>("dummyRuns")->value() == 200,
          "a new Dummy page starts with them");

    pick(start, 1);
    pick(autosave, 300);
    backups->setValue(3);
    pick(scale, 125);
    pick(use, 0);
    pick(pact, 3);
    check(prefs::pactLevel() == 3, "a new Pactspirit's level is remembered");
    check(!prefs::lightUpgrades(), "Find upgrades can take more of the processor");
    bool fits = true;   // on small and big processors alike
    for (const auto& [has, light, normal] : {std::array{2, 1, 2}, {4, 1, 3}, {8, 2, 6}, {12, 3, 9}, {16, 4, 12}, {32, 8, 16}, {64, 8, 16}})
        fits = fits && prefs::upgradeThreads(has, true) == light && prefs::upgradeThreads(has, false) == normal;
    check(fits, "its threads follow what the processor has");
    check(prefs::reopenLast() && prefs::autosaveSeconds() == 300 && prefs::backups() == 3 && prefs::scale() == 125, "each is remembered");
    check(!restart->parentWidget()->isHidden(), "a new size offers a restart");
    watch->setChecked(false);
    check(!prefs::watchGameLog(), "the game log watch can be turned off");

    const QString usualFolder = folder->text();
    const QString own = QDir(prefs::dataFolder()).filePath("mine");
    QDir().mkpath(own);
    prefs::setBuildsFolder(own);
    dialog->refresh();
    check(folder->text() == buildfiles::shown(own) && !folder->text().contains(QDir::home().dirName(), Qt::CaseInsensitive),
          "the builds folder is the one chosen, without the Windows user's name: " + folder->text());
    prefs::setBuildsFolder(own + "/gone");
    dialog->refresh();
    check(folder->text().startsWith("Not found") && folder->text().endsWith(usualFolder), "one that is gone falls back on the usual, and says so");

    // Everything back, the answers kept.
    QSettings().setValue("gameLogDir", "C:/somewhere");
    QSettings().setValue("feedback/shareBuilds", "no");
    QSettings().setValue("update/skip", "9.9.9");
    defaultroll::setPercent(40);
    summary->setSectionHidden("Gear", true);
    summary->setSectionCollapsed("Hero", true);
    if (auto* light = dialog->findChild<QAbstractButton*>("theme_light")) light->click();
    if (auto* square = dialog->findChild<QAbstractButton*>("appStyle_square")) square->click();
    if (auto* sparks = dialog->findChild<QAbstractButton*>("settingTalentEffects")) sparks->setChecked(false);
    const bool changed = theme::current().id == "light" && theme::shape() == theme::Shape::Square && !effects::talentPage();
    dialog->resetToDefaults();
    pageRuns->setValue(200);
    check(changed && usual() && folder->text() == usualFolder && theme::current().id == "game" && theme::shape() == theme::Shape::Soft &&
              effects::talentPage() && defaultroll::percent() == 100 && !summary->sectionHidden("Gear") && summary->sectionHidden("Config") &&
              !summary->sectionCollapsed("Hero") && !QSettings().contains("update/skip"),
          "Reset to defaults puts every setting back");
    check(!prefs::captureHovers() && !dialog->findChild<QCheckBox*>("settingCaptureHovers")->isChecked(), "and Window Capture's hover cards off");
    check(QSettings().value("gameLogDir").toString() == "C:/somewhere" && QSettings().value("feedback/shareBuilds").toString() == "no",
          "but keeps the game folder and the Privacy choice");
    QSettings().remove("gameLogDir");
    QSettings().remove("feedback/shareBuilds");
}

// Off, a search the game adds to its log is not read, then or after turning it on again.
void checkWatch(const Check& check) {
    QFile source("tests/gamelog/price_checks.log");
    const bool found = source.open(QIODevice::ReadOnly);
    const QByteArray searches = source.readAll();
    const QString path = QDir(prefs::dataFolder()).filePath("watched.log");
    auto add = [&](const QByteArray& text) {
        QFile log(path);
        if (log.open(QIODevice::WriteOnly | QIODevice::Append)) log.write(text);
    };
    add("start\n");
    int seen = 0;
    GameLogWatcher watcher([path] { return path; }, false);
    QObject::connect(&watcher, &GameLogWatcher::priceChecked, &watcher, [&] { ++seen; });
    add(searches);
    watcher.poll();
    watcher.setWatching(true);
    watcher.poll();
    const int whileOff = seen;
    add(searches);
    watcher.poll();
    check(found && whileOff == 0 && seen > 0, QString("the game log is read only while watched (%1 price checks)").arg(seen));
}

}  // namespace

void windowcheck::settings(Run& run) {
    MainWindow& w = run.w;
    const Check& check = run.check;
    auto* open = w.findChild<QAction*>("openSettings");
    check(open, "the toolbar has Settings");
    if (!open) return;
    open->trigger();
    QApplication::processEvents();
    auto* dialog = w.findChild<SettingsDialog*>("settingsDialog");
    check(dialog && dialog->isVisible(), "it opens the Settings window");
    if (!dialog) return;
    auto* panes = dialog->findChild<QListWidget*>("settingsPanes");
    QStringList names;
    for (int i = 0; panes && i < panes->count(); ++i) names << panes->item(i)->text();
    check(names.mid(0, 6) == QStringList({"General", "Builds", "Crafting", "Theme", "Dummy", "Performance"}), "with its panes on the left: " + names.join(", "));
    QStringList missing;
    for (const char* name : {"settingAutoDps", "settingTalentEffects", "settingSlateAnimations", "settingCheckUpdates", "settingLinkScheme",
                             "theme_game", "appStyle_soft"})
        if (!dialog->findChild<QAbstractButton*>(name)) missing << name;
    check(missing.isEmpty(), "every setting of the old menus is there " + missing.join(", "));
    bool menus = false;
    for (const QToolButton* b : w.findChildren<QToolButton*>())
        menus = menus || (b->menu() && (b->text() == "View" || b->text() == "Settings"));
    check(!menus, "the View and Settings menus are gone");

    auto* slider = dialog->findChild<QSlider*>("defaultRollSlider");
    auto* box = dialog->findChild<QSpinBox*>("defaultRollBox");
    check(slider && box && slider->value() == 100 && box->value() == 100 && defaultroll::percent() == 100, "the default roll starts at 100%");
    if (!slider || !box) return;
    box->setValue(70);
    check(slider->value() == 70 && defaultroll::percent() == 70 && QSettings().value("defaultRoll").toInt() == 70,
          "typing a default roll moves the slider and is remembered");
    slider->setValue(85);
    check(box->value() == 85 && defaultroll::percent() == 85, "the slider moves the box");
    slider->setValue(100);
    checkCapture(w, dialog, check);
    checkCaptureWindows(w, dialog, check);
    dialog->show();
    checkNewSettings(w, dialog, check);
    checkBuildFiles(check);
    checkPlace(check);
    checkWatch(check);

    // Dev: TOB_SETTINGS_SHOT=<folder> saves each pane.
    if (const QString dir = qEnvironmentVariable("TOB_SETTINGS_SHOT"); !dir.isEmpty())
        for (const QString& name : names) {
            dialog->showPane(name);
            QApplication::processEvents();
            dialog->grab().save(QDir(dir).filePath("settings_" + name + ".png"));
        }
    dialog->close();
    open->trigger();
    check(w.findChildren<SettingsDialog*>().size() == 1 && dialog->isVisible(), "it opens again as the same window");
    dialog->close();
}

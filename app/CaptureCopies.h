#pragma once
// Hover cards, tooltips and dropdown lists are small windows of their own over the app's, so OBS's Window Capture, which
// records one window, leaves them out (a streamer's report, 2026-12-30). With the setting on, a picture of each open one is
// drawn inside the app's window, right where it is. A hover card or tooltip then shows only there (owner): its own window is
// kept but see-through, so Ctrl still holds a card and the mouse reaches its keywords, and is moved to lie inside the app's.
// One with no room there stays as ever, over its picture, and so do dropdown lists and menus.
// The app's other windows (the crafting and picker windows, Settings) are drawn too, title bar and all, at the same place behind
// themselves (the same streamer, later that day): they stay seen and used as ever. A part past the main window's edge is cut.
// The mouse goes through the pictures.
#include <vector>

class QWidget;

namespace capturecopies {

void apply();   // follows prefs::captureHovers(); once at the start and after each change of it

// The pictures shown now, and how long the last one took to make in ms; for the checks.
std::vector<QWidget*> shown();
double lastMs();

}  // namespace capturecopies

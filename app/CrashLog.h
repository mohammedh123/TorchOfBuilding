#pragma once

#include <QString>

// The crash record (owner, 2026-12-30, after a report that said only "just crash"): when the app crashes it writes what
// failed and the calls that led there to crash.txt in its data folder, and the crash report the next start offers can
// carry it. Addresses only, as "TorchOfBuilding.exe+0x1a2b3c": no path, no memory, nothing of the build.
// tools/crash_where.py turns them into function names with the release's map file.
namespace crashlog {

void install();   // once, at the start of main(), when the app has its name (the data folder comes from it)
QString take();   // the last run's record, removed; "" when it left none (it was ended from outside, say)

// Dev: TOB_CRASH=access|throw|thread|overflow|abort crashes so (the window check's "crash" run).
void crashIfAsked();

} // namespace crashlog

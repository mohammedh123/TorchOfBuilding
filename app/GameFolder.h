#pragma once

#include <QString>

// Where the game's log is: UE_game.log in the folder set in Settings (the game's install folder, or its Logs folder).
// Steam on Linux runs the Windows game through Proton and keeps the same install folder, so the log is at the same place in
// it; only the letters' case may differ there, which Linux tells apart.
namespace gamefolder {

QString logIn(const QString& folder);   // the log's path, or "" when that folder has none
QString usual();                        // where Steam puts the game: what the folder dialog starts on

} // namespace gamefolder

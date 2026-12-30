#include "GameFolder.h"

#include <QDir>
#include <QFileInfo>
#include <QStringList>

namespace gamefolder {

namespace {

// `path` under `folder`, each part in whatever case it has on the disk.
QString findIn(const QString& folder, const QString& path) {
    const QString as = QDir(folder).filePath(path);
    if (QFileInfo::exists(as)) return as;
#ifdef Q_OS_WIN
    return {};
#else
    QString at = folder;
    for (const QString& part : path.split('/')) {
        QString found;
        for (const QString& name : QDir(at).entryList(QDir::Files | QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot))
            if (name.compare(part, Qt::CaseInsensitive) == 0) found = name;
        if (found.isEmpty()) return {};
        at = QDir(at).filePath(found);
    }
    return at;
#endif
}

} // namespace

QString logIn(const QString& folder) {
    if (folder.isEmpty()) return {};
    for (const char* path : {"UE_game.log", "UE_game/TorchLight/Saved/Logs/UE_game.log"})
        if (const QString found = findIn(folder, path); !found.isEmpty()) return found;
    return {};
}

QString usual() {
#ifdef Q_OS_WIN
    return "C:/Program Files (x86)/Steam/steamapps/common/Torchlight Infinite";
#else
    // Steam's own folder, its older link, and the Flatpak's: hidden folders, so the dialog is opened on the first there is.
    const QStringList steam = {".local/share/Steam", ".steam/steam", ".var/app/com.valvesoftware.Steam/.local/share/Steam"};
    for (const char* inside : {"steamapps/common/Torchlight Infinite", "steamapps/common"})
        for (const QString& s : steam)
            if (const QString dir = QDir::home().filePath(s + "/" + inside); QFileInfo(dir).isDir()) return dir;
    return QDir::homePath();
#endif
}

} // namespace gamefolder

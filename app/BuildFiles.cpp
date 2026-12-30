#include "BuildFiles.h"

#include "Preferences.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>

namespace buildfiles {

bool write(const QString& path, const QByteArray& text, QString* error) {
    QSaveFile out(path);
    const bool ok = out.open(QIODevice::WriteOnly | QIODevice::Text) && out.write(text) == text.size() && out.commit();
    if (!ok && error) *error = out.errorString();
    return ok;
}

QString backupsFolder() { return QDir(prefs::dataFolder()).filePath("backups"); }

QString backupsFolderOf(const QString& path) {
    // Two builds of one name in different folders are kept apart by a few digits of the whole path's hash.
    const QFileInfo file(path);
    const QByteArray hash = QCryptographicHash::hash(file.absoluteFilePath().toLower().toUtf8(), QCryptographicHash::Sha1).toHex().left(6);
    return QDir(backupsFolder()).filePath(file.completeBaseName() + " (" + QString::fromLatin1(hash) + ")");
}

bool isBackup(const QString& path) {
    return QFileInfo(path).absoluteFilePath().startsWith(QDir(backupsFolder()).absolutePath() + "/", Qt::CaseInsensitive);
}

bool backUp(const QString& path, const QByteArray& text, int keep) {
    if (keep <= 0) return true;
    QFile old(path);
    if (!old.exists()) return true;
    if (!old.open(QIODevice::ReadOnly | QIODevice::Text)) return false;
    if (old.readAll() == text) return true;
    old.close();
    const QDir folder(backupsFolderOf(path));
    if (!folder.mkpath(".")) return false;
    // Named by when that version was replaced, so the names sort by age; milliseconds keep two quick saves apart.
    const QString name = QDateTime::currentDateTime().toString("yyyy-MM-dd HH-mm-ss-zzz") + ".json";
    if (!QFile::copy(path, folder.filePath(name))) return false;
    QStringList kept = folder.entryList({"*.json"}, QDir::Files, QDir::Name);
    while (kept.size() > keep) QFile::remove(folder.filePath(kept.takeFirst()));
    return true;
}

void moveBackups(const QString& from, const QString& to) {
    auto move = [](const QString& before, const QString& after) {
        const QDir old(backupsFolderOf(before));
        const QString now = backupsFolderOf(after);
        if (!old.exists() || QDir(now) == old) return;
        if (!QFileInfo::exists(now)) {
            QDir().rename(old.path(), now);
            return;
        }
        // An earlier build of that name left its own there: they share the folder, each version under its own time.
        for (const QString& name : old.entryList({"*.json"}, QDir::Files)) QFile::rename(old.filePath(name), QDir(now).filePath(name));
        QDir().rmdir(old.path());   // only when nothing is left in it
    };
    if (!QFileInfo(to).isDir()) {
        move(from, to);
        return;
    }
    const QDir folder(to);
    for (QDirIterator it(to, {"*.json"}, QDir::Files, QDirIterator::Subdirectories); it.hasNext();) {
        const QString file = it.next();
        move(QDir(from).filePath(folder.relativeFilePath(file)), file);
    }
}

bool isIn(const QString& path, const QString& folder) {
    const QString p = QDir::cleanPath(QFileInfo(path).absoluteFilePath()), f = QDir::cleanPath(QFileInfo(folder).absoluteFilePath());
    return p.compare(f, Qt::CaseInsensitive) == 0 || p.startsWith(f.endsWith('/') ? f : f + "/", Qt::CaseInsensitive);
}

QString shown(const QString& path) {
    const QString full = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    const QString documents = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (!documents.isEmpty() && isIn(full, documents)) {
        const QString inside = QDir(documents).relativeFilePath(full);
        const QString name = QCoreApplication::translate("BuildBrowser", "Documents");
        return QDir::toNativeSeparators(inside == "." ? name : name + "/" + inside);
    }
    const QString user = QDir::home().dirName();
    const bool personal = isIn(full, QDir::homePath()) || full.startsWith("//") ||
                          (!user.isEmpty() && full.split('/').contains(user, Qt::CaseInsensitive));
    return personal ? QString("...") + QDir::separator() + QFileInfo(full).fileName() : QDir::toNativeSeparators(full);
}

}  // namespace buildfiles

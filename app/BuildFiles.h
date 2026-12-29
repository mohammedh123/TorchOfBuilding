#pragma once
// Writing build files so that a crash or a full disk part-way loses nothing (2026-12-24), and the backups Save keeps.
#include <QByteArray>
#include <QString>

namespace buildfiles {

// Writes `text` to `path` through a temporary file beside it that takes its place only once it is written whole: until
// then the old file stays as it was. False on failure, `error` says why.
bool write(const QString& path, const QByteArray& text, QString* error = nullptr);

// The folder of every build's backups; each build file has a folder of its own there, named after it.
QString backupsFolder();
QString backupsFolderOf(const QString& path);
bool isBackup(const QString& path);

// Before Save replaces `path` with `text`: keeps the file as it is now, and drops the oldest past `keep` versions.
// Nothing to do (true) for a new file, the same text, or keep = 0. False when the copy could not be made.
bool backUp(const QString& path, const QByteArray& text, int keep);

// The backups follow a build file, or a folder with all its builds, that was renamed or moved from `from` to `to`.
void moveBackups(const QString& from, const QString& to);

// Is `path` the folder or something in it?
bool isIn(const QString& path, const QString& folder);

// A path as the app shows it (owner, 2026-12-29: streamers showed their name with their Windows user folder): from
// Documents on; anywhere else that names the Windows user, or on another PC, only its last part; other paths whole.
QString shown(const QString& path);

}  // namespace buildfiles

#include "LinkHandler.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QLocalServer>
#include <QLocalSocket>
#include <QProcess>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>

namespace linkhandler {

namespace {

// A link handed over by a later start is at most a share code's 256K characters plus the scheme.
constexpr qint64 kMaxLink = 300 * 1024;

bool devRun() { return !qEnvironmentVariableIsEmpty("TOB_SETTINGS_DIR"); }

// One server per user (and per dev settings folder, so a window check never talks to the user's own open window).
QString serverName() {
    const QString who = devRun() ? qEnvironmentVariable("TOB_SETTINGS_DIR") : QDir::homePath();
    return "TorchOfBuilding-links-" +
           QString::fromLatin1(QCryptographicHash::hash(who.toUtf8(), QCryptographicHash::Sha1).toHex().left(12));
}

} // namespace

std::optional<Target> parse(const QString& link) {
    const QUrl url(link.trimmed());
    if (!url.isValid() || url.scheme().compare(kScheme, Qt::CaseInsensitive) != 0 ||
        url.host().compare("import", Qt::CaseInsensitive) != 0)
        return std::nullopt;
    QString what = url.path(QUrl::FullyDecoded);
    while (what.startsWith('/')) what.remove(0, 1);
    while (what.endsWith('/')) what.chop(1);
    if (what.startsWith("TOB1:")) return Target{{}, what};
    static const QRegularExpression id("^[A-Za-z0-9]{8}$");
    if (id.match(what).hasMatch()) return Target{what, {}};
    return std::nullopt;
}

QString startLink() {
    const QStringList args = QCoreApplication::arguments();
    for (int i = 1; i < args.size(); ++i)
        if (args[i].startsWith(QString(kScheme) + ":", Qt::CaseInsensitive)) return args[i];
    return {};
}

bool forward(const QString& link) {
    QLocalSocket socket;
    socket.connectToServer(serverName());
    if (!socket.waitForConnected(1500)) return false;
    socket.write(link.toUtf8() + '\n');
    // flush() may have sent it all already, and then waitForBytesWritten has nothing to wait for and says false: the link
    // opened in the window and this start opened one of its own as well (2026-12-22).
    while (socket.bytesToWrite() > 0 && socket.waitForBytesWritten(3000)) {}
    const bool sent = socket.bytesToWrite() == 0 && socket.error() == QLocalSocket::UnknownSocketError;   // no error
    socket.disconnectFromServer();
    return sent;
}

void useDevSettings() {
    if (const QString dir = qEnvironmentVariable("TOB_SETTINGS_DIR"); !dir.isEmpty()) {
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir);
    }
}

bool beforeWindow() {
    const QString link = startLink();
    return !link.isEmpty() && forward(link);
}

void listen(QObject* owner, std::function<void(const QString& link)> open) {
    auto* server = new QLocalServer(owner);
    server->setSocketOptions(QLocalServer::UserAccessOption);   // this Windows user only
    if (!server->listen(serverName())) {
        QLocalServer::removeServer(serverName());   // a crashed run's leftover
        server->listen(serverName());
    }
    QObject::connect(server, &QLocalServer::newConnection, server, [server, open] {
        while (QLocalSocket* socket = server->nextPendingConnection()) {
            QObject::connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
            QObject::connect(socket, &QLocalSocket::readyRead, socket, [server, socket, open] {
                if (socket->bytesAvailable() > kMaxLink) return socket->abort();
                if (!socket->canReadLine()) return;
                // Not from in here: opening may ask about unsaved changes, and the other start hangs up meanwhile, which
                // deletes the socket under its own signal (a crash on Linux, 2026-12-30).
                const QString link = QString::fromUtf8(socket->readLine()).trimmed();
                QMetaObject::invokeMethod(server, [open, link] { open(link); }, Qt::QueuedConnection);
            });
        }
    });
}

QString openCommand(const QString& exe) { return "\"" + QDir::toNativeSeparators(exe) + "\" \"%1\""; }

QString program() {
    const QString image = qEnvironmentVariable("APPIMAGE");   // the exe inside one is gone once it closes
    return image.isEmpty() ? QCoreApplication::applicationFilePath() : image;
}

QString desktopEntry(const QString& exe) {
    // Quoted as the desktop entry specification asks: the Exec rule first, then the rule for every value.
    QString quoted;
    for (const QChar c : exe) {
        if (QString("\"`$\\").contains(c)) quoted += '\\';
        quoted += c == '%' ? QString("%%") : QString(c);
    }
    quoted.replace("\\", "\\\\");
    return "[Desktop Entry]\nType=Application\nName=TorchOfBuilding\nExec=\"" + quoted + "\" %u\nNoDisplay=true\nTerminal=false\nMimeType=x-scheme-handler/" +
           kScheme + ";\n";
}

#ifdef Q_OS_LINUX
namespace {

QString desktopFile() {
    return QDir(QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation)).filePath(QString(kScheme) + ".desktop");
}

void writeDesktopEntry() {
    const QByteArray entry = desktopEntry(program()).toUtf8();
    QFile file(desktopFile());
    if (file.open(QIODevice::ReadOnly) && file.readAll() == entry) return;   // already this copy
    file.close();
    QDir().mkpath(QFileInfo(file).absolutePath());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) return;
    file.write(entry);
    file.close();
    QProcess::startDetached("xdg-mime", {"default", QFileInfo(file).fileName(), QString("x-scheme-handler/") + kScheme});
}

} // namespace
#endif

bool registrationWanted() { return QSettings().value("links/registerScheme", true).toBool(); }

void setRegistrationWanted(bool on) {
    QSettings().setValue("links/registerScheme", on);
#ifdef Q_OS_WIN
    if (devRun()) return;
    if (on) return registerScheme();
    QSettings("HKEY_CURRENT_USER\\Software\\Classes", QSettings::NativeFormat).remove(kScheme);
#elif defined(Q_OS_LINUX)
    if (devRun()) return;
    if (on) return registerScheme();
    QFile::remove(desktopFile());
#endif
}

void registerScheme() {
#ifdef Q_OS_WIN
    if (devRun() || !registrationWanted()) return;
    const QString exe = QCoreApplication::applicationFilePath();
    QSettings key(QString("HKEY_CURRENT_USER\\Software\\Classes\\") + kScheme, QSettings::NativeFormat);
    if (key.value("shell/open/command/Default").toString() == openCommand(exe)) return;   // already this exe
    key.setValue("Default", "URL:TorchOfBuilding");
    key.setValue("URL Protocol", "");
    key.setValue("DefaultIcon/Default", "\"" + QDir::toNativeSeparators(exe) + "\",0");
    key.setValue("shell/open/command/Default", openCommand(exe));
#elif defined(Q_OS_LINUX)
    if (!devRun() && registrationWanted()) writeDesktopEntry();
#endif
}

} // namespace linkhandler

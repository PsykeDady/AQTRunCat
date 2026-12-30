#include "gnomeextension.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QProcess>
#include <QStandardPaths>

namespace {

const QString shellService = QStringLiteral("org.gnome.Shell");
const QString shellPath = QStringLiteral("/org/gnome/Shell");
const QString extensionsInterface = QStringLiteral("org.gnome.Shell.Extensions");
constexpr int gsettingsTimeoutMs = 3000;

QString extensionId()
{
    return QString::fromLatin1(GnomeExtension::uuid);
}

QDBusMessage extensionsCall(const QString &method)
{
    QDBusMessage call = QDBusMessage::createMethodCall(shellService, shellPath, extensionsInterface, method);
    call << extensionId();
    call.setAutoStartService(false);
    return call;
}

// gsettings of the session's GNOME: no GLib dependency for two short lists.
bool gsettings(const QStringList &arguments, QString *output = nullptr)
{
    QProcess process;
    process.start(QStringLiteral("gsettings"), arguments, QIODevice::ReadOnly);
    if (!process.waitForFinished(gsettingsTimeoutMs)) {
        process.kill();
        process.waitForFinished(gsettingsTimeoutMs);
        return false;
    }
    if (output)
        *output = QString::fromUtf8(process.readAllStandardOutput()).trimmed();
    return process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
}

bool readList(const QString &key, QString *list)
{
    return gsettings({QStringLiteral("get"), shellService.toLower(), key}, list);
}

bool containsUuid(const QString &list)
{
    return list.contains(u'\'' + extensionId() + u'\'');
}

bool writeList(const QString &key, bool present)
{
    QString list;
    if (!readList(key, &list))
        return false;
    if (containsUuid(list) == present)
        return true;
    return gsettings({QStringLiteral("set"), shellService.toLower(), key, GnomeExtension::withUuid(list, present)});
}

} // namespace

GnomeExtension::GnomeExtension(QObject *parent)
    : QObject(parent)
{
    if (!isGnome(qEnvironmentVariable("XDG_CURRENT_DESKTOP")))
        return;
    QDBusConnection::sessionBus().connect(shellService, shellPath, extensionsInterface,
                                          QStringLiteral("ExtensionStateChanged"), this,
                                          SLOT(shellStateChanged(QString)));
}

bool GnomeExtension::isGnome(const QString &currentDesktop)
{
    return currentDesktop.split(u':').contains(QLatin1String("GNOME"), Qt::CaseInsensitive);
}

QString GnomeExtension::withUuid(const QString &list, bool present)
{
    const QString item = u'\'' + extensionId() + u'\'';
    QString result = list.trimmed();
    if (result.isEmpty() || result == QLatin1String("@as []"))
        result = QStringLiteral("[]");
    if (present) {
        if (!result.contains(item))
            result.insert(result.size() - 1, result == QLatin1String("[]") ? item : QStringLiteral(", ") + item);
        return result;
    }
    // First, middle, last or only item.
    result.remove(item + QLatin1String(", "));
    result.remove(QLatin1String(", ") + item);
    result.remove(item);
    return result;
}

void GnomeExtension::shellStateChanged(const QString &extension)
{
    if (extension == extensionId())
        refresh();
}

void GnomeExtension::refresh()
{
    if (!isGnome(qEnvironmentVariable("XDG_CURRENT_DESKTOP"))) {
        update(State::Unavailable, false);
        return;
    }
    auto *call = new QDBusPendingCallWatcher(
        QDBusConnection::sessionBus().asyncCall(extensionsCall(QStringLiteral("GetExtensionInfo"))), this);
    connect(call, &QDBusPendingCallWatcher::finished, this, &GnomeExtension::applyShellAnswer);
}

void GnomeExtension::applyShellAnswer(QDBusPendingCallWatcher *call)
{
    call->deleteLater();
    const QDBusPendingReply<QVariantMap> reply = *call;
    if (reply.isError()) { // GNOME in the environment, but no Shell to ask
        update(State::Unavailable, false);
        return;
    }
    QString allowed;
    m_allowed = !gsettings({QStringLiteral("get"), shellService.toLower(), QStringLiteral("disable-user-extensions")}, &allowed)
        || allowed != QLatin1String("true");
    const QVariantMap info = reply.value();
    // ExtensionState of GNOME Shell; numbers are doubles on the bus.
    const int shellState = info.value(QStringLiteral("state")).toInt();
    if (info.isEmpty() || shellState == 99 /* uninstalled */) {
        const QString metadata = QStringLiteral("gnome-shell/extensions/%1/metadata.json").arg(extensionId());
        if (QStandardPaths::locate(QStandardPaths::GenericDataLocation, metadata).isEmpty()) {
            update(State::Unavailable, false);
            return;
        }
        QString on;
        QString off;
        readList(QStringLiteral("enabled-extensions"), &on);
        readList(QStringLiteral("disabled-extensions"), &off);
        update(State::LoginNeeded, containsUuid(on) && !containsUuid(off));
        return;
    }
    const bool enabled = info.value(QStringLiteral("enabled")).toBool();
    if (shellState == 4) // out of date
        update(State::Unsupported, enabled);
    else if (shellState == 3)
        update(State::Failed, enabled, info.value(QStringLiteral("error")).toString());
    else
        update(enabled ? State::On : State::Off, enabled);
}

void GnomeExtension::update(State state, bool enabled, const QString &error)
{
    m_state = state;
    m_enabled = enabled;
    m_error = error;
    emit changed();
}

void GnomeExtension::setEnabled(bool enabled)
{
    if (m_state == State::Unavailable)
        return;
    if (m_state == State::LoginNeeded) {
        if (!storeForNextLogin(enabled))
            emit failed(tr("GNOME's settings could not be changed (gsettings)."));
        refresh();
        return;
    }
    auto *call = new QDBusPendingCallWatcher(
        QDBusConnection::sessionBus().asyncCall(extensionsCall(
            enabled ? QStringLiteral("EnableExtension") : QStringLiteral("DisableExtension"))), this);
    connect(call, &QDBusPendingCallWatcher::finished, this, [this, call] {
        call->deleteLater();
        const QDBusPendingReply<bool> reply = *call;
        if (reply.isError())
            emit failed(reply.error().message());
        else if (!reply.value())
            emit failed(tr("GNOME Shell refused the change."));
        refresh();
    });
}

// EnableExtension refuses an extension the Shell does not know yet; these are
// the settings it would write, and it reads them at login. An entry in
// "disabled-extensions" would win over the other list.
bool GnomeExtension::storeForNextLogin(bool enabled)
{
    return writeList(QStringLiteral("disabled-extensions"), false)
        && writeList(QStringLiteral("enabled-extensions"), enabled);
}

void GnomeExtension::requestLogout()
{
    QDBusMessage message = QDBusMessage::createMethodCall(
        QStringLiteral("org.gnome.SessionManager"), QStringLiteral("/org/gnome/SessionManager"),
        QStringLiteral("org.gnome.SessionManager"), QStringLiteral("Logout"));
    message << 0u; // 0: with GNOME's confirmation dialog
    // It answers when the dialog is closed; cancelling it is not a failure.
    QDBusConnection::sessionBus().asyncCall(message, -1);
}

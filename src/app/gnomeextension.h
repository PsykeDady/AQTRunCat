#pragma once

#include <QObject>
#include <QStringList>

class QDBusPendingCallWatcher;

// The GNOME Shell extension of AQTRunCat as this user's session sees it: is
// it installed, does the running Shell know it, is it turned on. GNOME looks
// for new extensions only at login: before that the Shell answers "unknown",
// and the choice is written to its settings, which it reads at the next login.
class GnomeExtension : public QObject
{
    Q_OBJECT

public:
    enum class State {
        Unavailable, // not GNOME, or the extension is not installed
        LoginNeeded, // installed, unknown to the running Shell
        Off,
        On,
        Failed,      // turned on, but the Shell could not run it: error()
        Unsupported, // it does not declare this GNOME version
    };
    Q_ENUM(State)

    static constexpr auto uuid = "aqtruncat@psykedady.github.io";

    explicit GnomeExtension(QObject *parent = nullptr);

    State state() const { return m_state; }
    // The user's choice; with LoginNeeded, what the next login will do.
    bool enabled() const { return m_enabled; }
    // GNOME's own switch for all the extensions is on.
    bool extensionsAllowed() const { return m_allowed; }
    QString error() const { return m_error; }

    void refresh();
    void setEnabled(bool enabled);
    // GNOME's own "Log Out" dialog: the user confirms or cancels there.
    void requestLogout();

    // A desktop list such as "ubuntu:GNOME" (XDG_CURRENT_DESKTOP).
    static bool isGnome(const QString &currentDesktop);
    // A GVariant text list of strings, as gsettings prints and accepts it,
    // with or without our uuid; the other items are kept as they are.
    static QString withUuid(const QString &list, bool present);

signals:
    void changed();
    void failed(const QString &message);

private slots:
    void shellStateChanged(const QString &extension);

private:
    void applyShellAnswer(QDBusPendingCallWatcher *call);
    void update(State state, bool enabled, const QString &error = {});
    bool storeForNextLogin(bool enabled);

    State m_state = State::Unavailable;
    bool m_enabled = false;
    bool m_allowed = true;
    QString m_error;
};

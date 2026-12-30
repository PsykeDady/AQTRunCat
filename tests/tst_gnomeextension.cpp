// 3.0.0: enabling the GNOME Shell extension from Settings, against a fake
// org.gnome.Shell on a private session bus and a fake gsettings in PATH. Never
// the user's Shell or settings (see tests/CMakeLists.txt).
#include "app/gnomeextension.h"
#include "app/settingswindow.h"

#include <QDBusConnection>
#include <QDir>
#include <QFile>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using State = GnomeExtension::State;

class FakeShell : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.gnome.Shell.Extensions")

public:
    QVariantMap info; // empty: the Shell does not know the extension

public slots:
    QVariantMap GetExtensionInfo(const QString &) { return info; }
    bool EnableExtension(const QString &uuid) { return turn(uuid, true); }
    bool DisableExtension(const QString &uuid) { return turn(uuid, false); }

signals:
    void ExtensionStateChanged(const QString &uuid, const QVariantMap &state);

private:
    bool turn(const QString &uuid, bool on)
    {
        if (info.isEmpty())
            return false;
        info = {{QStringLiteral("state"), on ? 1.0 : 2.0}, {QStringLiteral("enabled"), on}};
        emit ExtensionStateChanged(uuid, info);
        return true;
    }
};

class TestGnomeExtension : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_home;
    FakeShell m_shell;

    void write(const QString &name, const QByteArray &content, bool executable = false)
    {
        QFile file(m_home.filePath(name));
        QVERIFY(QDir().mkpath(QFileInfo(file).path()));
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        file.write(content);
        if (executable)
            file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    }
    QByteArray stored(const QString &key)
    {
        QFile file(m_home.filePath(QStringLiteral("gsettings/") + key));
        return file.open(QIODevice::ReadOnly) ? file.readAll().trimmed() : QByteArray();
    }
    void install()
    {
        write(QStringLiteral("data/gnome-shell/extensions/%1/metadata.json").arg(QLatin1String(GnomeExtension::uuid)), "{}");
    }

private slots:
    void initTestCase()
    {
        QVERIFY(m_home.isValid());
        write(QStringLiteral("bin/gsettings"),
              "#!/bin/sh\n[ \"$2\" = org.gnome.shell ] || exit 1\nfile=\"$FAKE_GSETTINGS/$3\"\n"
              "case $1 in get) cat \"$file\";; set) printf '%s\\n' \"$4\" > \"$file\";; *) exit 1;; esac\n", true);
        qputenv("PATH", m_home.filePath(QStringLiteral("bin")).toLocal8Bit() + ':' + qgetenv("PATH"));
        qputenv("FAKE_GSETTINGS", m_home.filePath(QStringLiteral("gsettings")).toLocal8Bit());
        qputenv("XDG_DATA_HOME", m_home.filePath(QStringLiteral("data")).toLocal8Bit());
        qputenv("XDG_DATA_DIRS", m_home.filePath(QStringLiteral("none")).toLocal8Bit());
        QDBusConnection bus = QDBusConnection::sessionBus();
        QVERIFY(bus.registerObject(QStringLiteral("/org/gnome/Shell"), &m_shell,
                                   QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals));
        QVERIFY(bus.registerService(QStringLiteral("org.gnome.Shell")));
    }

    void init()
    {
        qputenv("XDG_CURRENT_DESKTOP", "GNOME");
        m_shell.info.clear();
        QDir(m_home.filePath(QStringLiteral("data"))).removeRecursively();
        write(QStringLiteral("gsettings/enabled-extensions"), "['other@example.org']\n");
        write(QStringLiteral("gsettings/disabled-extensions"), "@as []\n");
        write(QStringLiteral("gsettings/disable-user-extensions"), "false\n");
    }

    void desktopNames()
    {
        QVERIFY(GnomeExtension::isGnome(QStringLiteral("GNOME")));
        QVERIFY(GnomeExtension::isGnome(QStringLiteral("ubuntu:GNOME")));
        QVERIFY(!GnomeExtension::isGnome(QStringLiteral("KDE")));
        QVERIFY(!GnomeExtension::isGnome(QString()));
    }

    void lists_data()
    {
        QTest::addColumn<QString>("without");
        QTest::addColumn<QString>("with");
        const QString u = QStringLiteral("'aqtruncat@psykedady.github.io'");
        QTest::newRow("empty") << QStringLiteral("[]") << u'[' + u + u']';
        QTest::newRow("others") << QStringLiteral("['a@b', \"it's@c\"]") << QStringLiteral("['a@b', \"it's@c\", ") + u + u']';
    }
    void lists()
    {
        QFETCH(QString, without);
        QFETCH(QString, with);
        QCOMPARE(GnomeExtension::withUuid(without, true), with);
        QCOMPARE(GnomeExtension::withUuid(with, true), with);
        QCOMPARE(GnomeExtension::withUuid(with, false), without);
        QCOMPARE(GnomeExtension::withUuid(without, false), without);
    }
    void listsSpecialPositions()
    {
        QCOMPARE(GnomeExtension::withUuid(QStringLiteral("@as []"), true), QStringLiteral("['aqtruncat@psykedady.github.io']"));
        QCOMPARE(GnomeExtension::withUuid(QStringLiteral("['aqtruncat@psykedady.github.io', 'a@b']"), false),
                 QStringLiteral("['a@b']"));
        QCOMPARE(GnomeExtension::withUuid(QStringLiteral("['a@b', 'aqtruncat@psykedady.github.io', 'c@d']"), false),
                 QStringLiteral("['a@b', 'c@d']"));
    }

    void hiddenOutsideGnomeOrWhenNotInstalled()
    {
        GnomeExtension extension;
        QSignalSpy changed(&extension, &GnomeExtension::changed);
        extension.refresh();
        QTRY_COMPARE(changed.size(), 1);
        QCOMPARE(extension.state(), State::Unavailable);
        install();
        qputenv("XDG_CURRENT_DESKTOP", "KDE");
        extension.refresh();
        QCOMPARE(changed.size(), 2);
        QCOMPARE(extension.state(), State::Unavailable);
    }

    void enabledBeforeTheFirstLogin()
    {
        install();
        write(QStringLiteral("gsettings/disabled-extensions"), "['aqtruncat@psykedady.github.io']\n");
        GnomeExtension extension;
        extension.refresh();
        QTRY_COMPARE(extension.state(), State::LoginNeeded);
        QVERIFY(!extension.enabled());
        extension.setEnabled(true);
        QTRY_VERIFY(extension.enabled());
        QCOMPARE(extension.state(), State::LoginNeeded);
        QCOMPARE(stored(QStringLiteral("enabled-extensions")), "['other@example.org', 'aqtruncat@psykedady.github.io']");
        QCOMPARE(stored(QStringLiteral("disabled-extensions")), "[]");
        extension.setEnabled(false);
        QTRY_VERIFY(!extension.enabled());
        QCOMPARE(stored(QStringLiteral("enabled-extensions")), "['other@example.org']");
    }

    void settingsSection()
    {
        aqtruncat::AppSettings settings(QStringLiteral("cat"), m_home.filePath(QStringLiteral("settings.ini")));
        GnomeExtension extension;
        SettingsWindow window(&settings, {}, nullptr, nullptr, nullptr, nullptr, &extension);
        auto *box = window.findChild<QGroupBox *>(QStringLiteral("gnomeExtensionBox"));
        auto *notice = window.findChild<QLabel *>(QStringLiteral("gnomeExtensionNotice"));
        auto *toggle = window.findChild<QPushButton *>(QStringLiteral("gnomeExtensionToggle"));
        auto *logout = window.findChild<QPushButton *>(QStringLiteral("gnomeExtensionLogout"));
        QVERIFY(box && notice && toggle && logout);
        window.showAndRaise();
        QVERIFY(!box->isVisible());

        install();
        extension.refresh();
        QTRY_VERIFY(box->isVisible());
        QVERIFY(notice->isVisible());
        QVERIFY(!logout->isVisible());
        toggle->click();
        QTRY_VERIFY(logout->isVisible());
        QVERIFY(notice->text().contains(QStringLiteral("Login needed")));

        // After the login the Shell knows it: no notice, immediate effect.
        m_shell.info = {{QStringLiteral("state"), 1.0}, {QStringLiteral("enabled"), true}};
        extension.refresh();
        QTRY_COMPARE(extension.state(), State::On);
        QVERIFY(!notice->isVisible() && !logout->isVisible());
        QCOMPARE(toggle->text(), QStringLiteral("Disable Extension"));
        toggle->click();
        QTRY_COMPARE(extension.state(), State::Off);
        QTRY_VERIFY(toggle->isEnabled());
        QVERIFY(notice->isVisible());
        toggle->click();
        QTRY_COMPARE(extension.state(), State::On);

        // Changed elsewhere (the Extensions application): the signal is followed.
        m_shell.DisableExtension(QLatin1String(GnomeExtension::uuid));
        QTRY_COMPARE(extension.state(), State::Off);

        m_shell.info = {{QStringLiteral("state"), 3.0}, {QStringLiteral("enabled"), true}, {QStringLiteral("error"), QStringLiteral("boom")}};
        extension.refresh();
        QTRY_VERIFY(notice->text().contains(QStringLiteral("boom")));
        m_shell.info = {{QStringLiteral("state"), 4.0}, {QStringLiteral("enabled"), false}};
        extension.refresh();
        QTRY_COMPARE(extension.state(), State::Unsupported);
        QVERIFY(!toggle->isEnabled());
        m_shell.info = {{QStringLiteral("state"), 6.0}, {QStringLiteral("enabled"), true}};
        write(QStringLiteral("gsettings/disable-user-extensions"), "true\n");
        extension.refresh();
        QTRY_VERIFY(notice->text().contains(QStringLiteral("turned off")));
    }

    // With wide fonts the page must not need horizontal scrolling.
    void narrowWindowShowsWholeWidth()
    {
        const QFont previous = QApplication::font();
        QFont wide = previous;
        wide.setPointSizeF(previous.pointSizeF() * 1.4);
        QApplication::setFont(wide);
        aqtruncat::AppSettings settings(QStringLiteral("cat"), m_home.filePath(QStringLiteral("settings.ini")));
        SettingsWindow window(&settings, {});
        window.showAndRaise();
        window.resize(200, 500);
        auto *scroll = window.findChild<QScrollArea *>(QStringLiteral("settingsScroll"));
        QTRY_VERIFY(window.width() > 420);
        QTRY_COMPARE(scroll->horizontalScrollBar()->maximum(), 0);
        QApplication::setFont(previous);
    }
};

QTEST_MAIN(TestGnomeExtension)
#include "tst_gnomeextension.moc"

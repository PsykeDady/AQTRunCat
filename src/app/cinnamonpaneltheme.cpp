#include "cinnamonpaneltheme.h"

#include <QDBusConnection>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>

#include <algorithm>

namespace {

const QString themeKey = QStringLiteral("/org/cinnamon/theme/name");

QColor parseColour(const QString &value)
{
    static const QRegularExpression rgb(
        QStringLiteral("^rgba?\\(\\s*(\\d+)\\s*,\\s*(\\d+)\\s*,\\s*(\\d+)\\s*(?:,\\s*[\\d.]+\\s*)?\\)$"));
    const auto match = rgb.match(value);
    if (match.hasMatch()) // an invalid QColor when out of range
        return QColor(match.captured(1).toInt(), match.captured(2).toInt(), match.captured(3).toInt());
    // CSS #rgba/#rrggbbaa would be misread by QColor (alpha first): skipped.
    if (value.startsWith(u'#') && value.size() != 4 && value.size() != 7)
        return {};
    const QColor colour = QColor::fromString(value);
    return colour.alpha() == 255 ? colour : QColor(); // e.g. "transparent"
}

} // namespace

CinnamonPanelTheme::CinnamonPanelTheme(QObject *parent)
    : QObject(parent)
{
    if (!isCinnamon(qgetenv("XDG_CURRENT_DESKTOP")))
        return;
    m_colour = readColour();
    // GSettings writes are announced by dconf's writer on the session bus.
    QDBusConnection::sessionBus().connect(QString(), QStringLiteral("/ca/desrt/dconf/Writer/user"),
                                          QStringLiteral("ca.desrt.dconf.Writer"), QStringLiteral("Notify"), this,
                                          SLOT(settingsWritten(QString, QStringList, QString)));
}

bool CinnamonPanelTheme::isCinnamon(const QByteArray &currentDesktop)
{
    const auto names = currentDesktop.split(':');
    return names.contains("X-Cinnamon") || names.contains("Cinnamon");
}

QColor CinnamonPanelTheme::textColourFromCss(const QString &css)
{
    static const QRegularExpression comment(QStringLiteral("/\\*.*?\\*/"), QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression rule(QStringLiteral("([^{}]+)\\{([^{}]*)\\}"));
    QString text = css;
    text.remove(comment);

    QHash<QString, QColor> colours; // by selector; the last rule wins
    for (auto rules = rule.globalMatch(text); rules.hasNext();) {
        const auto match = rules.next();
        QColor colour;
        const QStringList declarations = match.captured(2).split(u';');
        for (const QString &declaration : declarations) {
            const qsizetype colon = declaration.indexOf(u':');
            if (colon > 0 && declaration.left(colon).trimmed() == QLatin1String("color")) {
                const QColor parsed = parseColour(declaration.mid(colon + 1).trimmed());
                if (parsed.isValid())
                    colour = parsed;
            }
        }
        if (!colour.isValid())
            continue;
        const QStringList selectors = match.captured(1).split(u',');
        for (const QString &selector : selectors)
            colours.insert(selector.trimmed(), colour);
    }
    for (const char *selector : {".applet-label", ".applet-box", ".panel-bottom", ".panel-top", "#panel", "stage"}) {
        const QColor colour = colours.value(QLatin1String(selector));
        if (colour.isValid())
            return colour;
    }
    return {};
}

QString CinnamonPanelTheme::cssPath(const QString &themeName, const QString &home, const QStringList &dataDirs)
{
    if (themeName.contains(u'/'))
        return {};
    QStringList candidates;
    if (!themeName.isEmpty() && themeName != QLatin1String("cinnamon")) {
        const QString relative = QStringLiteral("/%1/cinnamon/cinnamon.css").arg(themeName);
        candidates.append(home + QStringLiteral("/.themes") + relative);
        for (const QString &dir : dataDirs)
            candidates.append(dir + QStringLiteral("/themes") + relative);
    }
    // The built-in theme, also what Cinnamon falls back to.
    for (const QString &dir : dataDirs)
        candidates.append(dir + QStringLiteral("/cinnamon/theme/cinnamon.css"));
    for (const QString &path : std::as_const(candidates)) {
        if (QFileInfo(path).isFile())
            return path;
    }
    return {};
}

QColor CinnamonPanelTheme::readColour() const
{
    QProcess gsettings;
    gsettings.start(QStringLiteral("gsettings"),
                    {QStringLiteral("get"), QStringLiteral("org.cinnamon.theme"), QStringLiteral("name")},
                    QIODevice::ReadOnly);
    if (!gsettings.waitForFinished(1000) || gsettings.exitStatus() != QProcess::NormalExit || gsettings.exitCode() != 0)
        return {};
    QString name = QString::fromUtf8(gsettings.readAllStandardOutput()).trimmed();
    if (name.size() >= 2) // a quoted GVariant string
        name = name.mid(1, name.size() - 2);
    QFile css(cssPath(name, QStandardPaths::writableLocation(QStandardPaths::HomeLocation),
                      QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation)));
    if (css.fileName().isEmpty() || !css.open(QIODevice::ReadOnly))
        return {};
    return textColourFromCss(QString::fromUtf8(css.read(4 * 1024 * 1024)));
}

void CinnamonPanelTheme::settingsWritten(const QString &prefix, const QStringList &changes, const QString &)
{
    // prefix + change is a key, or a directory (trailing slash) when reset.
    const bool themeWritten = std::any_of(changes.begin(), changes.end(), [&prefix](const QString &change) {
        const QString path = prefix + change;
        return path == themeKey || (path.endsWith(u'/') && themeKey.startsWith(path));
    });
    if (!themeWritten)
        return;
    const QColor colour = readColour();
    if (colour == m_colour)
        return;
    m_colour = colour;
    emit textColourChanged();
}

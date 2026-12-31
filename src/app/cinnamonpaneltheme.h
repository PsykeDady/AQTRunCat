#pragma once

#include <QColor>
#include <QObject>
#include <QString>
#include <QStringList>

// Cinnamon themes its panel separately from the applications (a dark panel
// with light applications is a common setup, and some "light" themes have a
// dark panel), so neither the Qt palette nor the reported colour scheme tells
// what is readable there. This reads the panel text colour from the CSS of
// the active Cinnamon theme and follows theme changes. Inert elsewhere.
class CinnamonPanelTheme : public QObject
{
    Q_OBJECT

public:
    explicit CinnamonPanelTheme(QObject *parent = nullptr);

    // Invalid outside Cinnamon, or when the theme does not tell.
    QColor textColour() const { return m_colour; }

    static bool isCinnamon(const QByteArray &currentDesktop);
    // The colour of applet labels, else of the applets, the panel, the stage.
    static QColor textColourFromCss(const QString &css);
    // Empty when not found. dataDirs: XDG data directories, in order.
    static QString cssPath(const QString &themeName, const QString &home, const QStringList &dataDirs);

signals:
    void textColourChanged();

private slots:
    void settingsWritten(const QString &prefix, const QStringList &changes, const QString &tag);

private:
    QColor readColour() const;

    QColor m_colour;
};

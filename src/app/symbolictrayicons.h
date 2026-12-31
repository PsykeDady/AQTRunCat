#pragma once

#include <QByteArray>
#include <QIcon>
#include <QImage>
#include <QList>
#include <QPixmap>
#include <QString>
#include <QStringList>

// Sinty's panel changes its text colour with what lies behind it (wallpaper,
// maximized window, overview) and tells nobody, so no colour chosen here stays
// readable. It does recolour named symbolic icons with that text colour, at
// every change: monochrome frames are published as icon files and the tray
// item refers to them by name. Pixmaps sent over D-Bus are never recoloured.
namespace symbolictray {

// XDG_CURRENT_DESKTOP of a desktop whose tray does so.
bool supported(const QByteArray &currentDesktop);

// Where every icon theme lookup of the user finds loose files.
QString iconsDirectory();

// Writes the frames (their alpha counts, not their colour) into directory and
// returns their icon names, one per frame. Files of other runners written
// earlier are removed; present ones are left alone, so that the desktop does
// not reload its themes. Empty when anything cannot be written.
QStringList publish(const QList<QImage> &frames, const QString &directory);

// An icon with a name of its own; the pixmap is for hosts that ignore names.
QIcon namedIcon(const QPixmap &pixmap, const QString &name);

} // namespace symbolictray

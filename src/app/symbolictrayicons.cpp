#include "symbolictrayicons.h"

#include "runnerpresentation.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QIconEngine>
#include <QPainter>
#include <QSaveFile>
#include <QStandardPaths>

namespace {

const QString filePrefix = QStringLiteral("aqtruncat-tray-");
// GTK's format for bitmaps to recolour: black is the text colour.
const QString fileSuffix = QStringLiteral(".symbolic.png");

// QIcon::name() comes from the engine; Qt's tray sends it as IconName.
class NamedPixmapEngine : public QIconEngine
{
public:
    NamedPixmapEngine(const QPixmap &pixmap, const QString &name)
        : m_pixmap(pixmap)
        , m_name(name)
    {
    }

    void paint(QPainter *painter, const QRect &rect, QIcon::Mode, QIcon::State) override
    {
        const QSize size = m_pixmap.size().scaled(rect.size(), Qt::KeepAspectRatio);
        const QPoint corner(rect.x() + (rect.width() - size.width()) / 2, rect.y() + (rect.height() - size.height()) / 2);
        painter->setRenderHint(QPainter::SmoothPixmapTransform);
        painter->drawPixmap(QRect(corner, size), m_pixmap);
    }

    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override
    {
        if (size == m_pixmap.size())
            return m_pixmap;
        QPixmap result(size);
        result.fill(Qt::transparent);
        QPainter painter(&result);
        paint(&painter, QRect(QPoint(), size), mode, state);
        return result;
    }

    QList<QSize> availableSizes(QIcon::Mode, QIcon::State) override { return {m_pixmap.size()}; }
    QString iconName() override { return m_name; }
    bool isNull() override { return m_pixmap.isNull(); }
    QIconEngine *clone() const override { return new NamedPixmapEngine(*this); }

private:
    QPixmap m_pixmap;
    QString m_name;
};

} // namespace

bool symbolictray::supported(const QByteArray &currentDesktop)
{
    const auto names = currentDesktop.split(':');
    return names.contains("Singularity") || names.contains("Sinty");
}

QString symbolictray::iconsDirectory()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/icons");
}

QStringList symbolictray::publish(const QList<QImage> &frames, const QString &directory)
{
    QDir dir(directory);
    if (frames.isEmpty() || !dir.mkpath(QStringLiteral(".")))
        return {};

    QList<QImage> masks;
    QCryptographicHash hash(QCryptographicHash::Sha256);
    for (const QImage &frame : frames) {
        const QImage mask = presentRunnerFrame(frame, true, Qt::black).convertToFormat(QImage::Format_ARGB32);
        hash.addData(QByteArray::number(mask.width()) + 'x' + QByteArray::number(mask.height()));
        hash.addData(QByteArrayView(mask.constBits(), mask.sizeInBytes()));
        masks.append(mask);
    }
    // The content is part of the name: desktops cache icons by name.
    const QString runnerPrefix = filePrefix + QString::fromLatin1(hash.result().toHex().left(12)) + u'-';

    QStringList names;
    for (qsizetype i = 0; i < masks.size(); ++i) {
        const QString name = runnerPrefix + QString::number(i) + QStringLiteral("-symbolic");
        const QString path = dir.filePath(name + fileSuffix);
        if (!QFileInfo(path).isFile()) {
            QSaveFile file(path);
            if (!file.open(QIODevice::WriteOnly) || !masks[i].save(&file, "PNG") || !file.commit())
                return {};
        }
        names.append(name);
    }
    const QStringList written = dir.entryList({filePrefix + u'*' + fileSuffix}, QDir::Files);
    for (const QString &file : written) {
        if (!file.startsWith(runnerPrefix))
            dir.remove(file);
    }
    return names;
}

QIcon symbolictray::namedIcon(const QPixmap &pixmap, const QString &name)
{
    return QIcon(new NamedPixmapEngine(pixmap, name));
}

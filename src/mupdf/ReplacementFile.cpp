#include "ReplacementFile.h"

#include "MuError.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QRandomGenerator>

#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <unistd.h>

ReplacementFile::ReplacementFile(const QString& target)
    : m_target(resolve(target))
{
    // The rename only needs a writable folder, so a read-only file has to be refused here.
    const QFileInfo info(m_target);
    if (info.exists() && !info.isWritable()) throw MuError("The file is read-only");

    // Reserve a unique temporary file in the target directory so concurrent saves cannot collide.
    const qint64 pid = QCoreApplication::applicationPid();
    for (int attempt = 0; attempt < 32; ++attempt) {
        const quint64 salt = QRandomGenerator::global()->generate64();
        const QString candidate =
            QStringLiteral("%1.%2.%3.waddle-tmp").arg(m_target).arg(pid).arg(salt, 0, 16);
        const QByteArray encoded = QFile::encodeName(candidate);
        const int fd = ::open(encoded.constData(), O_CREAT | O_EXCL | O_WRONLY | O_CLOEXEC, 0666);
        if (fd >= 0) {
            ::close(fd);
            m_temp = candidate;
            return;
        }
        if (errno != EEXIST) throw MuError("Cannot create temporary file");
    }
    throw MuError("Cannot create temporary file");
}

ReplacementFile::~ReplacementFile()
{
    if (!m_temp.isEmpty()) QFile::remove(m_temp);
}

void ReplacementFile::commit()
{
    const QByteArray encodedTemp = QFile::encodeName(m_temp);
    const int fd = ::open(encodedTemp.constData(), O_RDONLY | O_CLOEXEC);
    if (fd >= 0) {
        int rc = 0;
        do {
            rc = ::fsync(fd);
        } while (rc != 0 && errno == EINTR);
        const int syncErr = rc != 0 ? errno : 0;
        ::close(fd);
        if (syncErr != 0 && syncErr != EINVAL && syncErr != EROFS) throw MuError("Cannot flush temporary file");
    }
    if (QFile::exists(m_target)) QFile::setPermissions(m_temp, QFile::permissions(m_target));
    if (std::rename(encodedTemp.constData(), QFile::encodeName(m_target).constData()) != 0)
        throw MuError("Cannot replace the file");
    m_temp.clear();
}

QString ReplacementFile::resolve(const QString& path)
{
    const QString canonical = QFileInfo(path).canonicalFilePath();
    return canonical.isEmpty() ? path : canonical;
}

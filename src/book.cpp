#include "book.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QXmlStreamReader>

namespace {
QString ln(QStringView name) {
    return name.toString().section(':', -1);
}

// Qt Quick rich text does not load file:// images; inline them as data URLs.
QString dataUrl(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return QString();
    const QByteArray data = file.readAll();
    QString mime = "image/png";
    if (path.endsWith(".jpg") || path.endsWith(".jpeg"))
        mime = "image/jpeg";
    else if (path.endsWith(".gif"))
        mime = "image/gif";
    return "data:" + mime + ";base64," + QString::fromUtf8(data.toBase64());
}
}

Book::Book(QObject *parent) : QObject(parent) {}

QString Book::diagramPath(int index) const {
    return m_diagrams.value(index);
}

QVariantList Book::diagrams() const {
    QVariantList out;
    for (const QString &p : m_diagrams)
        out.append(p);
    return out;
}

void Book::closeBook() {
    m_chapterPaths.clear();
    m_chapterTitles.clear();
    m_diagrams.clear();
    m_html.clear();
    m_fb2Html.clear();
    m_bookTitle.clear();
    m_chapterTitle.clear();
    m_index = 0;
    emit changed();
}

void Book::nextChapter() {
    if (m_index + 1 < m_chapterPaths.size()) {
        ++m_index;
        loadChapter();
    }
}

void Book::prevChapter() {
    if (m_index > 0) {
        --m_index;
        loadChapter();
    }
}

bool Book::openBook(const QString &path) {
    closeBook();
    const QFileInfo info(path);
    if (!info.exists()) {
        m_bookTitle = tr("Cannot read %1").arg(path);
        emit changed();
        return false;
    }
    m_dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/book/" + info.baseName();
    QDir().mkpath(m_dir);
    const QString suffix = info.suffix().toLower();
    if (suffix == "epub" || suffix == "zip") {
        QProcess tar;
        tar.start("bsdtar", {"-xf", path, "-C", m_dir});
        if (!tar.waitForFinished(15000)) {
            m_bookTitle = tr("Cannot extract %1").arg(path);
            emit changed();
            return false;
        }
        if (QFile::exists(m_dir + "/META-INF/container.xml"))
            return openEpub(m_dir);
        const QStringList fb2s = QDir(m_dir).entryList({"*.fb2"}, QDir::Files);
        if (!fb2s.isEmpty())
            return openFb2(m_dir + "/" + fb2s.first(), m_dir);
        m_bookTitle = tr("No chapters found in %1").arg(info.fileName());
        emit changed();
        return false;
    }
    if (suffix == "fb2")
        return openFb2(path, m_dir);
    if (suffix == "html" || suffix == "xhtml") {
        m_chapterPaths.append(path);
        m_chapterTitles.append(info.baseName());
        m_bookTitle = info.baseName();
        loadChapter();
        return true;
    }
    m_bookTitle = tr("Unsupported book format: %1").arg(suffix);
    emit changed();
    return false;
}

bool Book::openEpub(const QString &dir) {
    QFile container(dir + "/META-INF/container.xml");
    if (!container.open(QIODevice::ReadOnly))
        return false;
    QXmlStreamReader xml(&container);
    QString opfPath;
    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isStartElement() && ln(xml.name()) == QStringLiteral("rootfile"))
            opfPath = xml.attributes().value("full-path").toString();
    }
    if (opfPath.isEmpty())
        return false;
    const QFileInfo opfInfo(dir + "/" + opfPath);
    QFile opf(opfInfo.absoluteFilePath());
    if (!opf.open(QIODevice::ReadOnly))
        return false;
    QXmlStreamReader opfXml(&opf);
    QHash<QString, QString> manifest;
    QStringList spine;
    QString title;
    bool inTitle = false;
    while (!opfXml.atEnd()) {
        opfXml.readNext();
        if (opfXml.isStartElement()) {
            const auto name = opfXml.name();
            if (ln(name) == QStringLiteral("item"))
                manifest.insert(opfXml.attributes().value("id").toString(),
                                opfXml.attributes().value("href").toString());
            else if (ln(name) == QStringLiteral("itemref"))
                spine.append(opfXml.attributes().value("idref").toString());
            else if (ln(name) == QStringLiteral("title"))
                inTitle = true;
        } else if (opfXml.isCharacters() && inTitle) {
            title += opfXml.text().toString();
        } else if (opfXml.isEndElement() && ln(opfXml.name()) == QStringLiteral("title")) {
            inTitle = false;
        }
    }
    for (const QString &id : spine) {
        const QString href = manifest.value(id);
        if (href.isEmpty())
            continue;
        m_chapterPaths.append(opfInfo.absoluteDir().absoluteFilePath(href));
        m_chapterTitles.append(QFileInfo(href).baseName());
    }
    m_bookTitle = title.trimmed().isEmpty() ? QFileInfo(dir).fileName() : title.trimmed();
    if (m_chapterPaths.isEmpty())
        return false;
    loadChapter();
    return true;
}

bool Book::openFb2(const QString &path, const QString &dir) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const QString text = QString::fromUtf8(file.readAll());

    // First pass: binaries (images) referenced by id.
    QHash<QString, QString> images;
    {
        QXmlStreamReader xml(text);
        QString id, contentType;
        QByteArray data;
        bool inBinary = false;
        while (!xml.atEnd()) {
            xml.readNext();
            if (xml.isStartElement() && ln(xml.name()) == QStringLiteral("binary")) {
                id = xml.attributes().value("id").toString();
                contentType = xml.attributes().value("content-type").toString();
                data.clear();
                inBinary = true;
            } else if (xml.isCharacters() && inBinary) {
                data += xml.text().toString().toUtf8();
            } else if (xml.isEndElement() && ln(xml.name()) == QStringLiteral("binary")) {
                inBinary = false;
                const QByteArray decoded = QByteArray::fromBase64(data);
                QString ext = "png";
                if (contentType.contains("jpeg"))
                    ext = "jpg";
                else if (contentType.contains("gif"))
                    ext = "gif";
                const QString out = dir + "/img-" + id + "." + ext;
                QFile img(out);
                if (img.open(QIODevice::WriteOnly)) {
                    img.write(decoded);
                    images.insert(id, out);
                }
            }
        }
    }

    // Second pass: description title and body to HTML.
    QXmlStreamReader xml(text);
    QString html;
    QString title;
    bool inTitle = false;
    int depth = 0;
    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isStartElement()) {
            const auto name = xml.name();
            if (ln(name) == QStringLiteral("book-title"))
                inTitle = true;
            else if (ln(name) == QStringLiteral("body"))
                depth = 1;
            else if (depth > 0) {
                if (ln(name) == QStringLiteral("section"))
                    ++depth;
                else if (ln(name) == QStringLiteral("title"))
                    html += "<h3>";
                else if (ln(name) == QStringLiteral("p"))
                    html += "<p>";
                else if (ln(name) == QStringLiteral("emphasis"))
                    html += "<i>";
                else if (ln(name) == QStringLiteral("strong"))
                    html += "<b>";
                else if (ln(name) == QStringLiteral("empty-line"))
                    html += "<br/>";
                else if (ln(name) == QStringLiteral("image")) {
                    QString href = xml.attributes().value("l:href").toString();
                    if (href.isEmpty())
                        href = xml.attributes().value("href").toString();
                    href.remove('#');
                    const QString img = images.value(href);
                    if (!img.isEmpty()) {
                        const int n = m_diagrams.size();
                        m_diagrams.append(img);
                        html += QStringLiteral("<a href=\"diagram:%1\"><img src=\"%2\"/></a>")
                                    .arg(n)
                                    .arg(dataUrl(img));
                    }
                }
            }
        } else if (xml.isCharacters()) {
            if (inTitle)
                title += xml.text().toString();
            else if (depth > 0)
                html += xml.text().toString().toHtmlEscaped();
        } else if (xml.isEndElement()) {
            const auto name = xml.name();
            if (ln(name) == QStringLiteral("book-title"))
                inTitle = false;
            else if (depth > 0) {
                if (ln(name) == QStringLiteral("section"))
                    --depth;
                else if (ln(name) == QStringLiteral("title"))
                    html += "</h3>";
                else if (ln(name) == QStringLiteral("p"))
                    html += "</p>";
                else if (ln(name) == QStringLiteral("emphasis"))
                    html += "</i>";
                else if (ln(name) == QStringLiteral("strong"))
                    html += "</b>";
                else if (ln(name) == QStringLiteral("body"))
                    depth = 0;
            }
        }
    }
    m_fb2Html = html;
    m_bookTitle = title.trimmed();
    m_chapterPaths.append(path);
    m_chapterTitles.append(m_bookTitle.isEmpty() ? QFileInfo(path).baseName() : m_bookTitle);
    loadChapter();
    return true;
}

QString Book::rewriteHtml(const QString &html, const QString &baseDir) {
    QString out = html;
    out.remove(QRegularExpression("<script[^>]*>.*?</script>", QRegularExpression::DotMatchesEverythingOption));
    out.remove(QRegularExpression("<style[^>]*>.*?</style>", QRegularExpression::DotMatchesEverythingOption));
    out.remove(QRegularExpression("<link[^>]*/?>"));
    out.remove(QRegularExpression("<\\?xml[^>]*\\?>"));
    out.remove(QRegularExpression("<!DOCTYPE[^>]*>"));
    static const QRegularExpression imgRe("<img[^>]*>");
    QString result;
    int last = 0;
    auto it = imgRe.globalMatch(out);
    while (it.hasNext()) {
        const auto match = it.next();
        result += out.mid(last, match.capturedStart() - last);
        const QString tag = match.captured(0);
        static const QRegularExpression srcRe("src\\s*=\\s*[\"']([^\"']+)[\"']");
        const auto srcMatch = srcRe.match(tag);
        if (srcMatch.hasMatch()) {
            const QString src = srcMatch.captured(1);
            QString absolute;
            if (src.startsWith("data:")) {
                const int comma = src.indexOf(',');
                const QByteArray decoded = QByteArray::fromBase64(src.mid(comma + 1).toUtf8());
                absolute = m_dir + "/inline-" + QString::number(m_diagrams.size()) + ".png";
                QFile img(absolute);
                if (img.open(QIODevice::WriteOnly))
                    img.write(decoded);
            } else {
                absolute = QDir(baseDir).absoluteFilePath(src);
            }
            const int n = m_diagrams.size();
            m_diagrams.append(absolute);
            result += QStringLiteral("<a href=\"diagram:%1\"><img src=\"%2\"/></a>")
                          .arg(n)
                          .arg(dataUrl(absolute));
        }
        last = match.capturedEnd();
    }
    result += out.mid(last);
    return result;
}

void Book::loadChapter() {
    m_diagrams.clear();
    if (m_index < 0 || m_index >= m_chapterPaths.size()) {
        m_html.clear();
        emit changed();
        return;
    }
    const QString path = m_chapterPaths.at(m_index);
    m_chapterTitle = m_chapterTitles.value(m_index);
    if (!m_fb2Html.isEmpty()) {
        m_html = m_fb2Html;
        emit changed();
        return;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        m_html = tr("Cannot read %1").arg(path);
        emit changed();
        return;
    }
    m_html = rewriteHtml(QString::fromUtf8(file.readAll()), QFileInfo(path).absolutePath());
    emit changed();
}
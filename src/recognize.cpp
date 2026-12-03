#include "recognize.h"

#include <QFont>
#include <QDebug>
#include <QObject>
#include <QPainter>
#include <QVector>

#include <cmath>

namespace {
struct Mask {
    bool grid[32][32] = {};
    int count = 0;
};

QImage glyphImage(QChar glyph, int size) {
    QImage image(size, size, QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    QFont font("DejaVu Sans");
    font.setPixelSize(int(size * 0.8));
    painter.setFont(font);
    painter.setPen(Qt::black);
    painter.drawText(image.rect(), Qt::AlignCenter, QString(glyph));
    painter.end();
    return image;
}

Mask maskOf(const QImage &image, const QRect &box, QRgb square, bool byAlpha) {
    Mask mask;
    const int w = box.width(), h = box.height();
    QVector<bool> grid(w * h, false);
    int minX = w, minY = h, maxX = -1, maxY = -1;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const QRgb p = image.pixel(box.x() + x, box.y() + y);
            bool on;
            if (byAlpha)
                on = qAlpha(p) > 128;
            else {
                const int d = qAbs(qRed(p) - qRed(square)) + qAbs(qGreen(p) - qGreen(square)) +
                              qAbs(qBlue(p) - qBlue(square));
                on = d > 90;
            }
            if (on) {
                grid[y * w + x] = true;
                minX = qMin(minX, x);
                minY = qMin(minY, y);
                maxX = qMax(maxX, x);
                maxY = qMax(maxY, y);
            }
        }
    }
    if (maxX < 0)
        return mask;
    if (!byAlpha) {
        // Fill horizontal spans so a hollow rim (white piece on a light square)
        // becomes a solid silhouette like the reference glyphs.
        for (int y = minY; y <= maxY; ++y) {
            int first = -1, last = -1;
            for (int x = minX; x <= maxX; ++x)
                if (grid[y * w + x]) {
                    if (first < 0)
                        first = x;
                    last = x;
                }
            if (first >= 0)
                for (int x = first; x <= last; ++x)
                    grid[y * w + x] = true;
        }
    }
    const double sx = 31.0 / qMax(1, maxX - minX);
    const double sy = 31.0 / qMax(1, maxY - minY);
    for (int y = minY; y <= maxY; ++y) {
        for (int x = minX; x <= maxX; ++x) {
            if (!grid[y * w + x])
                continue;
            const int gx = qBound(0, int((x - minX) * sx), 31);
            const int gy = qBound(0, int((y - minY) * sy), 31);
            if (!mask.grid[gy][gx]) {
                mask.grid[gy][gx] = true;
                ++mask.count;
            }
        }
    }
    return mask;
}

double iou(const Mask &a, const Mask &b) {
    if (a.count == 0 || b.count == 0)
        return 0;
    // Dilate both masks by one pixel so rim thickness does not dominate.
    bool da[32][32] = {}, db[32][32] = {};
    int ca = 0, cb = 0;
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            if (a.grid[y][x])
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int ny = y + dy, nx = x + dx;
                        if (ny >= 0 && ny < 32 && nx >= 0 && nx < 32 && !da[ny][nx]) {
                            da[ny][nx] = true;
                            ++ca;
                        }
                    }
            if (b.grid[y][x])
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int ny = y + dy, nx = x + dx;
                        if (ny >= 0 && ny < 32 && nx >= 0 && nx < 32 && !db[ny][nx]) {
                            db[ny][nx] = true;
                            ++cb;
                        }
                    }
        }
    int inter = 0;
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x)
            if (da[y][x] && db[y][x])
                ++inter;
    return double(inter) / double(ca + cb - inter);
}

QRgb ringColor(const QImage &image, const QRect &cell) {
    // Average of the outer ring of the cell: the square color under the piece.
    qint64 r = 0, g = 0, b = 0;
    int n = 0;
    const int t = qMax(1, cell.width() / 8);
    for (int y = 0; y < cell.height(); ++y) {
        for (int x = 0; x < cell.width(); ++x) {
            if (x > t && x < cell.width() - t && y > t && y < cell.height() - t)
                continue;
            const QRgb p = image.pixel(cell.x() + x, cell.y() + y);
            r += qRed(p);
            g += qGreen(p);
            b += qBlue(p);
            ++n;
        }
    }
    if (n == 0)
        return qRgb(128, 128, 128);
    return qRgb(int(r / n), int(g / n), int(b / n));
}

double luminance(QRgb c) {
    return 0.2126 * qRed(c) + 0.7152 * qGreen(c) + 0.0722 * qBlue(c);
}
}

namespace recognize {

QImage renderBoard(const QString &board, int size) {
    QImage image(size, size, QImage::Format_RGB32);
    const int cell = size / 8;
    QPainter painter(&image);
    QFont font("DejaVu Sans");
    font.setPixelSize(int(cell * 0.72));
    painter.setFont(font);
    for (int i = 0; i < 64; ++i) {
        const int row = i / 8, col = i % 8;
        const bool light = (row + col) % 2 == 0;
        painter.fillRect(col * cell, row * cell, cell, cell,
                         light ? QColor("#FFFCF0") : QColor("#B7B5AC"));
        const QChar c = board.at(i);
        if (c != '.') {
            const bool white = c.isUpper();
            const QString glyphs = QStringLiteral("pnbrqk");
            const QChar glyph = QChar(char16_t(0x265F - glyphs.indexOf(c.toLower())));
            const QRect rect(col * cell, row * cell, cell, cell);
            QFont rimFont = font;
            rimFont.setPixelSize(int(cell * 0.72) + 2);
            painter.setFont(rimFont);
            painter.setPen(white ? QColor("#100F0F") : QColor("#FFFCF0"));
            painter.drawText(rect, Qt::AlignCenter, QString(glyph));
            painter.setFont(font);
            painter.setPen(white ? QColor("#FFFCF0") : QColor("#100F0F"));
            painter.drawText(rect, Qt::AlignCenter, QString(glyph));
        }
    }
    painter.end();
    return image;
}

QString fenFromImage(const QImage &source, QString &error) {
    if (source.isNull()) {
        error = QObject::tr("Cannot read the diagram image");
        return {};
    }
    const QImage image = source.convertToFormat(QImage::Format_RGB32);
    if (image.width() < 64 || image.height() < 64) {
        error = QObject::tr("Diagram image is too small");
        return {};
    }
    const int cw = image.width() / 8, ch = image.height() / 8;
    // Square colors are 180-degree symmetric, so orientation cannot be inferred
    // from them; diagrams are assumed white-at-bottom (the common book style).
    const QRgb topLeft = ringColor(image, QRect(0, 0, cw, ch));
    const QRgb bottomLeft = ringColor(image, QRect(0, 7 * ch, cw, ch));
    const double lightRef = qMax(luminance(topLeft), luminance(bottomLeft));
    const double darkRef = qMin(luminance(topLeft), luminance(bottomLeft));

    static const QString kinds = QStringLiteral("PNBRQK");
    Mask refs[2][6];
    for (int color = 0; color < 2; ++color) {
        for (int k = 0; k < 6; ++k) {
            const QChar glyph = QChar(char16_t(0x265F - k)); // filled set for both colors
            const QImage g = glyphImage(glyph, 64);
            refs[color][k] = maskOf(g, QRect(0, 0, 64, 64), qRgb(0, 0, 0), true);
        }
    }

    QString placement;
    for (int row = 0; row < 8; ++row) {
        for (int col = 0; col < 8; ++col) {
            const QRect cell(col * cw, row * ch, cw, ch);
            const QRgb square = ringColor(image, cell);
            const QRect center(cell.x() + cw / 10, cell.y() + ch / 10, cw - 2 * (cw / 10), ch - 2 * (ch / 10));
            const Mask mask = maskOf(image, center, square, false);
            const int boardRow = row;
            if (mask.count < center.width() * center.height() / 50) {
                placement += '.';
                continue;
            }
            // Piece color: sample the interior of the piece bbox (the fill,
            // not the rim) and compare against both square reference colors.
            int minX = center.width(), minY = center.height(), maxX = -1, maxY = -1;
            for (int y = 0; y < center.height(); ++y)
                for (int x = 0; x < center.width(); ++x) {
                    const QRgb p = image.pixel(center.x() + x, center.y() + y);
                    const int d = qAbs(qRed(p) - qRed(square)) + qAbs(qGreen(p) - qGreen(square)) +
                                  qAbs(qBlue(p) - qBlue(square));
                    if (d > 90) {
                        minX = qMin(minX, x);
                        minY = qMin(minY, y);
                        maxX = qMax(maxX, x);
                        maxY = qMax(maxY, y);
                    }
                }
            qint64 sum = 0;
            int n = 0;
            if (maxX >= 0) {
                const int cx = (minX + maxX) / 2, cy = (minY + maxY) / 2;
                const int r = qMax(1, (maxX - minX) / 6);
                for (int y = cy - r; y <= cy + r; ++y)
                    for (int x = cx - r; x <= cx + r; ++x) {
                        if (x < 0 || y < 0 || x >= center.width() || y >= center.height())
                            continue;
                        sum += int(luminance(image.pixel(center.x() + x, center.y() + y)));
                        ++n;
                    }
            }
            const double fill = n > 0 ? double(sum / n) : luminance(square);
            const bool white = qAbs(fill - lightRef) < qAbs(fill - darkRef);
            int best = -1;
            double bestScore = 0;
            for (int k = 0; k < 6; ++k) {
                const double score = iou(mask, refs[white ? 0 : 1][k]);
                if (score > bestScore) {
                    bestScore = score;
                    best = k;
                }
            }
            if (best < 0 || bestScore < 0.35) {
                error = QObject::tr("Diagram not recognized at %1%2")
                            .arg(QChar('a' + col))
                            .arg(8 - boardRow);
                return {};
            }
            const QChar piece = white ? kinds.at(best) : kinds.at(best).toLower();
            placement += piece;
        }
    }
    return placement;
}

}
#pragma once

#include <QImage>
#include <QString>

// Recognizes a chess diagram image (8x8 grid, standard orientation or flipped)
// into a FEN placement. Shape-based: cell masks are compared against rendered
// glyph masks by IoU, so piece sets of different fonts still match.
namespace recognize {
QString fenFromImage(const QImage &image, QString &error);
QImage renderBoard(const QString &board, int size);
}
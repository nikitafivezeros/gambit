#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariant>

// Reads epub (extracted with bsdtar) and fb2 (XML) into simplified HTML for a
// rich-text view. Every raster image becomes a clickable diagram anchor.
class Book : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString bookTitle READ bookTitle NOTIFY changed)
    Q_PROPERTY(QString chapterTitle READ chapterTitle NOTIFY changed)
    Q_PROPERTY(int chapterIndex READ chapterIndex NOTIFY changed)
    Q_PROPERTY(int chapterCount READ chapterCount NOTIFY changed)
    Q_PROPERTY(QString bookHtml READ bookHtml NOTIFY changed)
    Q_PROPERTY(QVariantList diagrams READ diagrams NOTIFY changed)
    Q_PROPERTY(bool hasBook READ hasBook NOTIFY changed)

public:
    explicit Book(QObject *parent = nullptr);

    QString bookTitle() const { return m_bookTitle; }
    QString chapterTitle() const { return m_chapterTitle; }
    int chapterIndex() const { return m_index; }
    int chapterCount() const { return m_chapterPaths.size(); }
    QString bookHtml() const { return m_html; }
    QVariantList diagrams() const;
    bool hasBook() const { return !m_chapterPaths.isEmpty(); }

    Q_INVOKABLE bool openBook(const QString &path);
    Q_INVOKABLE void closeBook();
    Q_INVOKABLE void nextChapter();
    Q_INVOKABLE void prevChapter();
    Q_INVOKABLE QString diagramPath(int index) const;

signals:
    void changed();

private:
    void loadChapter();
    QString rewriteHtml(const QString &html, const QString &baseDir);
    bool openEpub(const QString &dir);
    bool openFb2(const QString &path, const QString &dir);

    QString m_dir;
    QString m_bookTitle;
    QString m_chapterTitle;
    QString m_html;
    QString m_fb2Html;
    QStringList m_chapterPaths;
    QStringList m_chapterTitles;
    QStringList m_diagrams;
    int m_index = 0;
};
#include "ui/main_window/sheet_drop.hpp"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>

#include <algorithm>
#include <array>
#include <set>

namespace sky {

namespace {

constexpr std::array<QLatin1StringView, 5> kSheetSuffixes = {
    QLatin1StringView("json"), QLatin1StringView("txt"), QLatin1StringView("skysheet"),
    QLatin1StringView("mid"), QLatin1StringView("midi")};

QString identityOf(const QFileInfo &info) {
    return QDir::cleanPath(info.absoluteFilePath()).toCaseFolded();
}

constexpr int kMaxVisitedEntries = 20000;

std::vector<QString> sheetsInFolder(const QString &folder, std::size_t wanted, bool &cut) {
    std::vector<QString> found;
    QDirIterator it(folder, QDir::Files | QDir::Readable | QDir::NoDotAndDotDot,
                    QDirIterator::Subdirectories);
    int visited = 0;
    while (it.hasNext()) {
        if (found.size() > wanted || ++visited > kMaxVisitedEntries) {
            cut = true;
            break;
        }
        const QString path = it.next();
        if (isSheetFile(path)) {
            found.push_back(path);
        }
    }
    std::sort(found.begin(), found.end(), [](const QString &a, const QString &b) {
        return QString::compare(a, b, Qt::CaseInsensitive) < 0;
    });
    return found;
}

}  // namespace

bool isSheetFile(const QString &path) {
    const QString suffix = QFileInfo(path).suffix();
    return std::any_of(kSheetSuffixes.begin(), kSheetSuffixes.end(), [&](QLatin1StringView known) {
        return suffix.compare(known, Qt::CaseInsensitive) == 0;
    });
}

bool containsLocalFiles(const QList<QUrl> &urls) {
    return std::any_of(urls.begin(), urls.end(), [](const QUrl &url) { return url.isLocalFile(); });
}

SheetDropPreview previewSheetDrop(const QList<QUrl> &urls) {
    SheetDropPreview preview;
    for (const QUrl &url : urls) {
        if (!url.isLocalFile()) {
            ++preview.otherFiles;
            continue;
        }
        const QFileInfo info(url.toLocalFile());
        if (info.isDir()) {
            ++preview.folders;
        } else if (info.isFile() && isSheetFile(info.fileName())) {
            ++preview.sheetFiles;
        } else {
            ++preview.otherFiles;
        }
    }
    return preview;
}

SheetDropCollection collectSheetDrop(const QList<QUrl> &urls, std::size_t limit) {
    SheetDropCollection collection;
    std::set<QString> seen;
    const auto add = [&](const QString &path) {
        const QFileInfo info(path);
        const QString identity = identityOf(info);
        if (seen.contains(identity)) {
            return true;
        }
        if (collection.files.size() >= limit) {
            collection.truncated = true;
            return false;
        }
        seen.insert(identity);
        collection.files.emplace_back(
            QDir::toNativeSeparators(info.absoluteFilePath()).toStdWString());
        return true;
    };
    for (const QUrl &url : urls) {
        if (!url.isLocalFile()) {
            continue;
        }
        const QFileInfo info(url.toLocalFile());
        if (info.isDir()) {
            bool cut = false;
            const std::size_t wanted = limit - std::min(limit, collection.files.size());
            for (const QString &path : sheetsInFolder(info.absoluteFilePath(), wanted, cut)) {
                if (!add(path)) {
                    return collection;
                }
            }
            if (cut) {
                collection.truncated = true;
                return collection;
            }
        } else if (info.isFile() && isSheetFile(info.fileName())) {
            if (!add(info.absoluteFilePath())) {
                return collection;
            }
        }
    }
    return collection;
}

}  // namespace sky

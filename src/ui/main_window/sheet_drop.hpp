#pragma once

#include <cstddef>
#include <filesystem>
#include <vector>

#include <QList>
#include <QString>
#include <QUrl>

namespace sky {

inline constexpr std::size_t kMaxDroppedSheets = 500;

struct SheetDropPreview {
    int sheetFiles = 0;
    int folders = 0;
    int otherFiles = 0;

    bool acceptable() const { return sheetFiles > 0 || folders > 0; }
    int knownSheetCount() const { return folders > 0 ? 0 : sheetFiles; }
};

struct SheetDropCollection {
    std::vector<std::filesystem::path> files;
    bool truncated = false;
};

bool isSheetFile(const QString &path);
bool containsLocalFiles(const QList<QUrl> &urls);
SheetDropPreview previewSheetDrop(const QList<QUrl> &urls);
SheetDropCollection collectSheetDrop(const QList<QUrl> &urls,
                                     std::size_t limit = kMaxDroppedSheets);

}  // namespace sky

#pragma once

#include "metadata.h"
#include <vector>
#include <string>
#include <cstddef>

struct SkippedFileLog {
    std::string filepath;
    std::string reason;
};

class FileScanner {
private:
    std::string calculateSHA256(const std::string& filePath);

    void getWindowsTimestamps(
        const std::string& path,
        long long& created,
        long long& modified,
        long long& accessed
    );

    std::vector<SkippedFileLog> skippedLogs;

public:
    std::vector<FileMetadata> scanTargetFolder(const std::string& pathInput);

    const std::vector<SkippedFileLog>& getSkippedLogs() const {
        return skippedLogs;
    }

    std::size_t getSkippedCount() const {
        return skippedLogs.size();
    }

    void clearLogs() {
        skippedLogs.clear();
    }
};
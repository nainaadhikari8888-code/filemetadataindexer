#pragma once
#include <string>

struct FileMetadata {
    std::string filename;
    std::string filepath;
    std::string extension;

    unsigned long long fileSize;

    long long createdAt;
    long long lastModified;
    long long lastAccessed;

    std::string fileHash;
};

void printMetadataRecord(const FileMetadata& data);
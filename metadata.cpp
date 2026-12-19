#include "metadata.h"
#include <iostream>

void printMetadataRecord(const FileMetadata& data) {
    std::cout << "File: " << data.filename << "\n"
              << "Path: " << data.filepath << "\n"
              << "Extension: " << data.extension << "\n"
              << "Size: " << data.fileSize << " bytes\n"
              << "Modified: " << data.lastModified << "\n"
              << "Hash: " << data.fileHash << "\n"
              << "----------------------------------\n";
}
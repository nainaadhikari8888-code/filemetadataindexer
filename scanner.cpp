#include "scanner.h"

#include <iostream>
#include <filesystem>
#include <windows.h>
#include <bcrypt.h>
#include <iomanip>
#include <sstream>
#include <vector>
#include <system_error>

namespace fs = std::filesystem;

// Convert Windows FILETIME into Unix timestamp
static long long convertFileTime(const FILETIME& time) {
    ULARGE_INTEGER value{};
    value.LowPart = time.dwLowDateTime;
    value.HighPart = time.dwHighDateTime;

    constexpr unsigned long long epochDifference =
        116444736000000000ULL;

    if (value.QuadPart == 0 ||
        value.QuadPart < epochDifference) {
        return 0;
    }

    return static_cast<long long>(
        (value.QuadPart - epochDifference) / 10000000ULL
    );
}

// SHA-256 HASH
std::string FileScanner::calculateSHA256(
    const std::string& filePath
) {
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    BCRYPT_HASH_HANDLE hashHandle = nullptr;
    HANDLE file = INVALID_HANDLE_VALUE;

    std::vector<BYTE> hashObject;
    std::vector<BYTE> hashValue;

    DWORD objectSize = 0;
    DWORD hashSize = 0;
    DWORD resultSize = 0;

    fs::path nativePath(filePath);

    file = CreateFileW(
        nativePath.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr,
        OPEN_EXISTING,
        FILE_FLAG_SEQUENTIAL_SCAN,
        nullptr
    );

    if (file == INVALID_HANDLE_VALUE)
        return "HASH_ERR_NO_ACCESS";

    NTSTATUS status = BCryptOpenAlgorithmProvider(
        &algorithm,
        BCRYPT_SHA256_ALGORITHM,
        nullptr,
        0
    );

    if (status < 0)
        goto cleanup;

    status = BCryptGetProperty(
        algorithm,
        BCRYPT_OBJECT_LENGTH,
        reinterpret_cast<PUCHAR>(&objectSize),
        sizeof(objectSize),
        &resultSize,
        0
    );

    if (status < 0)
        goto cleanup;

    status = BCryptGetProperty(
        algorithm,
        BCRYPT_HASH_LENGTH,
        reinterpret_cast<PUCHAR>(&hashSize),
        sizeof(hashSize),
        &resultSize,
        0
    );

    if (status < 0)
        goto cleanup;

    hashObject.resize(objectSize);
    hashValue.resize(hashSize);

    status = BCryptCreateHash(
        algorithm,
        &hashHandle,
        hashObject.data(),
        objectSize,
        nullptr,
        0,
        0
    );

    if (status < 0)
        goto cleanup;

    {
        BYTE buffer[8192];
        DWORD bytesRead = 0;

        while (true) {
            BOOL readSuccess = ReadFile(
                file,
                buffer,
                sizeof(buffer),
                &bytesRead,
                nullptr
            );

            if (!readSuccess) {
                status = -1;
                break;
            }

            if (bytesRead == 0)
                break;

            status = BCryptHashData(
                hashHandle,
                buffer,
                bytesRead,
                0
            );

            if (status < 0)
                break;
        }
    }

    if (status >= 0) {
        status = BCryptFinishHash(
            hashHandle,
            hashValue.data(),
            hashSize,
            0
        );
    }

    if (status >= 0) {
        std::stringstream stream;

        for (BYTE byte : hashValue) {
            stream << std::hex
                   << std::setw(2)
                   << std::setfill('0')
                   << static_cast<int>(byte);
        }

        std::string result = stream.str();

        if (hashHandle != nullptr)
            BCryptDestroyHash(hashHandle);

        if (algorithm != nullptr)
            BCryptCloseAlgorithmProvider(algorithm, 0);

        CloseHandle(file);

        return result;
    }

cleanup:

    if (hashHandle != nullptr)
        BCryptDestroyHash(hashHandle);

    if (algorithm != nullptr)
        BCryptCloseAlgorithmProvider(algorithm, 0);

    if (file != INVALID_HANDLE_VALUE)
        CloseHandle(file);

    return "HASH_ERR_CALCULATION";
}

// CREATED, MODIFIED AND ACCESSED TIMESTAMPS
void FileScanner::getWindowsTimestamps(
    const std::string& path,
    long long& created,
    long long& modified,
    long long& accessed
) {
    created = 0;
    modified = 0;
    accessed = 0;

    fs::path nativePath(path);

    HANDLE file = CreateFileW(
        nativePath.c_str(),
        FILE_READ_ATTRIBUTES,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr,
        OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS,
        nullptr
    );

    if (file == INVALID_HANDLE_VALUE) {
        DWORD error = GetLastError();

        std::cerr << "Timestamp access failed: "
                  << path << " Error: "
                  << error << std::endl;
        return;
    }

    FILETIME creationTime{};
    FILETIME accessTime{};
    FILETIME writeTime{};

    if (GetFileTime(
        file,
        &creationTime,
        &accessTime,
        &writeTime
    )) {
        created = convertFileTime(creationTime);
        accessed = convertFileTime(accessTime);
        modified = convertFileTime(writeTime);

        std::cout << "Timestamp check: " << path
                  << "\nCreated: " << created
                  << "\nModified: " << modified
                  << "\nAccessed: " << accessed
                  << "\n";
    }
    else {
        std::cerr << "GetFileTime failed: "
                  << path << " Error: "
                  << GetLastError() << std::endl;
    }

    CloseHandle(file);
}

// SCAN TARGET FOLDER
std::vector<FileMetadata> FileScanner::scanTargetFolder(
    const std::string& pathInput
) {
    std::vector<FileMetadata> indexResults;

    clearLogs();

    try {
        fs::path rootPath(pathInput);

        if (!fs::exists(rootPath) ||
            !fs::is_directory(rootPath)) {
            std::cerr << "Invalid folder path.\n";
            return indexResults;
        }

        std::error_code ec;

        fs::recursive_directory_iterator it(
            rootPath,
            fs::directory_options::skip_permission_denied,
            ec
        );

        fs::recursive_directory_iterator end;

        if (ec) {
            skippedLogs.push_back({
                pathInput,
                ec.message()
            });
            return indexResults;
        }

        while (it != end) {
            fs::directory_entry entry = *it;

            // Generate absolute and normalized path
            std::error_code pathError;

            fs::path normalizedPath =
                fs::absolute(entry.path(), pathError);

            if (pathError) {
                normalizedPath = entry.path();
            }

            normalizedPath = normalizedPath.lexically_normal();

            std::string currentPath = normalizedPath.string();

            std::error_code fileError;

            if (entry.is_regular_file(fileError) && !fileError) {
                try {
                    FileMetadata item{};

                    item.filename =
                        entry.path().filename().string();

                    item.filepath = currentPath;

                    item.extension =
                        entry.path().extension().string();

                    item.fileSize =
                        fs::file_size(entry.path());

                    getWindowsTimestamps(
                        item.filepath,
                        item.createdAt,
                        item.lastModified,
                        item.lastAccessed
                    );

                    item.fileHash =
                        calculateSHA256(item.filepath);

                    indexResults.push_back(item);
                }
                catch (const std::exception& error) {
                    skippedLogs.push_back({
                        currentPath,
                        error.what()
                    });
                }
            }
            else if (fileError) {
                skippedLogs.push_back({
                    currentPath,
                    fileError.message()
                });
            }

            it.increment(ec);

            if (ec) {
                skippedLogs.push_back({
                    currentPath,
                    ec.message()
                });
                ec.clear();
            }
        }
    }
    catch (const std::exception& error) {
        skippedLogs.push_back({
            pathInput,
            error.what()
        });
    }

    return indexResults;
}
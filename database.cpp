#include <iostream>
#include <mysql.h>
#include <string>
#include <vector>
#include "scanner.h"

using namespace std;

// Safely handle special characters in file names and paths
string escapeSQL(MYSQL* conn, const string& value) {
    vector<char> buffer(value.length() * 2 + 1);

    unsigned long len = mysql_real_escape_string(
        conn,
        buffer.data(),
        value.c_str(),
        value.length()
    );

    return string(buffer.data(), len);
}

int main() {
    MYSQL* conn = mysql_init(nullptr);

    if (!mysql_real_connect(conn, "localhost", "root",
        "btech5@", "file_indexer", 3306, nullptr, 0)) {
        cout << "Connection failed: " << mysql_error(conn);
        mysql_close(conn);
        return 1;
    }

    cout << "Connected to MySQL!\n";

    string folderPath;
    cout << "Enter folder path to scan: ";
    getline(cin, folderPath);

    FileScanner scanner;
    vector<FileMetadata> files = scanner.scanTargetFolder(folderPath);

    cout << "\nTotal files found: " << files.size() << endl;

    int inserted = 0;
    int updated = 0;

    for (const auto& file : files) {

        string path = escapeSQL(conn, file.filepath);
        string name = escapeSQL(conn, file.filename);
        string type = escapeSQL(conn, file.extension);
        string hash = escapeSQL(conn, file.fileHash);

        // Check whether this file path already exists
        string checkQuery =
            "SELECT id FROM files WHERE file_path = '" + path + "' LIMIT 1";

        if (mysql_query(conn, checkQuery.c_str())) {
            cout << "Check error: " << mysql_error(conn) << endl;
            continue;
        }

        MYSQL_RES* result = mysql_store_result(conn);

        if (result == nullptr) {
            cout << "Result error: " << mysql_error(conn) << endl;
            continue;
        }

        bool exists = (mysql_num_rows(result) > 0);
        mysql_free_result(result);

        string query;

        if (exists) {
            query =
                "UPDATE files SET "
                "file_name = '" + name + "', "
                "file_type = '" + type + "', "
                "file_size = " + to_string(file.fileSize) + ", "
                "modified_at = " + to_string(file.lastModified) + ", "
                "file_hash = '" + hash + "' "
                "WHERE file_path = '" + path + "'";

            updated++;
        }
        else {
            query =
                "INSERT INTO files "
                "(file_name, file_path, file_type, file_size, modified_at, file_hash) "
                "VALUES ('" + name + "', '" + path + "', '" +
                type + "', " +
                to_string(file.fileSize) + ", " +
                to_string(file.lastModified) + ", '" + hash + "')";

            inserted++;
        }

        if (mysql_query(conn, query.c_str())) {
            cout << "Database error: " << mysql_error(conn) << endl;
        }
    }

    cout << "\nScan completed!";
    cout << "\nNew files inserted: " << inserted;
    cout << "\nExisting files updated: " << updated;
    string searchName;

cout << "\n\nEnter file name to search: ";
getline(cin, searchName);

string safeName = escapeSQL(conn, searchName);

string searchQuery =
    "SELECT file_name, file_path, file_type, file_size, modified_at "
    "FROM files WHERE file_name LIKE '%" + safeName + "%'";

if (mysql_query(conn, searchQuery.c_str()) == 0) {

    MYSQL_RES* result = mysql_store_result(conn);
    MYSQL_ROW row;

    cout << "\nSearch Results:\n";

    while ((row = mysql_fetch_row(result))) {
        cout << "\nFile Name: " << row[0]
             << "\nPath: " << row[1]
             << "\nType: " << row[2]
             << "\nSize: " << row[3] << " bytes"
             << "\nModified: " << row[4]
             << "\n------------------------";
    }

    mysql_free_result(result);

} else {
    cout << "Search error: " << mysql_error(conn);
}
string fileType;

cout << "\n\nEnter file type to filter (example: .pdf): ";
getline(cin, fileType);

string safeType = escapeSQL(conn, fileType);

string filterQuery =
    "SELECT file_name, file_path, file_type, file_size "
    "FROM files WHERE file_type = '" + safeType + "'";

if (mysql_query(conn, filterQuery.c_str()) == 0) {

    MYSQL_RES* result = mysql_store_result(conn);
    MYSQL_ROW row;

    cout << "\nFiltered Files:\n";

    while ((row = mysql_fetch_row(result))) {
        cout << "\nFile Name: " << row[0]
             << "\nPath: " << row[1]
             << "\nType: " << row[2]
             << "\nSize: " << row[3] << " bytes"
             << "\n------------------------";
    }

    mysql_free_result(result);

} else {
    cout << "Filter error: " << mysql_error(conn);
}long long minSize, maxSize;

cout << "\n\nEnter minimum file size (in bytes): ";
cin >> minSize;

cout << "Enter maximum file size (in bytes): ";
cin >> maxSize;

if (minSize < 0 || maxSize < minSize) {
    cout << "Invalid file size range!";
}
else {
    string sizeQuery =
        "SELECT file_name, file_path, file_type, file_size "
        "FROM files WHERE file_size BETWEEN " +
        to_string(minSize) + " AND " + to_string(maxSize);

    if (mysql_query(conn, sizeQuery.c_str()) == 0) {
        MYSQL_RES* result = mysql_store_result(conn);
        MYSQL_ROW row;

        cout << "\nFiles within selected size range:\n";

        while ((row = mysql_fetch_row(result))) {
            cout << "\nFile Name: " << row[0]
                 << "\nPath: " << row[1]
                 << "\nType: " << row[2]
                 << "\nSize: " << row[3] << " bytes"
                 << "\n------------------------";
        }

        mysql_free_result(result);
    }
    else {
        cout << "Size filter error: " << mysql_error(conn);
    }                                                                                                               


    mysql_close(conn);
    return 0;
}
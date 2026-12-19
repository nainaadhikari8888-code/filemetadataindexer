#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <iostream>
#include <string>
#include <vector>
#include <filesystem>
#include <mysql/mysql.h>
#include <algorithm>
#include <cctype>
#include<winsock2.h>

#include <windows.h>
#include <shellapi.h>

#include "httplib.h"
#include "scanner.h"

using namespace std;
namespace fs = std::filesystem;


// DATABASE CONNECTION
MYSQL* connectDatabase() {
    MYSQL* conn = mysql_init(nullptr);

    if (!conn)
        return nullptr;

    if (!mysql_real_connect(
        conn,
        "localhost",
        "root",
        "pswd",
        "file_indexer",
        3306,
        nullptr,
        0
    )) {
        cerr << "Database error: " << mysql_error(conn) << endl;
        mysql_close(conn);
        return nullptr;
    }

    return conn;
}


// SQL ESCAPE
string escapeSQL(MYSQL* conn, const string& value) {
    vector<char> buffer(value.length() * 2 + 1);

    unsigned long len = mysql_real_escape_string(
        conn,
        buffer.data(),
        value.c_str(),
        static_cast<unsigned long>(value.length())
    );

    return string(buffer.data(), len);
}


// JSON ESCAPE
string jsonEscape(const string& value) {
    string output;
    const char* hex = "0123456789abcdef";

    for (unsigned char c : value) {
        switch (c) {
            case '\\': output += "\\\\"; break;
            case '"': output += "\\\""; break;
            case '\b': output += "\\b"; break;
            case '\f': output += "\\f"; break;
            case '\n': output += "\\n"; break;
            case '\r': output += "\\r"; break;
            case '\t': output += "\\t"; break;

            default:
                if (c < 0x20) {
                    output += "\\u00";
                    output += hex[c >> 4];
                    output += hex[c & 0x0F];
                }
                else {
                    output += static_cast<char>(c);
                }
        }
    }

    return output;
}


// NUMERIC INPUT CHECK
bool isNumeric(const string& value) {
    if (value.empty())
        return false;

    return all_of(
        value.begin(),
        value.end(),
        [](unsigned char c) {
            return isdigit(c);
        }
    );
}


// OPEN FILE WITH DEFAULT WINDOWS APPLICATION
bool openFileWithDefaultApp(const string& filePath) {
    try {
        fs::path path(filePath);

        if (!path.is_absolute())
            return false;

        error_code ec;

        if (!fs::exists(path, ec) || ec)
            return false;

        if (!fs::is_regular_file(path, ec) || ec)
            return false;

        string extension = path.extension().string();

        transform(
            extension.begin(),
            extension.end(),
            extension.begin(),
            [](unsigned char c) {
                return static_cast<char>(tolower(c));
            }
        );

        // Allow only common document and image formats
        const vector<string> allowedExtensions = {
            ".pdf",
            ".doc",
            ".docx",
            ".ppt",
            ".pptx",
            ".xls",
            ".xlsx",
            ".txt",
            ".csv",
            ".jpg",
            ".jpeg",
            ".png",
            ".gif",
            ".bmp",
            ".webp",
            ".tif",
            ".tiff"
        };

        if (find(
            allowedExtensions.begin(),
            allowedExtensions.end(),
            extension
        ) == allowedExtensions.end()) {
            return false;
        }

        wstring widePath = path.wstring();

        HINSTANCE result = ShellExecuteW(
            nullptr,
            L"open",
            widePath.c_str(),
            nullptr,
            nullptr,
            SW_SHOWNORMAL
        );

        return reinterpret_cast<INT_PTR>(result) > 32;
    }
    catch (...) {
        return false;
    }
}


// CORS
void addCORS(httplib::Response& res) {
    res.set_header("Access-Control-Allow-Origin", "*");
}


// MAIN
int main() {
    httplib::Server server;


    // HEALTH API
    server.Get("/api/health",
        [](const httplib::Request& req, httplib::Response& res) {
            addCORS(res);

            MYSQL* conn = connectDatabase();

            if (!conn) {
                res.status = 500;
                res.set_content(
                    R"({"status":"error","database":"disconnected"})",
                    "application/json"
                );
                return;
            }

            mysql_close(conn);

            res.set_content(
                R"({"status":"success","database":"connected"})",
                "application/json"
            );
        }
    );


    // TOTAL FILE COUNT
    server.Get("/api/count",
        [](const httplib::Request& req, httplib::Response& res) {
            addCORS(res);

            MYSQL* conn = connectDatabase();

            if (!conn) {
                res.status = 500;
                res.set_content(
                    R"({"error":"Database connection failed"})",
                    "application/json"
                );
                return;
            }

            if (mysql_query(
                conn,
                "SELECT COUNT(DISTINCT file_path) FROM files"
            ) != 0) {
                mysql_close(conn);
                res.status = 500;
                res.set_content(
                    R"({"error":"Count query failed"})",
                    "application/json"
                );
                return;
            }

            MYSQL_RES* result = mysql_store_result(conn);

            if (!result) {
                mysql_close(conn);
                res.status = 500;
                res.set_content(
                    R"({"error":"Could not read count"})",
                    "application/json"
                );
                return;
            }

            MYSQL_ROW row = mysql_fetch_row(result);
            string count = row ? row[0] : "0";

            mysql_free_result(result);
            mysql_close(conn);

            res.set_content(
                "{\"status\":\"success\",\"totalFiles\":" + count + "}",
                "application/json"
            );
        }
    );


    // CORS OPTIONS
    server.Options(R"(.*)",
        [](const httplib::Request& req, httplib::Response& res) {
            addCORS(res);

            res.set_header(
                "Access-Control-Allow-Methods",
                "GET, POST, OPTIONS"
            );

            res.set_header(
                "Access-Control-Allow-Headers",
                "Content-Type"
            );
        }
    );


    // SCAN API
    server.Post("/api/scan",
        [](const httplib::Request& req, httplib::Response& res) {
            addCORS(res);

            if (!req.has_param("folderPath")) {
                res.status = 400;
                res.set_content(
                    R"({"error":"Folder path is missing"})",
                    "application/json"
                );
                return;
            }

            string folderPath = req.get_param_value("folderPath");

            if (!fs::exists(folderPath) ||
                !fs::is_directory(folderPath)) {
                res.status = 400;
                res.set_content(
                    R"({"error":"Invalid folder path"})",
                    "application/json"
                );
                return;
            }

            MYSQL* conn = connectDatabase();

            if (!conn) {
                res.status = 500;
                res.set_content(
                    R"({"error":"Database connection failed"})",
                    "application/json"
                );
                return;
            }

            FileScanner scanner;
            vector<FileMetadata> files =
                scanner.scanTargetFolder(folderPath);

            int inserted = 0;
            int updated = 0;

            for (const auto& file : files) {
                string name = escapeSQL(conn, file.filename);
                string path = escapeSQL(conn, file.filepath);
                string type = escapeSQL(conn, file.extension);
                string hash = escapeSQL(conn, file.fileHash);

                string checkQuery =
                    "SELECT id FROM files WHERE file_path='" + path +
                    "' ORDER BY id DESC LIMIT 1";

                if (mysql_query(conn, checkQuery.c_str()) != 0) {
                    cerr << mysql_error(conn) << endl;
                    continue;
                }

                MYSQL_RES* result = mysql_store_result(conn);

                if (!result) {
                    cerr << mysql_error(conn) << endl;
                    continue;
                }

                MYSQL_ROW existingRow = mysql_fetch_row(result);
                bool exists = existingRow != nullptr;

                string existingId = exists ? existingRow[0] : "";

                mysql_free_result(result);

                string query;

                if (exists) {
                    query =
                        "UPDATE files SET "
                        "file_name='" + name +
                        "', file_type='" + type +
                        "', file_size=" + to_string(file.fileSize) +
                        ", created_at=" + to_string(file.createdAt) +
                        ", modified_at=" + to_string(file.lastModified) +
                        ", accessed_at=" + to_string(file.lastAccessed) +
                        ", file_hash='" + hash +
                        "' WHERE id=" + existingId;
                }
                else {
                    query =
                        "INSERT INTO files "
                        "(file_name,file_path,file_type,file_size,"
                        "created_at,modified_at,accessed_at,file_hash) "
                        "VALUES ('" + name + "','" + path + "','" +
                        type + "'," + to_string(file.fileSize) + "," +
                        to_string(file.createdAt) + "," +
                        to_string(file.lastModified) + "," +
                        to_string(file.lastAccessed) + ",'" +
                        hash + "')";
                }

                if (mysql_query(conn, query.c_str()) == 0) {
                    if (exists)
                        updated++;
                    else
                        inserted++;
                }
                else {
                    cerr << "Save error: "
                         << mysql_error(conn) << endl;
                }
            }

            int skipped =
                static_cast<int>(scanner.getSkippedCount());

            mysql_close(conn);

            string response =
                "{\"status\":\"success\",\"totalScanned\":" +
                to_string(files.size()) +
                ",\"inserted\":" + to_string(inserted) +
                ",\"updated\":" + to_string(updated) +
                ",\"skipped\":" + to_string(skipped) + "}";

            res.set_content(response, "application/json");
        }
    );


    // SEARCH API
    server.Get("/api/search",
        [](const httplib::Request& req, httplib::Response& res) {
            addCORS(res);

            MYSQL* conn = connectDatabase();

            if (!conn) {
                res.status = 500;
                res.set_content(
                    R"({"error":"Database connection failed"})",
                    "application/json"
                );
                return;
            }

            string filename = "";
            string fileType = "";
            string minSize = "";
            string maxSize = "";

            if (req.has_param("filename"))
                filename = req.get_param_value("filename");

            if (req.has_param("fileType"))
                fileType = req.get_param_value("fileType");

            if (req.has_param("minSize"))
                minSize = req.get_param_value("minSize");

            if (req.has_param("maxSize"))
                maxSize = req.get_param_value("maxSize");

            if ((!minSize.empty() && !isNumeric(minSize)) ||
                (!maxSize.empty() && !isNumeric(maxSize))) {
                mysql_close(conn);
                res.status = 400;
                res.set_content(
                    R"({"error":"Invalid file size filter"})",
                    "application/json"
                );
                return;
            }

            string query =
                "SELECT f.file_name,f.file_path,f.file_type,f.file_size,"
                "f.modified_at,f.created_at,f.accessed_at,f.file_hash "
                "FROM files f "
                "INNER JOIN ("
                "SELECT file_path, MAX(id) AS latest_id "
                "FROM files GROUP BY file_path"
                ") latest ON f.id=latest.latest_id "
                "WHERE 1=1";

            if (!filename.empty()) {
                query += " AND f.file_name LIKE '%" +
                    escapeSQL(conn, filename) + "%'";
            }

            if (!fileType.empty()) {
                query += " AND f.file_type='" +
                    escapeSQL(conn, fileType) + "'";
            }

            if (!minSize.empty())
                query += " AND f.file_size >= " + minSize;

            if (!maxSize.empty())
                query += " AND f.file_size <= " + maxSize;

            if (mysql_query(conn, query.c_str()) != 0) {
                cerr << "Search error: "
                     << mysql_error(conn) << endl;

                mysql_close(conn);
                res.status = 500;
                res.set_content(
                    R"({"error":"Search query failed"})",
                    "application/json"
                );
                return;
            }

            MYSQL_RES* result = mysql_store_result(conn);

            if (!result) {
                mysql_close(conn);
                res.status = 500;
                res.set_content(
                    R"({"error":"Could not read search results"})",
                    "application/json"
                );
                return;
            }

            string json = R"({"results":[)";
            MYSQL_ROW row;
            bool first = true;

            const char* keys[] = {
                "fileName",
                "filePath",
                "extension",
                "fileSize",
                "modified",
                "createdAt",
                "accessedAt",
                "fileHash"
            };

            while ((row = mysql_fetch_row(result))) {
                if (!first)
                    json += ",";

                first = false;
                json += "{";

                for (int i = 0; i < 8; i++) {
                    if (i > 0)
                        json += ",";

                    json += "\"";
                    json += keys[i];
                    json += "\":";

                    if (!row[i]) {
                        json += "null";
                    }
                    else if (i >= 3 && i <= 6) {
                        json += row[i];
                    }
                    else {
                        json += "\"";
                        json += jsonEscape(row[i]);
                        json += "\"";
                    }
                }

                json += "}";
            }

            json += "]}";

            mysql_free_result(result);
            mysql_close(conn);

            res.set_content(json, "application/json");
        }
    );


    // OPEN FILE API
    server.Post("/api/open",
        [](const httplib::Request& req, httplib::Response& res) {
            addCORS(res);

            if (!req.has_param("filePath")) {
                res.status = 400;
                res.set_content(
                    R"({"error":"File path is missing"})",
                    "application/json"
                );
                return;
            }

            string filePath = req.get_param_value("filePath");

            if (filePath.empty() || filePath.length() > 1024) {
                res.status = 400;
                res.set_content(
                    R"({"error":"Invalid file path"})",
                    "application/json"
                );
                return;
            }

            MYSQL* conn = connectDatabase();

            if (!conn) {
                res.status = 500;
                res.set_content(
                    R"({"error":"Database connection failed"})",
                    "application/json"
                );
                return;
            }

            // Verify that the requested file is indexed
            string safePath = escapeSQL(conn, filePath);

            string query =
                "SELECT id FROM files WHERE file_path='" +
                safePath + "' LIMIT 1";

            if (mysql_query(conn, query.c_str()) != 0) {
                mysql_close(conn);

                res.status = 500;
                res.set_content(
                    R"({"error":"File verification failed"})",
                    "application/json"
                );
                return;
            }

            MYSQL_RES* result = mysql_store_result(conn);

            if (!result) {
                mysql_close(conn);

                res.status = 500;
                res.set_content(
                    R"({"error":"Could not verify file"})",
                    "application/json"
                );
                return;
            }

            MYSQL_ROW row = mysql_fetch_row(result);
            bool indexed = row != nullptr;

            mysql_free_result(result);
            mysql_close(conn);

            if (!indexed) {
                res.status = 404;
                res.set_content(
                    R"({"error":"File is not indexed"})",
                    "application/json"
                );
                return;
            }

            if (!openFileWithDefaultApp(filePath)) {
                res.status = 400;
                res.set_content(
                    R"({"error":"File cannot be opened or file type is not supported"})",
                    "application/json"
                );
                return;
            }

            res.set_content(
                R"({"status":"success","message":"File opened successfully"})",
                "application/json"
            );
        }
    );


    // START SERVER
    cout << "C++ Backend running at http://localhost:8080" << endl;

    server.listen("127.0.0.1", 8080);

    return 0;
}
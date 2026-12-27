
#include "crow.h"
#include <sqlite3.h>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <iostream>
#include <unordered_map>
#include <cctype>
#include <filesystem>

// ========================================
// 파일 경로
// ========================================

const std::string DB_PATH = "/var/data/poems.db";

// ========================================
// 파일 읽기
// ========================================

std::string read_file(const std::string& path) {
    std::ifstream file(path, std::ios::binary);

    if (!file) {
        return "";
    }

    std::ostringstream buffer;
    buffer << file.rdbuf();

    return buffer.str();
}

// ========================================
// HTML 특수문자 처리
// ========================================

std::string escape_html(const std::string& value) {
    std::string result;

    for (char c : value) {
        switch (c) {
        case '&':  result += "&amp;"; break;
        case '<':  result += "&lt;"; break;
        case '>':  result += "&gt;"; break;
        case '"':  result += "&quot;"; break;
        case '\'': result += "&#39;"; break;
        default:   result += c; break;
        }
    }

    return result;
}

// ========================================
// SQLite 문자열 가져오기
// ========================================

std::string column_text(sqlite3_stmt* stmt, int index) {
    const unsigned char* value = sqlite3_column_text(stmt, index);

    if (!value) {
        return "";
    }

    return reinterpret_cast<const char*>(value);
}

// ========================================
// HTML 표시 영역 교체
// ========================================

void replace_marker(
    std::string& html,
    const std::string& marker,
    const std::string& value
) {
    size_t pos = html.find(marker);

    if (pos != std::string::npos) {
        html.replace(pos, marker.size(), value);
    }
}

// ========================================
// HTML 폼 데이터 디코딩
// ========================================

std::string decode_form(const std::string& value) {
    std::string result;

    for (size_t i = 0; i < value.size(); ++i) {
        if (value[i] == '+') {
            result += ' ';
        }
        else if (
            value[i] == '%' &&
            i + 2 < value.size() &&
            std::isxdigit(static_cast<unsigned char>(value[i + 1])) &&
            std::isxdigit(static_cast<unsigned char>(value[i + 2]))
        ) {
            result += static_cast<char>(
                std::stoi(value.substr(i + 1, 2), nullptr, 16)
            );

            i += 2;
        }
        else {
            result += value[i];
        }
    }

    return result;
}

// ========================================
// 폼 데이터 분석
// ========================================

std::unordered_map<std::string, std::string>
parse_form(const std::string& body) {
    std::unordered_map<std::string, std::string> fields;

    std::istringstream stream(body);
    std::string part;

    while (std::getline(stream, part, '&')) {
        size_t pos = part.find('=');

        if (pos != std::string::npos) {
            std::string key = decode_form(part.substr(0, pos));
            std::string value = decode_form(part.substr(pos + 1));

            fields[key] = value;
        }
    }

    return fields;
}

// ========================================
// 데이터베이스 연결
// ========================================

sqlite3* open_database() {
    sqlite3* db = nullptr;

    if (sqlite3_open(DB_PATH.c_str(), &db) != SQLITE_OK) {
        std::cerr << "DB 연결 실패: "
                  << (db ? sqlite3_errmsg(db) : "unknown")
                  << std::endl;

        if (db) {
            sqlite3_close(db);
        }

        return nullptr;
    }

    return db;
}

// ========================================
// HTML 응답 생성
// ========================================

crow::response html_response(const std::string& html) {
    crow::response res(html);
    res.set_header("Content-Type", "text/html; charset=utf-8");

    return res;
}

// ========================================
// 메인 함수
// ========================================

int main() {
    crow::SimpleApp app;

    // ------------------------------------
    // 데이터베이스 디렉터리 확인
    // ------------------------------------

    try {
        std::filesystem::create_directories("/var/data");
    }
    catch (const std::exception& e) {
        std::cerr << "DB 디렉터리 생성 실패: "
                  << e.what() << std::endl;
        return 1;
    }

    // ------------------------------------
    // 기존 DB가 없으면 초기 DB 복사
    // ------------------------------------

    if (!std::filesystem::exists(DB_PATH)) {
        std::ifstream source("poems.db", std::ios::binary);

        if (source) {
            std::ofstream destination(
                DB_PATH,
                std::ios::binary
            );

            destination << source.rdbuf();
        }
    }

    // ------------------------------------
    // 데이터베이스 초기화
    // ------------------------------------

    sqlite3* db = open_database();

    if (!db) {
        return 1;
    }

    const char* create_sql = R"(
        CREATE TABLE IF NOT EXISTS poems (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            title TEXT NOT NULL,
            author TEXT NOT NULL,
            content TEXT NOT NULL
        );
    )";

    char* error_message = nullptr;

    if (sqlite3_exec(
        db,
        create_sql,
        nullptr,
        nullptr,
        &error_message
    ) != SQLITE_OK) {

        std::cerr << "테이블 생성 실패: "
                  << error_message << std::endl;

        sqlite3_free(error_message);
        sqlite3_close(db);

        return 1;
    }

    sqlite3_close(db);

    std::cout << "SQLite 초기화 완료" << std::endl;

    // ====================================
    // 메인 페이지
    // ====================================

    CROW_ROUTE(app, "/")([]() {
        std::string html = read_file("index.html");

        if (html.empty()) {
            return crow::response(404, "index.html not found");
        }

        sqlite3* db = open_database();

        if (!db) {
            return crow::response(500, "DB open failed");
        }

        sqlite3_stmt* stmt = nullptr;

        const char* sql =
            "SELECT id, title, author FROM poems "
            "ORDER BY id DESC LIMIT 6";

        if (sqlite3_prepare_v2(
            db, sql, -1, &stmt, nullptr
        ) != SQLITE_OK) {
            std::string error = sqlite3_errmsg(db);
            sqlite3_close(db);

            return crow::response(500, error);
        }

        std::string cards = "<div class=\"poem-grid\">";

        int status;

        while ((status = sqlite3_step(stmt)) == SQLITE_ROW) {
            int id = sqlite3_column_int(stmt, 0);

            std::string title =
                escape_html(column_text(stmt, 1));

            std::string author =
                escape_html(column_text(stmt, 2));

            cards += "<a class=\"poem-card\" href=\"/poem/";
            cards += std::to_string(id);
            cards += "\">";

            cards += "<h3>" + title + "</h3>";
            cards += "<p>" + author + "</p>";

            cards += "</a>";
        }

        sqlite3_finalize(stmt);
        sqlite3_close(db);

        if (status != SQLITE_DONE) {
            return crow::response(500, "시 목록을 읽지 못했습니다.");
        }

        cards += "</div>";

        if (cards == "<div class=\"poem-grid\"></div>") {
            cards = "<p>아직 등록된 시가 없습니다.</p>";
        }

        replace_marker(html, "<!-- POEM_CARDS -->", cards);

        return html_response(html);
    });

    // ====================================
    // CSS
    // ====================================

    CROW_ROUTE(app, "/css")([]() {
        std::string css = read_file("style.css");

        if (css.empty()) {
            return crow::response(404, "style.css not found");
        }

        crow::response res(css);
        res.set_header("Content-Type", "text/css; charset=utf-8");

        return res;
    });

    // ====================================
    // 시 상세 페이지
    // ====================================

    CROW_ROUTE(app, "/poem/<int>")([](int id) {
        std::string html = read_file("poems.html");

        if (html.empty()) {
            return crow::response(404, "poems.html not found");
        }

        sqlite3* db = open_database();

        if (!db) {
            return crow::response(500, "DB open failed");
        }

        sqlite3_stmt* stmt = nullptr;

        const char* sql =
            "SELECT title, author, content FROM poems WHERE id = ?";

        if (sqlite3_prepare_v2(
            db, sql, -1, &stmt, nullptr
        ) != SQLITE_OK) {
            std::string error = sqlite3_errmsg(db);
            sqlite3_close(db);

            return crow::response(500, error);
        }

        sqlite3_bind_int(stmt, 1, id);

        int status = sqlite3_step(stmt);

        if (status != SQLITE_ROW) {
            sqlite3_finalize(stmt);
            sqlite3_close(db);

            if (status == SQLITE_DONE) {
                return crow::response(404, "시를 찾을 수 없습니다.");
            }

            return crow::response(500, "시를 읽지 못했습니다.");
        }

        std::string title =
            escape_html(column_text(stmt, 0));

        std::string author =
            escape_html(column_text(stmt, 1));

        std::string content =
            escape_html(column_text(stmt, 2));

        sqlite3_finalize(stmt);
        sqlite3_close(db);

        replace_marker(html, "<!-- TITLE -->", title);
        replace_marker(html, "<!-- AUTHOR -->", author);
        replace_marker(html, "<!-- CONTENT -->", content);

        return html_response(html);
    });

    // ====================================
    // 시 목록 페이지
    // ====================================

    CROW_ROUTE(app, "/poems")([]() {
        std::string html = read_file("poems.html");

        if (html.empty()) {
            return crow::response(404, "poems.html not found");
        }

        sqlite3* db = open_database();

        if (!db) {
            return crow::response(500, "DB open failed");
        }

        sqlite3_stmt* stmt = nullptr;

        const char* sql =
            "SELECT id, title, author FROM poems ORDER BY id DESC";

        if (sqlite3_prepare_v2(
            db, sql, -1, &stmt, nullptr
        ) != SQLITE_OK) {
            std::string error = sqlite3_errmsg(db);
            sqlite3_close(db);

            return crow::response(500, error);
        }

        std::string cards = "<div class=\"poem-grid\">";

        int status;

        while ((status = sqlite3_step(stmt)) == SQLITE_ROW) {
            int id = sqlite3_column_int(stmt, 0);

            std::string title =
                escape_html(column_text(stmt, 1));

            std::string author =
                escape_html(column_text(stmt, 2));

            cards += "<a class=\"poem-card\" href=\"/poem/";
            cards += std::to_string(id);
            cards += "\">";

            cards += "<h2>" + title + "</h2>";
            cards += "<p>" + author + "</p>";
            cards += "<span>시 감상하기</span>";

            cards += "</a>";
        }

        sqlite3_finalize(stmt);
        sqlite3_close(db);

        if (status != SQLITE_DONE) {
            return crow::response(500, "시 목록을 읽지 못했습니다.");
        }

        cards += "</div>";

        if (cards == "<div class=\"poem-grid\"></div>") {
            cards = "<p>등록된 시가 없습니다.</p>";
        }

        replace_marker(html, "<!-- POEM_LIST -->", cards);

        return html_response(html);
    });

    // ====================================
    // 시 작성 페이지
    // ====================================

    CROW_ROUTE(app, "/write").methods(crow::HTTPMethod::GET)
    ([]() {
        std::string html = read_file("write.html");

        if (html.empty()) {
            return crow::response(404, "write.html not found");
        }

        return html_response(html);
    });

    // ====================================
    // 시 저장
    // ====================================

    CROW_ROUTE(app, "/write").methods(crow::HTTPMethod::POST)
    ([](const crow::request& req) {
        auto fields = parse_form(req.body);

        if (
            fields["title"].empty() ||
            fields["author"].empty() ||
            fields["content"].empty()
        ) {
            return crow::response(400, "빈 입력란이 있습니다.");
        }

        sqlite3* db = open_database();

        if (!db) {
            return crow::response(500, "DB open failed");
        }

        sqlite3_stmt* stmt = nullptr;

        const char* sql =
            "INSERT INTO poems (title, author, content) "
            "VALUES (?, ?, ?)";

        if (sqlite3_prepare_v2(
            db, sql, -1, &stmt, nullptr
        ) != SQLITE_OK) {
            std::string error = sqlite3_errmsg(db);
            sqlite3_close(db);

            return crow::response(500, error);
        }

        sqlite3_bind_text(
            stmt, 1, fields["title"].c_str(), -1, SQLITE_TRANSIENT
        );

        sqlite3_bind_text(
            stmt, 2, fields["author"].c_str(), -1, SQLITE_TRANSIENT
        );

        sqlite3_bind_text(
            stmt, 3, fields["content"].c_str(), -1, SQLITE_TRANSIENT
        );

        int result = sqlite3_step(stmt);

        std::string error = sqlite3_errmsg(db);

        sqlite3_finalize(stmt);
        sqlite3_close(db);

        if (result != SQLITE_DONE) {
            return crow::response(500, error);
        }

        crow::response res(303);
        res.set_header("Location", "/poems");

        return res;
    });

    // ====================================
    // Render 서버 실행
    // ====================================

    std::cout << "시의 바다 서버 실행" << std::endl;

    int port = 10000;

    const char* env_port = std::getenv("PORT");

    if (env_port != nullptr) {
        try {
            port = std::stoi(env_port);

            if (port < 1 || port > 65535) {
                std::cerr << "잘못된 PORT입니다." << std::endl;
                return 1;
            }
        }
        catch (...) {
            std::cerr << "PORT 환경변수가 올바르지 않습니다."
                      << std::endl;
            return 1;
        }
    }

    std::cout << "Port: " << port << std::endl;

    app.bindaddr("0.0.0.0")
       .port(port)
       .run();

    return 0;
}

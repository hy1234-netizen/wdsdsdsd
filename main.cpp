
#include "crow.h"
#include <libpq-fe.h>

#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <iostream>
#include <unordered_map>
#include <cctype>
#include <vector>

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
// HTML 영역 교체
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
// 폼 데이터 디코딩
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
            std::isxdigit(
                static_cast<unsigned char>(value[i + 1])
            ) &&
            std::isxdigit(
                static_cast<unsigned char>(value[i + 2])
            )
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
            std::string key =
                decode_form(part.substr(0, pos));

            std::string value =
                decode_form(part.substr(pos + 1));

            fields[key] = value;
        }
    }

    return fields;
}

// ========================================
// PostgreSQL 연결
// ========================================

PGconn* open_database() {
    const char* database_url =
        std::getenv("DATABASE_URL");

    if (!database_url || std::string(database_url).empty()) {
        std::cerr << "DATABASE_URL 환경변수가 없습니다."
                  << std::endl;

        return nullptr;
    }

    PGconn* db = PQconnectdb(database_url);

    if (PQstatus(db) != CONNECTION_OK) {
        std::cerr << "DB 연결 실패: "
                  << PQerrorMessage(db)
                  << std::endl;

        PQfinish(db);
        return nullptr;
    }

    return db;
}

// ========================================
// HTML 응답
// ========================================

crow::response html_response(const std::string& html) {
    crow::response res(html);

    res.set_header(
        "Content-Type",
        "text/html; charset=utf-8"
    );

    return res;
}


// ========================================
// 데이터베이스 초기화
// ========================================

bool initialize_database() {
    PGconn* db = open_database();

    if (!db) {
        return false;
    }

    const char* sql = R"(
        CREATE TABLE IF NOT EXISTS public.poems (
            id SERIAL PRIMARY KEY,
            title TEXT NOT NULL,
            author TEXT NOT NULL,
            content TEXT NOT NULL,
            created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP
        );
    )";

    PGresult* result = PQexec(db, sql);

    bool success =
        PQresultStatus(result) == PGRES_COMMAND_OK;

    if (!success) {
        std::cerr << "테이블 생성 실패: "
                  << PQerrorMessage(db)
                  << std::endl;
    }

    PQclear(result);
    PQfinish(db);

    return success;
}


// ========================================
// 메인 함수
// ========================================

int main() {
    crow::SimpleApp app;

    // ------------------------------------
    // DB 초기화
    // ------------------------------------

    if (!initialize_database()) {
        std::cerr << "데이터베이스 초기화 실패"
                  << std::endl;

        return 1;
    }

    std::cout << "PostgreSQL 연결 완료" << std::endl;

    // ====================================
    // 메인 페이지
    // ====================================

    CROW_ROUTE(app, "/")([]() {
        std::string html = read_file("index.html");

        if (html.empty()) {
            return crow::response(
                404, "index.html not found"
            );
        }

        PGconn* db = open_database();

        if (!db) {
            return crow::response(
                500, "DB open failed"
            );
        }

        const char* sql =
            "SELECT id, title, author "
            "FROM poems ORDER BY id DESC LIMIT 6";

        PGresult* result = PQexec(db, sql);

        if (PQresultStatus(result) != PGRES_TUPLES_OK) {
            PQclear(result);
            PQfinish(db);

            return crow::response(
                500, "시 목록을 읽지 못했습니다."
            );
        }

        std::string cards = "<div class=\"poem-grid\">";

        int count = PQntuples(result);

        for (int i = 0; i < count; ++i) {
            std::string id = PQgetvalue(result, i, 0);
            std::string title =
                escape_html(PQgetvalue(result, i, 1));
            std::string author =
                escape_html(PQgetvalue(result, i, 2));

            cards += "<a class=\"poem-card\" href=\"/poem/";
            cards += id;
            cards += "\">";

            cards += "<h3>" + title + "</h3>";
            cards += "<p>" + author + "</p>";
            cards += "</a>";
        }

        PQclear(result);
        PQfinish(db);

        cards += "</div>";

        if (count == 0) {
            cards = "<p>아직 등록된 시가 없습니다.</p>";
        }

        replace_marker(
            html,
            "<!-- POEM_CARDS -->",
            cards
        );

        return html_response(html);
    });

    // ====================================
    // CSS
    // ====================================

    CROW_ROUTE(app, "/css")([]() {
        std::string css = read_file("style.css");

        if (css.empty()) {
            return crow::response(
                404, "style.css not found"
            );
        }

        crow::response res(css);

        res.set_header(
            "Content-Type",
            "text/css; charset=utf-8"
        );

        return res;
    });

    // ====================================
    // 시 상세 페이지
    // ====================================

    CROW_ROUTE(app, "/poem/<int>")([](int id) {
        std::string html = read_file("poems.html");

        if (html.empty()) {
            return crow::response(
                404, "poems.html not found"
            );
        }

        PGconn* db = open_database();

        if (!db) {
            return crow::response(
                500, "DB open failed"
            );
        }

        std::string id_text = std::to_string(id);

        const char* params[] = {
            id_text.c_str()
        };

        PGresult* result = PQexecParams(
            db,
            "SELECT title, author, content "
            "FROM poems WHERE id = $1",
            1,
            nullptr,
            params,
            nullptr,
            nullptr,
            0
        );

        if (PQresultStatus(result) != PGRES_TUPLES_OK) {
            PQclear(result);
            PQfinish(db);

            return crow::response(
                500, "시를 읽지 못했습니다."
            );
        }

        if (PQntuples(result) == 0) {
            PQclear(result);
            PQfinish(db);

            return crow::response(
                404, "시를 찾을 수 없습니다."
            );
        }

        std::string title =
            escape_html(PQgetvalue(result, 0, 0));

        std::string author =
            escape_html(PQgetvalue(result, 0, 1));

        std::string content =
            escape_html(PQgetvalue(result, 0, 2));

        PQclear(result);
        PQfinish(db);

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
            return crow::response(
                404, "poems.html not found"
            );
        }

        PGconn* db = open_database();

        if (!db) {
            return crow::response(
                500, "DB open failed"
            );
        }

        PGresult* result = PQexec(
            db,
            "SELECT id, title, author "
            "FROM poems ORDER BY id DESC"
        );

        if (PQresultStatus(result) != PGRES_TUPLES_OK) {
            PQclear(result);
            PQfinish(db);

            return crow::response(
                500, "시 목록을 읽지 못했습니다."
            );
        }

        std::string cards = "<div class=\"poem-grid\">";

        int count = PQntuples(result);

        for (int i = 0; i < count; ++i) {
            std::string id = PQgetvalue(result, i, 0);

            std::string title =
                escape_html(PQgetvalue(result, i, 1));

            std::string author =
                escape_html(PQgetvalue(result, i, 2));

            cards += "<a class=\"poem-card\" href=\"/poem/";
            cards += id;
            cards += "\">";

            cards += "<h2>" + title + "</h2>";
            cards += "<p>" + author + "</p>";
            cards += "<span>시 감상하기</span>";

            cards += "</a>";
        }

        PQclear(result);
        PQfinish(db);

        cards += "</div>";

        if (count == 0) {
            cards = "<p>등록된 시가 없습니다.</p>";
        }

        replace_marker(
            html,
            "<!-- POEM_LIST -->",
            cards
        );

        return html_response(html);
    });

    // ====================================
    // 시 작성 페이지
    // ====================================

    CROW_ROUTE(app, "/write")
        .methods(crow::HTTPMethod::GET)
    ([]() {
        std::string html = read_file("write.html");

        if (html.empty()) {
            return crow::response(
                404, "write.html not found"
            );
        }

        return html_response(html);
    });

    // ====================================
    // 시 저장
    // ====================================

    CROW_ROUTE(app, "/write")
        .methods(crow::HTTPMethod::POST)
    ([](const crow::request& req) {
        auto fields = parse_form(req.body);

        if (
            fields["title"].empty() ||
            fields["author"].empty() ||
            fields["content"].empty()
        ) {
            return crow::response(
                400, "빈 입력란이 있습니다."
            );
        }

        PGconn* db = open_database();

        if (!db) {
            return crow::response(
                500, "DB open failed"
            );
        }

        const char* params[] = {
            fields["title"].c_str(),
            fields["author"].c_str(),
            fields["content"].c_str()
        };

        PGresult* result = PQexecParams(
            db,
            "INSERT INTO poems (title, author, content) "
            "VALUES ($1, $2, $3)",
            3,
            nullptr,
            params,
            nullptr,
            nullptr,
            0
        );

        bool success =
            PQresultStatus(result) == PGRES_COMMAND_OK;

        if (!success) {
            std::cerr << "시 저장 실패: "
                      << PQerrorMessage(db)
                      << std::endl;
        }

        PQclear(result);
        PQfinish(db);

        if (!success) {
            return crow::response(
                500, "시 저장에 실패했습니다."
            );
        }

        crow::response res(303);
        res.set_header("Location", "/poems");

        return res;
    });

    // ====================================
    // 서버 실행
    // ====================================

    int port = 10000;

    const char* env_port = std::getenv("PORT");

    if (env_port != nullptr) {
        try {
            port = std::stoi(env_port);
        }
        catch (...) {
            std::cerr << "PORT 설정 오류" << std::endl;
            return 1;
        }
    }

    if (port < 1 || port > 65535) {
        std::cerr << "잘못된 PORT입니다." << std::endl;
        return 1;
    }

    std::cout << "시의 바다 서버 실행" << std::endl;
    std::cout << "Port: " << port << std::endl;

    app.bindaddr("0.0.0.0")
       .port(port)
       .run();

    return 0;
}

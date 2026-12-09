/* HTML → OML, then the same parser the watch uses.
   From the repo root:
     c++ -std=c++17 -O1 -g -Wall -Wextra -fsanitize=address,undefined \
        -fno-sanitize-recover=all -Ihardware/drivers/lcd/fb/host_test/stubs -I. \
        -Ihardware/drivers/lcd/fb \
        os_code/applications/_deprecated/browser/host_test/test_html_oml.cpp \
        os_code/applications/_deprecated/browser/html_to_mwenv.cpp \
        hardware/drivers/lcd/fb/fb_oml.cpp hardware/drivers/lcd/fb/fb_block.c \
        -o /tmp/html_oml_test && /tmp/html_oml_test
*/
#include "os_code/applications/_deprecated/browser/html_to_mwenv.hpp"
#include "hardware/drivers/lcd/fb/fb_oml.h"
#include "hardware/drivers/lcd/fb/fb_block.h"

#include <stdio.h>
#include <string.h>
#include <string>

int host_log_errors = 0;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)

static bool parse_ok(const std::string& oml, std::string* text_out) {
    uint8_t buf[8192];
    size_t n = 0;
    int el = 0, ec = 0, np = 0;
    fb_oml_para_t paras[FB_OML_MAX_PARAS];
    esp_err_t e = fb_oml_parse(oml.c_str(), oml.size(), nullptr,
                               buf, sizeof buf, &n,
                               paras, FB_OML_MAX_PARAS, &np,
                               nullptr, 0, nullptr,
                               nullptr, &el, &ec);
    if (e != ESP_OK) {
        printf("  parse %s at %d:%d\n  %s\n", esp_err_to_name(e), el, ec, oml.c_str());
        return false;
    }
    if (text_out) {
        text_out->clear();
        for (int pi = 0; pi < np; ++pi) {
            fb_block_cursor_t c;
            if (fb_block_open(&c, buf + paras[pi].off, paras[pi].len) != ESP_OK)
                return false;
            fb_block_seg_t s;
            while (fb_block_next(&c, &s) == ESP_OK) {
                if (s.is_text) text_out->append((const char*)s.text, s.text_len);
            }
        }
    }
    return n > 0 && np >= 1;
}

static void check_page(const char* html, const char* needle) {
    HtmlDoc d = html_to_mwenv(html);
    CHECK(d.ok);
    CHECK(d.markup.find("<|") == std::string::npos);
    CHECK(d.markup.find("<text") != std::string::npos);
    std::string text;
    CHECK(parse_ok(d.markup, &text));
    if (needle) CHECK(text.find(needle) != std::string::npos);
}

int main() {
    check_page("<p>Hello <b>there</b></p>", "Hello");
    check_page("<h1>Title</h1><p>Body &amp; more</p>", "Title");
    {
        HtmlDoc d = html_to_mwenv("<p>a &lt; b &amp; c</p>");
        std::string text;
        CHECK(parse_ok(d.markup, &text));
        CHECK(text.find("a < b & c") != std::string::npos);
    }
    {
        HtmlDoc d = html_to_mwenv(
            "<html><head><title>Home</title></head><body>"
            "<h1>rShell Browser</h1>"
            "<p>Pages via <code>html_to_mwenv</code>.</p><hr>"
            "<ul><li><a href=\"about:home\">Home</a></li>"
            "<li><a href=\"about:help\">Help</a></li></ul>"
            "<p style=\"color:#888\">grey note</p>"
            "<script>alert(1)</script>"
            "</body></html>");
        CHECK(d.ok);
        CHECK(d.title == "Home");
        CHECK(d.links.size() == 2);
        CHECK(d.markup.find("alert") == std::string::npos);
        CHECK(d.markup.find("<a") == std::string::npos);
        CHECK(d.markup.find("<ul") == std::string::npos);
        std::string text;
        CHECK(parse_ok(d.markup, &text));
        CHECK(text.find("Home") != std::string::npos);
        CHECK(text.find("[1]") != std::string::npos);
        CHECK(text.find("[2]") != std::string::npos);
    }
    {
        std::string oml = plain_to_mwenv("one\ntwo <three>", 15);
        std::string text;
        CHECK(parse_ok(oml, &text));
        CHECK(text.find("one") != std::string::npos);
        CHECK(text.find("two <three>") != std::string::npos);
    }
    {
        std::string html = "<body>";
        for (int i = 0; i < 30; ++i) html += "<p>row</p>";
        html += "</body>";
        HtmlDoc d = html_to_mwenv(html);
        CHECK(parse_ok(d.markup, nullptr));
    }

    if (failures) {
        printf("%d failed\n", failures);
        return 1;
    }
    printf("html to oml: ok\n");
    return 0;
}

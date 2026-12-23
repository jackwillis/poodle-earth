// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 Jack Willis
// The X11 map labels take their family from the role table: the first family the server lists, one
// family for the plain, bold and 10-pixel faces. The expected answer is worked out from the server
// itself, so the test holds on any X server, with or without a Helvetica core font.
#include "check.hpp"
#include "globe/font_roles.hpp"
#include "xlfd.hpp"
#include <X11/Xlib.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <sys/wait.h>
#include <unistd.h>
using namespace globe;

static bool server_has(Display* d, std::string_view family, bool bold, int pixels) {
    int n = 0;
    const std::string pattern = xlfd_pattern(family, bold, pixels);
    char** names = XListFonts(d, pattern.c_str(), 1, &n);
    if (names)
        XFreeFontNames(names);
    return n > 0;
}

static std::string field(const std::string& json, const char* key) {
    const auto at = json.find(std::string("\"") + key + "\": ");
    if (at == std::string::npos)
        return "<missing>";
    auto begin = at + std::strlen(key) + 4;
    if (json[begin] == '"') {
        const auto end = json.find('"', begin + 1);
        return json.substr(begin + 1, end - begin - 1);
    }
    const auto end = json.find_first_of(",\n", begin);
    return json.substr(begin, end - begin);
}

int main(int argc, char** argv) {
    if (argc != 3)
        return 2;
    Display* d = XOpenDisplay(nullptr);
    if (!d)
        return 3;
    const RoleSpec& plain = role_spec(FontRole::city_large);
    const RoleSpec& bold = role_spec(FontRole::country_name);
    const RoleSpec& small = role_spec(FontRole::city_small);
    std::string expected = "<none>";
    for (const auto family : x11_families(plain.family))
        if (family == "fixed" || server_has(d, family, plain.bold, plain.x11_pixels)) {
            expected = std::string(family);
            break;
        }
    const bool real = expected != "fixed" && expected != "<none>";
    const bool expect_bold = real && server_has(d, expected, bold.bold, bold.x11_pixels);
    const bool expect_small = real && server_has(d, expected, small.bold, small.x11_pixels);
    XCloseDisplay(d);
    std::printf("server offers: plain %s, bold %s, 10 px %s\n", expected.c_str(),
                expect_bold ? "yes" : "no", expect_small ? "yes" : "no");

    int out[2];
    if (pipe(out))
        return 3;
    const auto pid = fork();
    if (!pid) {
        dup2(out[1], 1);
        close(out[0]);
        const std::string script = std::string(argv[2]) + "/tests/data/click_expose.txt";
        execl(argv[1], argv[1], "--size", "160x120", "--strict-script", "--script", script.c_str(),
              "--exit-when-done", "--stats", static_cast<char*>(nullptr));
        _exit(127);
    }
    close(out[1]);
    std::string json;
    char buf[4096];
    for (ssize_t n; (n = read(out[0], buf, sizeof buf)) > 0;)
        json.append(buf, static_cast<std::size_t>(n));
    int status = 0;
    waitpid(pid, &status, 0);
    CHECK(status == 0);
    std::printf("app chose: %s, bold %s, small %s\n", field(json, "label_font").c_str(),
                field(json, "label_bold").c_str(), field(json, "label_small").c_str());
    CHECK(field(json, "label_font") == (expected == "<none>" ? "" : expected));
    CHECK(field(json, "label_bold") == (expect_bold ? "true" : "false"));
    CHECK(field(json, "label_small") == (expect_small ? "true" : "false"));
    std::printf("x11 label fonts: %d failures\n", test::failures());
    return test::failures() ? 1 : 0;
}

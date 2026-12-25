#include <cstdio>
#include <cstring>
#include <set>
#include <string>

#include "test.h"
#include "tgf/core/log.h"
#include "tgf/diagnostics.h"

int main() {
    using namespace tgf;
    diag::set_dialogs_enabled(false);

    std::set<std::string> codes;
    for (int i = 0; i < static_cast<int>(diag::Code::Count); ++i) {
        const diag::Entry& e = diag::describe(static_cast<diag::Code>(i));
        CHECK(std::strncmp(e.code, "TGF-", 4) == 0);
        CHECK(codes.insert(e.code).second); // unique
        CHECK(std::strlen(e.title) > 5 && std::strlen(e.cause) > 30 && std::strlen(e.solution) > 20);
    }

    std::string seen;
    diag::set_handler(
        [](const diag::Report& r, void* u) {
            char text[1000];
            diag::format(r, text, sizeof(text));
            *static_cast<std::string*>(u) = text;
        },
        &seen);
    CHECK(log::open_file("tgf_test.log"));
    TGF_REPORT(GpuUnavailable, "driver %d", 7);
    for (const char* part : {"Graphics card not used", "Cause:", "Solution:", "TGF-GFX-001",
                             "test_errors.cpp", "driver 7"})
        CHECK(seen.find(part) != std::string::npos);
    log::open_file(nullptr);

    std::string content;
    if (std::FILE* f = std::fopen("tgf_test.log", "rb")) {
        char buffer[4096];
        content.assign(buffer, std::fread(buffer, 1, sizeof(buffer), f));
        std::fclose(f);
    }
    CHECK(content.find("TGF-GFX-001") != std::string::npos);
    std::remove("tgf_test.log");

    // Repair: an unwritable path falls back to the temporary folder.
    CHECK(log::open_file("/no/such/folder/x.log"));
    log::open_file(nullptr);
    diag::set_handler(nullptr, nullptr);
    TEST_MAIN_END;
}

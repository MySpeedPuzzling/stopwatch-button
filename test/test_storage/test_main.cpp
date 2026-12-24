// The real file storage that also runs on the device, tested in a temporary folder.
#include <sys/stat.h>
#include <unistd.h>
#include <unity.h>

#include <cstdio>
#include <cstdlib>
#include <string>

#include "msp/Journal.h"
#include "msp/Settings.h"
#include "msp_posix/FileStorage.h"

using namespace msp;

namespace {

std::string dir;

std::string content(IStorage& s, const char* name) {
    std::string all;
    TEST_ASSERT_TRUE(s.readLines(name, [&](std::string_view line, bool terminated) {
        all += "[" + std::string(line) + (terminated ? "]" : "...");
    }));
    return all;
}

void test_append_and_read() {
    FileStorage s(dir);
    TEST_ASSERT_EQUAL_STRING("", content(s, "a").c_str());
    TEST_ASSERT_EQUAL_size_t(0, s.size("a"));
    TEST_ASSERT_TRUE(s.append("a", "one\n"));
    TEST_ASSERT_TRUE(s.append("a", "two\nthr"));
    TEST_ASSERT_EQUAL_STRING("[one][two][thr...", content(s, "a").c_str());
    TEST_ASSERT_EQUAL_size_t(11, s.size("a"));
}

void test_replace_is_all_or_nothing() {
    FileStorage s(dir);
    s.append("b", "old\n");
    TEST_ASSERT_FALSE(s.replace("b", [](const IStorage::LineSink& sink) {
        sink("half");
        return false;
    }));
    TEST_ASSERT_EQUAL_STRING("[old]", content(s, "b").c_str());
    TEST_ASSERT_TRUE(
        s.replace("b", [](const IStorage::LineSink& sink) { return sink("new") && sink("file"); }));
    TEST_ASSERT_EQUAL_STRING("[new][file]", content(s, "b").c_str());
}

void test_lines_longer_than_the_read_buffer() {
    FileStorage s(dir);
    const std::string longLine(1000, 'x');
    s.append("c", longLine + "\nend\n");
    TEST_ASSERT_EQUAL_STRING(("[" + longLine + "][end]").c_str(), content(s, "c").c_str());
}

void test_missing_directory_reports_errors() {
    FileStorage s(dir + "/does-not-exist");
    TEST_ASSERT_FALSE(s.append("a", "x"));
    TEST_ASSERT_FALSE(s.replace("a", [](const IStorage::LineSink&) { return true; }));
}

void test_journal_on_real_files() {
    FileStorage s(dir);
    {
        Journal j(s);
        j.load();
        j.sessionStarted("a", 5);
        j.sessionFinished(1234, 5, 6);
        j.sessionStarted("b", 7);
        j.checkpoint(30000, 8);
        TEST_ASSERT_TRUE(j.compact());
        j.checkpoint(60000, 9);
    }
    Journal j(s);
    TEST_ASSERT_TRUE(j.load());
    TEST_ASSERT_EQUAL_size_t(1, j.pendingCount());
    TEST_ASSERT_EQUAL_UINT64(60000, j.openSession()->elapsedMs);
}

void test_settings_round_trip() {
    FileStorage s(dir);
    TEST_ASSERT_TRUE(loadSettings(s) == Settings{});
    Settings changed;
    changed.ledLevel = 5;
    changed.countdown = true;
    changed.tenths = true;
    TEST_ASSERT_TRUE(saveSettings(s, changed));
    TEST_ASSERT_TRUE(loadSettings(s) == changed);
    s.replace(kSettingsFile, [](const IStorage::LineSink& sink) { return sink("V1 5 1 1*00000000"); });
    TEST_ASSERT_TRUE(loadSettings(s) == Settings{});
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    char pattern[] = "/tmp/msp-storage-test-XXXXXX";
    dir = mkdtemp(pattern);
    UNITY_BEGIN();
    RUN_TEST(test_append_and_read);
    RUN_TEST(test_replace_is_all_or_nothing);
    RUN_TEST(test_lines_longer_than_the_read_buffer);
    RUN_TEST(test_missing_directory_reports_errors);
    RUN_TEST(test_journal_on_real_files);
    RUN_TEST(test_settings_round_trip);
    const int failures = UNITY_END();
    for (const char* name : {"a", "b", "c", Journal::kFile, kSettingsFile}) {
        remove((dir + "/" + name).c_str());
    }
    rmdir(dir.c_str());
    return failures;
}

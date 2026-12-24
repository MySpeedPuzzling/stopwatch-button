#include <unity.h>

#include "../support/Fakes.h"
#include "msp/Journal.h"
#include "msp/Record.h"
#include "msp/Uuid.h"

using namespace msp;

namespace {

std::string& log(MemoryStorage& flash) {
    return flash.files[Journal::kFile];
}

void addResult(Journal& j, const std::string& id, uint64_t duration = 60000) {
    j.sessionStarted(id, 1000);
    j.sessionFinished(duration, 1000, 2000);
}

// The state after a reboot must be the state before it.
void expectSameAfterReboot(const Journal& before, MemoryStorage& flash) {
    Journal after(flash);
    TEST_ASSERT_TRUE(after.load());
    TEST_ASSERT_EQUAL_size_t(before.history().size(), after.history().size());
    for (size_t i = 0; i < before.history().size(); ++i) {
        TEST_ASSERT_TRUE(before.history()[i].result == after.history()[i].result);
        TEST_ASSERT_EQUAL(before.history()[i].synced, after.history()[i].synced);
    }
    TEST_ASSERT_EQUAL_size_t(before.pendingCount(), after.pendingCount());
    TEST_ASSERT_EQUAL(before.openSession().has_value(), after.openSession().has_value());
    if (before.openSession()) {
        const OpenSession& a = *before.openSession();
        const OpenSession& b = *after.openSession();
        TEST_ASSERT_EQUAL_STRING(a.id.c_str(), b.id.c_str());
        TEST_ASSERT_EQUAL_UINT64(a.elapsedMs, b.elapsedMs);
        TEST_ASSERT_EQUAL(a.running, b.running);
        TEST_ASSERT_EQUAL_UINT32(a.pauseCount, b.pauseCount);
        TEST_ASSERT_TRUE(a.pauses == b.pauses);
        TEST_ASSERT_TRUE(a.startedAtMs == b.startedAtMs);
        TEST_ASSERT_TRUE(a.lastEventAt == b.lastEventAt);
    }
}

void test_record_checksum() {
    const std::string line = sealRecord("C 1000 -");
    TEST_ASSERT_TRUE(openRecord(line) == std::optional<std::string_view>("C 1000 -"));
    TEST_ASSERT_EQUAL_HEX32(0xCBF43926u, crc32("123456789"));  // the standard check value
    for (size_t i = 0; i < line.size(); ++i) {
        std::string damaged = line;
        damaged[i] ^= 1;
        TEST_ASSERT_FALSE(openRecord(damaged).has_value());
        TEST_ASSERT_FALSE(openRecord(line.substr(0, i)).has_value());
    }
}

void test_uuid_format() {
    FakeRandom random;
    const std::string a = makeUuidV4(random);
    TEST_ASSERT_EQUAL_size_t(36, a.size());
    TEST_ASSERT_EQUAL_CHAR('4', a[14]);
    TEST_ASSERT_TRUE(std::string("89ab").find(a[19]) != std::string::npos);
    TEST_ASSERT_TRUE(a != makeUuidV4(random));
}

void test_every_event_is_written_at_once_and_replayed() {
    MemoryStorage flash;
    Journal j(flash);
    j.load();
    j.sessionStarted("a", 1700000000000);
    TEST_ASSERT_EQUAL_INT(1, flash.writes);
    expectSameAfterReboot(j, flash);
    j.checkpoint(30000, 1700000030000);
    expectSameAfterReboot(j, flash);
    j.sessionPaused(45000, 1700000045000);
    TEST_ASSERT_EQUAL_INT(3, flash.writes);
    expectSameAfterReboot(j, flash);
    j.sessionResumed(45000, std::nullopt, 5000);
    expectSameAfterReboot(j, flash);
    j.sessionPaused(50000, std::nullopt);
    j.sessionResumed(50000, std::nullopt, std::nullopt);
    expectSameAfterReboot(j, flash);
    j.sessionFinished(61234, 1700000000000, std::nullopt);
    expectSameAfterReboot(j, flash);

    const Result& r = j.history().back().result;
    TEST_ASSERT_EQUAL_STRING("a", r.id.c_str());
    TEST_ASSERT_EQUAL_UINT64(61234, r.durationMs);
    TEST_ASSERT_EQUAL_UINT32(2, r.pauseCount);
    TEST_ASSERT_TRUE((r.pauses == std::vector<Pause>{{45000, 5000}, {50000, std::nullopt}}));
}

void test_acknowledged_only_once() {
    MemoryStorage flash;
    Journal j(flash);
    j.load();
    addResult(j, "a");
    addResult(j, "b");
    TEST_ASSERT_EQUAL_size_t(2, j.pendingCount());
    TEST_ASSERT_TRUE(j.acknowledge("a"));
    const std::string before = log(flash);
    TEST_ASSERT_FALSE(j.acknowledge("a"));
    TEST_ASSERT_FALSE(j.acknowledge("never-seen"));
    TEST_ASSERT_EQUAL_STRING(before.c_str(), log(flash).c_str());
    TEST_ASSERT_EQUAL_size_t(1, j.pendingCount());
    TEST_ASSERT_EQUAL_STRING("b", j.pending(10)[0].id.c_str());
    expectSameAfterReboot(j, flash);
}

// Cut the power after every single byte of a whole session. Whatever is left must load, and everything
// that had been written completely must still be there.
void test_power_loss_at_every_byte() {
    MemoryStorage flash;
    Journal j(flash);
    j.load();
    addResult(j, "first");
    const size_t firstDone = log(flash).size();
    j.sessionStarted("second", 1000);
    j.checkpoint(30000, 31000);
    const size_t checkpointDone = log(flash).size();
    j.sessionPaused(40000, 41000);
    j.sessionResumed(40000, 51000, 10000);
    j.sessionFinished(50000, 1000, 61000);
    const std::string full = log(flash);

    for (size_t cut = 0; cut <= full.size(); ++cut) {
        MemoryStorage torn;
        log(torn) = full.substr(0, cut);
        Journal r(torn);
        TEST_ASSERT_TRUE(r.load());
        TEST_ASSERT_TRUE(r.corruptRecords() <= 1);
        if (cut >= firstDone) {
            TEST_ASSERT_EQUAL_STRING("first", r.history().front().result.id.c_str());
        }
        if (cut >= checkpointDone && cut < full.size() - 1) {
            TEST_ASSERT_TRUE(r.openSession().has_value());
            TEST_ASSERT_TRUE(r.openSession()->elapsedMs >= 30000);
        }
        if (cut == full.size()) {
            TEST_ASSERT_EQUAL_size_t(2, r.pendingCount());
        }
        // The device must be able to continue writing after the damaged spot.
        addResult(r, "later");
        Journal again(torn);
        again.load();
        TEST_ASSERT_EQUAL_STRING("later", again.history().back().result.id.c_str());
        TEST_ASSERT_EQUAL_size_t(r.pendingCount(), again.pendingCount());
    }
}

void test_failed_write_is_retried() {
    MemoryStorage flash;
    Journal j(flash);
    j.load();
    addResult(j, "a");
    flash.failWrites = true;
    addResult(j, "b");
    TEST_ASSERT_FALSE(j.healthy());
    TEST_ASSERT_EQUAL_size_t(2, j.pendingCount());
    j.tick(10000);
    TEST_ASSERT_FALSE(j.healthy());
    flash.failWrites = false;
    j.tick(10001);  // too early for another attempt
    TEST_ASSERT_FALSE(j.healthy());
    j.tick(10000 + Journal::kRetryMs);
    TEST_ASSERT_TRUE(j.healthy());
    expectSameAfterReboot(j, flash);
}

void test_torn_write_is_repeated_on_a_new_line() {
    MemoryStorage flash;
    Journal j(flash);
    j.load();
    j.sessionStarted("a", std::nullopt);
    flash.tearAfterBytes = 7;
    j.sessionPaused(1234, std::nullopt);
    TEST_ASSERT_FALSE(j.healthy());
    j.tick(Journal::kRetryMs);
    TEST_ASSERT_TRUE(j.healthy());
    expectSameAfterReboot(j, flash);
}

void test_failing_flash_does_not_pile_up_checkpoints() {
    MemoryStorage flash;
    Journal j(flash);
    j.load();
    j.sessionStarted("a", std::nullopt);
    flash.failWrites = true;
    for (uint64_t i = 1; i <= 1000; ++i) {
        j.checkpoint(i * 30000, std::nullopt);
    }
    flash.failWrites = false;
    const int before = flash.writes;
    j.tick(1);
    TEST_ASSERT_EQUAL_INT(1, flash.writes - before);
    expectSameAfterReboot(j, flash);
}

void test_compaction_keeps_the_state_and_shrinks_the_log() {
    MemoryStorage flash;
    Journal j(flash);
    j.load();
    for (int i = 0; i < 20; ++i) {
        const std::string id = "r" + std::to_string(i);
        j.sessionStarted(id, 1000);
        for (uint64_t c = 0; c < 50; ++c) {
            j.checkpoint(c * 30000, 1000);
        }
        j.sessionFinished(1500000, 1000, 2000);
        if (i % 2 == 0) {
            j.acknowledge(id);
        }
    }
    j.sessionStarted("open", 5000);
    j.sessionPaused(7777, 6000);
    j.sessionResumed(7777, 7000, 1000);
    j.sessionPaused(8888, 8000);
    const size_t before = log(flash).size();
    TEST_ASSERT_TRUE(j.compact());
    TEST_ASSERT_TRUE(log(flash).size() < before / 5);
    expectSameAfterReboot(j, flash);
    j.sessionResumed(8888, 9000, 1000);  // life goes on after a compaction
    expectSameAfterReboot(j, flash);
}

void test_compaction_starts_automatically() {
    MemoryStorage flash;
    Journal j(flash);
    j.load();
    addResult(j, "keep");
    j.sessionStarted("a", std::nullopt);
    uint64_t t = 0;
    while (log(flash).size() < Journal::kCompactIdleBytes + 1000) {
        t += 30000;
        j.checkpoint(t, std::nullopt);
        j.tick(t);
    }
    j.sessionPaused(t, std::nullopt);
    j.tick(t + 1);
    TEST_ASSERT_TRUE(log(flash).size() < 1000);
    expectSameAfterReboot(j, flash);
}

void test_failed_compaction_loses_nothing() {
    MemoryStorage flash;
    Journal j(flash);
    j.load();
    addResult(j, "a");
    const std::string before = log(flash);
    flash.failWrites = true;
    TEST_ASSERT_FALSE(j.compact());
    TEST_ASSERT_EQUAL_STRING(before.c_str(), log(flash).c_str());
}

void test_unreadable_log_is_never_compacted() {
    MemoryStorage flash;
    {
        Journal j(flash);
        j.load();
        addResult(j, "precious");
    }
    const std::string before = log(flash);
    flash.failReads = true;
    Journal j(flash);
    TEST_ASSERT_FALSE(j.load());
    TEST_ASSERT_FALSE(j.healthy());
    TEST_ASSERT_FALSE(j.compact());
    addResult(j, "new");
    TEST_ASSERT_EQUAL_size_t(0, log(flash).find(before));
    flash.failReads = false;
    Journal again(flash);
    again.load();
    TEST_ASSERT_EQUAL_size_t(2, again.pendingCount());
}

void test_history_is_bounded_but_pending_results_are_never_dropped() {
    MemoryStorage flash;
    Journal j(flash);
    j.load();
    addResult(j, "unsynced");
    for (size_t i = 0; i < Journal::kKeepSynced + 30; ++i) {
        const std::string id = "r" + std::to_string(i);
        addResult(j, id);
        j.acknowledge(id);
    }
    TEST_ASSERT_EQUAL_size_t(Journal::kKeepSynced + 1, j.history().size());
    TEST_ASSERT_EQUAL_STRING("unsynced", j.pending(5)[0].id.c_str());
    expectSameAfterReboot(j, flash);
}

void test_pending_rotates() {
    MemoryStorage flash;
    Journal j(flash);
    j.load();
    for (const char* id : {"a", "b", "c", "d"}) {
        addResult(j, id);
    }
    const auto ids = [&](size_t limit, const char* after) {
        std::string all;
        for (const Result& r : j.pending(limit, after)) {
            all += r.id;
        }
        return all;
    };
    TEST_ASSERT_EQUAL_STRING("ab", ids(2, "").c_str());
    TEST_ASSERT_EQUAL_STRING("cd", ids(2, "b").c_str());
    TEST_ASSERT_EQUAL_STRING("dab", ids(3, "c").c_str());
    TEST_ASSERT_EQUAL_STRING("abcd", ids(9, "d").c_str());
}

void test_many_pauses_are_bounded() {
    MemoryStorage flash;
    Journal j(flash);
    j.load();
    j.sessionStarted("a", std::nullopt);
    for (uint64_t i = 0; i < 100; ++i) {
        j.sessionPaused(i, std::nullopt);
        j.sessionResumed(i, std::nullopt, 1);
    }
    j.sessionFinished(100, std::nullopt, std::nullopt);
    TEST_ASSERT_EQUAL_UINT32(100, j.history().back().result.pauseCount);
    TEST_ASSERT_EQUAL_size_t(kMaxPauseDetails, j.history().back().result.pauses.size());
    expectSameAfterReboot(j, flash);
}

void test_garbage_is_skipped() {
    MemoryStorage flash;
    log(flash) = "hello\n\n" + sealRecord("X 1 2 3") + "\n" + sealRecord("C abc -") + "\n" +
                 sealRecord("F good 5 - - 0") + "\n" + std::string(300, '\xff') + "\n";
    Journal j(flash);
    TEST_ASSERT_TRUE(j.load());
    TEST_ASSERT_EQUAL_size_t(4, j.corruptRecords());
    TEST_ASSERT_EQUAL_size_t(1, j.pendingCount());
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_record_checksum);
    RUN_TEST(test_uuid_format);
    RUN_TEST(test_every_event_is_written_at_once_and_replayed);
    RUN_TEST(test_acknowledged_only_once);
    RUN_TEST(test_power_loss_at_every_byte);
    RUN_TEST(test_failed_write_is_retried);
    RUN_TEST(test_torn_write_is_repeated_on_a_new_line);
    RUN_TEST(test_failing_flash_does_not_pile_up_checkpoints);
    RUN_TEST(test_compaction_keeps_the_state_and_shrinks_the_log);
    RUN_TEST(test_compaction_starts_automatically);
    RUN_TEST(test_failed_compaction_loses_nothing);
    RUN_TEST(test_unreadable_log_is_never_compacted);
    RUN_TEST(test_history_is_bounded_but_pending_results_are_never_dropped);
    RUN_TEST(test_pending_rotates);
    RUN_TEST(test_many_pauses_are_bounded);
    RUN_TEST(test_garbage_is_skipped);
    return UNITY_END();
}

#include <unity.h>

#include "../support/Fakes.h"
#include "msp/SyncScheduler.h"

using namespace msp;
using State = SyncScheduler::State;

namespace {

struct Harness {
    MemoryStorage flash;
    FakeTransport transport;
    Journal journal{flash};
    SyncScheduler sync{transport, journal};
    uint64_t now = 1000;

    Harness() { journal.load(); }
    void addResult(const std::string& id) {
        journal.sessionStarted(id, std::nullopt);
        journal.sessionFinished(1000, std::nullopt, std::nullopt);
    }
    void tick(uint64_t ms = 0, bool mayStart = true, bool clockSet = true) {
        now += ms;
        sync.tick(now, mayStart, clockSet);
    }
    void expectState(State expected) {
        TEST_ASSERT_EQUAL_INT(static_cast<int>(expected), static_cast<int>(sync.state()));
    }
};

void test_backoff_doubles_up_to_the_limit() {
    TEST_ASSERT_EQUAL_UINT32(0, SyncScheduler::backoffMs(0));
    TEST_ASSERT_EQUAL_UINT32(10000, SyncScheduler::backoffMs(1));
    TEST_ASSERT_EQUAL_UINT32(20000, SyncScheduler::backoffMs(2));
    TEST_ASSERT_EQUAL_UINT32(1280000, SyncScheduler::backoffMs(8));
    TEST_ASSERT_EQUAL_UINT32(SyncScheduler::kMaxRetryMs, SyncScheduler::backoffMs(9));
    TEST_ASSERT_EQUAL_UINT32(SyncScheduler::kMaxRetryMs, SyncScheduler::backoffMs(4000000000u));
}

void test_result_leaves_the_outbox_only_after_the_ack() {
    Harness h;
    h.addResult("a");
    h.expectState(State::Waiting);
    h.tick();
    h.expectState(State::Active);
    h.tick(5000);
    TEST_ASSERT_EQUAL_size_t(1, h.journal.pendingCount());
    h.transport.acknowledgeAll();
    h.tick();
    TEST_ASSERT_EQUAL_size_t(0, h.journal.pendingCount());
    h.expectState(State::UpToDate);
}

void test_failure_keeps_data_and_backs_off() {
    for (const SyncStatus status : {SyncStatus::NoNetwork, SyncStatus::ServerError, SyncStatus::Unauthorized,
                                    SyncStatus::BadResponse}) {
        Harness h;
        h.addResult("a");
        h.tick();
        h.transport.fail(status);
        h.tick();
        h.expectState(State::Failed);
        TEST_ASSERT_EQUAL_size_t(1, h.journal.pendingCount());
        TEST_ASSERT_EQUAL_UINT32(10000, h.sync.nextAttemptInMs(h.now));
        h.tick(9999);
        TEST_ASSERT_EQUAL_size_t(1, h.transport.batches.size());
        h.tick(1);
        TEST_ASSERT_EQUAL_size_t(2, h.transport.batches.size());
        h.transport.fail(status);
        h.tick();
        TEST_ASSERT_EQUAL_UINT32(20000, h.sync.nextAttemptInMs(h.now));
        h.tick(20000);
        h.transport.acknowledgeAll();
        h.tick();
        TEST_ASSERT_EQUAL_size_t(0, h.journal.pendingCount());
        TEST_ASSERT_EQUAL_UINT(0, h.sync.failures());
    }
}

void test_data_survives_failed_sync_and_reboot() {
    Harness h;
    h.addResult("a");
    h.tick();
    h.transport.fail(SyncStatus::ServerError);
    h.tick();
    Journal rebooted(h.flash);
    rebooted.load();
    TEST_ASSERT_EQUAL_size_t(1, rebooted.pendingCount());
}

void test_lost_ack_leads_to_a_resend_and_duplicate_ack_is_harmless() {
    Harness h;
    h.addResult("a");
    h.tick();
    h.transport.fail(SyncStatus::NoNetwork);  // the server stored it, but the answer got lost
    h.tick();
    h.tick(10000);
    TEST_ASSERT_EQUAL_STRING("a", h.transport.batches[1][0].id.c_str());
    SyncOutcome twice;
    twice.status = SyncStatus::Ok;
    twice.acknowledged = {"a", "a", "unknown"};
    h.transport.outcome = twice;
    h.tick();
    TEST_ASSERT_EQUAL_size_t(0, h.journal.pendingCount());
    TEST_ASSERT_EQUAL_size_t(1, h.journal.history().size());
}

void test_nothing_starts_while_the_stopwatch_runs() {
    Harness h;
    h.addResult("a");
    h.tick(0, false);
    h.tick(100000, false);
    TEST_ASSERT_EQUAL_size_t(0, h.transport.batches.size());
    h.tick(0, true);
    TEST_ASSERT_EQUAL_size_t(1, h.transport.batches.size());
    h.transport.acknowledgeAll();
    h.tick(0, false);  // but a job that is under way is completed
    TEST_ASSERT_EQUAL_size_t(0, h.journal.pendingCount());
}

void test_many_results_go_out_in_batches_without_waiting() {
    Harness h;
    for (int i = 0; i < 25; ++i) {
        h.addResult("r" + std::to_string(i));
    }
    for (int i = 0; i < 3; ++i) {
        h.tick();
        h.transport.acknowledgeAll();
        h.tick();
    }
    TEST_ASSERT_EQUAL_size_t(3, h.transport.batches.size());
    TEST_ASSERT_EQUAL_size_t(5, h.transport.batches[2].size());
    TEST_ASSERT_EQUAL_size_t(0, h.journal.pendingCount());
}

void test_rejected_results_do_not_block_the_others() {
    Harness h;
    for (size_t i = 0; i < SyncScheduler::kBatchSize; ++i) {
        h.addResult("bad" + std::to_string(i));
    }
    h.addResult("good");
    h.tick();
    SyncOutcome rejected;
    rejected.status = SyncStatus::Ok;
    for (const Result& r : h.transport.batches[0]) {
        rejected.rejected.push_back(r.id);
    }
    h.transport.outcome = rejected;
    h.tick();
    h.expectState(State::Failed);
    h.tick(10000);
    TEST_ASSERT_EQUAL_STRING("good", h.transport.batches[1][0].id.c_str());
    TEST_ASSERT_EQUAL_size_t(SyncScheduler::kBatchSize + 1, h.journal.pendingCount());
}

void test_ok_without_any_ack_backs_off() {
    Harness h;
    h.addResult("a");
    h.tick();
    SyncOutcome empty;
    empty.status = SyncStatus::Ok;
    h.transport.outcome = empty;
    h.tick();
    h.expectState(State::Failed);
    TEST_ASSERT_TRUE(h.sync.nextAttemptInMs(h.now) > 0);
}

void test_connects_once_to_set_the_clock() {
    Harness h;
    h.tick(0, true, false);
    TEST_ASSERT_EQUAL_size_t(1, h.transport.batches.size());
    TEST_ASSERT_EQUAL_size_t(0, h.transport.batches[0].size());
    h.transport.acknowledgeAll();
    h.tick(0, true, false);
    h.tick(1000, true, false);  // NTP did not answer: do not hammer it
    TEST_ASSERT_EQUAL_size_t(1, h.transport.batches.size());
    h.addResult("a");
    h.sync.requestNow();
    h.tick(0, true, false);
    TEST_ASSERT_EQUAL_size_t(2, h.transport.batches.size());
}

void test_request_now_skips_the_backoff() {
    Harness h;
    h.addResult("a");
    h.tick();
    h.transport.fail(SyncStatus::NoNetwork);
    h.tick();
    h.sync.requestNow();
    h.tick();
    TEST_ASSERT_EQUAL_size_t(2, h.transport.batches.size());
}

void test_not_configured_never_connects() {
    Harness h;
    h.transport.isConfigured = false;
    h.addResult("a");
    h.sync.requestNow();
    h.tick(1000000, true, false);
    h.expectState(State::NotConfigured);
    TEST_ASSERT_EQUAL_size_t(0, h.transport.batches.size());
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_backoff_doubles_up_to_the_limit);
    RUN_TEST(test_result_leaves_the_outbox_only_after_the_ack);
    RUN_TEST(test_failure_keeps_data_and_backs_off);
    RUN_TEST(test_data_survives_failed_sync_and_reboot);
    RUN_TEST(test_lost_ack_leads_to_a_resend_and_duplicate_ack_is_harmless);
    RUN_TEST(test_nothing_starts_while_the_stopwatch_runs);
    RUN_TEST(test_many_results_go_out_in_batches_without_waiting);
    RUN_TEST(test_rejected_results_do_not_block_the_others);
    RUN_TEST(test_ok_without_any_ack_backs_off);
    RUN_TEST(test_connects_once_to_set_the_clock);
    RUN_TEST(test_request_now_skips_the_backoff);
    RUN_TEST(test_not_configured_never_connects);
    return UNITY_END();
}

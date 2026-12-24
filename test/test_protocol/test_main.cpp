#include <unity.h>

#include <fstream>
#include <sstream>

#include "msp/SyncProtocol.h"

using namespace msp;

namespace {

Result sample() {
    Result r;
    r.id = "7d3f1c5e-6b0a-4c1e-9a52-0f5f2f6f9b11";
    r.durationMs = 3723456;
    r.startedAtMs = 1798135200000;
    r.finishedAtMs = 1798139223456;
    r.pauseCount = 2;
    r.pauses = {{600000, 300000}, {1200000, std::nullopt}};
    return r;
}

std::string withoutWhitespace(const std::string& json) {
    std::string out;
    bool quoted = false;
    for (const char c : json) {
        quoted = c == '"' ? !quoted : quoted;
        if (quoted || (c != ' ' && c != '\n')) {
            out += c;
        }
    }
    return out;
}

// The example in the documentation IS the test fixture, so the two cannot drift apart.
void test_request_matches_the_documented_example() {
    std::ifstream file("docs/SYNC-PROTOCOL.md");
    std::stringstream buffer;
    buffer << file.rdbuf();
    const std::string doc = buffer.str();
    const std::string marker = "<!-- example-request -->\n```json\n";
    const size_t start = doc.find(marker);
    TEST_ASSERT_TRUE_MESSAGE(start != std::string::npos, "example not found in docs/SYNC-PROTOCOL.md");
    const size_t from = start + marker.size();
    const std::string example = doc.substr(from, doc.find("```", from) - from);
    TEST_ASSERT_EQUAL_STRING(withoutWhitespace(example).c_str(),
                             encodeSyncRequest("msp-a1b2c3d4e5f6", "0.1.0", {sample()}).c_str());
}

void test_unknown_times_are_null() {
    Result r;
    r.id = "x";
    r.durationMs = 5;
    TEST_ASSERT_EQUAL_STRING(
        "{\"protocol\":1,\"device\":{\"id\":\"d\",\"firmware\":\"f\"},\"results\":[{\"id\":\"x\",\"duration_"
        "ms\":5,"
        "\"started_at\":null,\"finished_at\":null,\"pause_count\":0,\"pauses\":[]}]}",
        encodeSyncRequest("d", "f", {r}).c_str());
}

void test_durations_over_32_bits() {
    Result r;
    r.id = "x";
    r.durationMs = 5000000000ULL;
    TEST_ASSERT_TRUE(encodeSyncRequest("d", "f", {r}).find("\"duration_ms\":5000000000,") !=
                     std::string::npos);
}

void test_accepted_and_duplicates_are_both_acknowledged() {
    const SyncOutcome o = decodeSyncResponse(
        200,
        R"({"accepted":["a"],"duplicates":["b"],"rejected":[{"id":"c","reason":"invalid"}],"future":1})");
    TEST_ASSERT_TRUE(o.status == SyncStatus::Ok);
    TEST_ASSERT_TRUE((o.acknowledged == std::vector<std::string>{"a", "b"}));
    TEST_ASSERT_TRUE((o.rejected == std::vector<std::string>{"c"}));
}

void test_http_errors() {
    const std::string ack = R"({"accepted":["a"]})";
    TEST_ASSERT_TRUE(decodeSyncResponse(0, "").status == SyncStatus::NoNetwork);
    TEST_ASSERT_TRUE(decodeSyncResponse(-1, "").status == SyncStatus::NoNetwork);
    TEST_ASSERT_TRUE(decodeSyncResponse(401, ack).status == SyncStatus::Unauthorized);
    for (const int status : {201, 204, 301, 404, 422, 500, 503}) {
        const SyncOutcome o = decodeSyncResponse(status, ack);
        TEST_ASSERT_TRUE(o.status == SyncStatus::ServerError);
        TEST_ASSERT_TRUE(o.acknowledged.empty());
    }
}

void test_answers_that_are_not_ours_acknowledge_nothing() {
    for (const char* body : {"", "<html>Please log in</html>", "[]", "{}", "null", R"({"accepted":"a"})",
                             R"({"accepted":["a")"}) {
        const SyncOutcome o = decodeSyncResponse(200, body);
        TEST_ASSERT_TRUE_MESSAGE(o.status == SyncStatus::BadResponse, body);
        TEST_ASSERT_TRUE(o.acknowledged.empty());
    }
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_request_matches_the_documented_example);
    RUN_TEST(test_unknown_times_are_null);
    RUN_TEST(test_durations_over_32_bits);
    RUN_TEST(test_accepted_and_duplicates_are_both_acknowledged);
    RUN_TEST(test_http_errors);
    RUN_TEST(test_answers_that_are_not_ours_acknowledge_nothing);
    return UNITY_END();
}

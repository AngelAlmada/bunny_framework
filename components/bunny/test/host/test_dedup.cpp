#include "test_framework.h"
#include "protocol/dedup_cache.h"
#include <string>

TEST_CASE(test_dedup_initial_state)
{
    bunny::DedupCache cache;
    ASSERT_FALSE(cache.is_duplicate("msg_1"));
    ASSERT_FALSE(cache.is_duplicate(nullptr));
    ASSERT_FALSE(cache.is_duplicate(""));
}

TEST_CASE(test_dedup_remember_and_detect)
{
    bunny::DedupCache cache;
    cache.remember("msg_100");
    ASSERT_TRUE(cache.is_duplicate("msg_100"));
    ASSERT_FALSE(cache.is_duplicate("msg_101"));

    cache.remember("msg_101");
    ASSERT_TRUE(cache.is_duplicate("msg_100"));
    ASSERT_TRUE(cache.is_duplicate("msg_101"));
}

TEST_CASE(test_dedup_circular_buffer_overflow)
{
    bunny::DedupCache cache;
    // Fill beyond capacity (16)
    for (int i = 0; i < 20; ++i) {
        std::string id = "msg_" + std::to_string(i);
        cache.remember(id.c_str());
    }

    // The most recent ones should definitely exist
    ASSERT_TRUE(cache.is_duplicate("msg_19"));
    ASSERT_TRUE(cache.is_duplicate("msg_18"));
    ASSERT_TRUE(cache.is_duplicate("msg_10"));

    // The oldest should have been overwritten (0-3)
    ASSERT_FALSE(cache.is_duplicate("msg_0"));
    ASSERT_FALSE(cache.is_duplicate("msg_1"));
}

TEST_CASE(test_dedup_clear)
{
    bunny::DedupCache cache;
    cache.remember("msg_a");
    cache.remember("msg_b");
    ASSERT_TRUE(cache.is_duplicate("msg_a"));

    cache.clear();
    ASSERT_FALSE(cache.is_duplicate("msg_a"));
    ASSERT_FALSE(cache.is_duplicate("msg_b"));
}

TEST_CASE(test_dedup_store_and_retrieve_response)
{
    bunny::DedupCache cache;
    const char* mock_response = "{\"type\":\"RESPONSE\",\"correlationId\":\"msg_10\",\"payload\":{\"status\":\"success\"}}";
    cache.remember("msg_10", mock_response, false);

    ASSERT_TRUE(cache.is_duplicate("msg_10"));
    const auto* entry = cache.find("msg_10");
    ASSERT_TRUE(entry != nullptr);
    ASSERT_STR_EQ(entry->message_id, "msg_10");
    ASSERT_TRUE(entry->has_response);
    ASSERT_FALSE(entry->await_response_false);
    ASSERT_STR_EQ(entry->response, mock_response);
}

TEST_CASE(test_dedup_response_overflow_flag)
{
    bunny::DedupCache cache;
    std::string big_response(550, 'X');
    cache.remember("msg_big", big_response.c_str(), false);

    ASSERT_TRUE(cache.is_duplicate("msg_big"));
    const auto* entry = cache.find("msg_big");
    ASSERT_TRUE(entry != nullptr);
    ASSERT_STR_EQ(entry->message_id, "msg_big");
    ASSERT_FALSE(entry->has_response);
    ASSERT_FALSE(entry->await_response_false);
}

TEST_CASE(test_dedup_await_response_false_flag)
{
    bunny::DedupCache cache;
    cache.remember("msg_await_false", nullptr, true);

    ASSERT_TRUE(cache.is_duplicate("msg_await_false"));
    const auto* entry = cache.find("msg_await_false");
    ASSERT_TRUE(entry != nullptr);
    ASSERT_STR_EQ(entry->message_id, "msg_await_false");
    ASSERT_FALSE(entry->has_response);
    ASSERT_TRUE(entry->await_response_false);
}

void run_dedup_tests()
{
    RUN_TEST(test_dedup_initial_state);
    RUN_TEST(test_dedup_remember_and_detect);
    RUN_TEST(test_dedup_circular_buffer_overflow);
    RUN_TEST(test_dedup_clear);
    RUN_TEST(test_dedup_store_and_retrieve_response);
    RUN_TEST(test_dedup_response_overflow_flag);
    RUN_TEST(test_dedup_await_response_false_flag);
}

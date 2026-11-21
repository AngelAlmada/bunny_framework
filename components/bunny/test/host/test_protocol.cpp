#include "test_framework.h"
#include "protocol/protocol.h"
#include "registry/registry.h"
#include "capabilities/command_capability.h"
#include "capabilities/sensor_capability.h"
#include "capabilities/state_capability.h"
#include "ArduinoJson.h"
#include <cstdlib>
#include <string>

static bool s_protocol_fan_state = false;
static std::string s_protocol_fan_str = "OFF";
static int s_relay_exec_count = 0;
static int s_echo_exec_count = 0;

static void setup_protocol_capabilities()
{
    static bool s_initialized = false;
    if (s_initialized) return;
    s_initialized = true;

    // Command: setFanState
    bunny::Metadata cmd_meta;
    cmd_meta.description = "Set fan state";
    cmd_meta.params[cmd_meta.param_count++] = {"state", bunny::Type::STRING, "Target state (ON/OFF)", true};
    auto* cmd = new bunny::CommandCapability("setFanState", cmd_meta, [](const bunny::Params& p) -> bool {
        const char* s = p.get_string("state");
        s_protocol_fan_state = (strcmp(s, "ON") == 0);
        s_protocol_fan_str = s ? s : "";
        return true;
    });
    bunny::Registry::instance().register_capability(cmd);

    // Command: toggleRelay
    bunny::Metadata relay_meta;
    relay_meta.description = "Toggle relay";
    relay_meta.params[relay_meta.param_count++] = {"action", bunny::Type::STRING, "Action (ON/OFF)", true};
    auto* cmd_relay = new bunny::CommandCapability("toggleRelay", relay_meta, [](const bunny::Params& p) -> bool {
        ++s_relay_exec_count;
        return true;
    });
    bunny::Registry::instance().register_capability(cmd_relay);

    // Command: echoLong
    bunny::Metadata echo_meta;
    echo_meta.description = "Echo long string";
    echo_meta.params[echo_meta.param_count++] = {"data", bunny::Type::STRING, "Data payload", true};
    auto* cmd_echo = new bunny::CommandCapability("echoLong", echo_meta, [](const bunny::Params& p) -> bool {
        ++s_echo_exec_count;
        return true;
    });
    bunny::Registry::instance().register_capability(cmd_echo);

    // Sensor: temperature
    bunny::Metadata sensor_meta;
    sensor_meta.description = "Read temperature";
    sensor_meta.returns_type = bunny::Type::NUMBER;
    auto* sensor = new bunny::SensorCapability("temperature", sensor_meta, []() -> double {
        return 25.5;
    });
    bunny::Registry::instance().register_capability(sensor);

    // State: fanState
    bunny::Metadata state_meta;
    state_meta.description = "Fan state";
    auto* state = new bunny::StateCapability("fanState", state_meta, bunny::Type::STRING,
        []() -> const char* { return s_protocol_fan_str.c_str(); },
        [](const char* val) { if (val) s_protocol_fan_str = val; }
    );
    bunny::Registry::instance().register_capability(state);
}

TEST_CASE(test_protocol_handle_valid_command)
{
    bunny_protocol_init();
    setup_protocol_capabilities();

    const char* in_json = "{\"type\":\"COMMAND\",\"messageId\":\"cmd_101\",\"payload\":{\"method\":\"setFanState\",\"params\":{\"state\":\"ON\"}}}";
    char* res = bunny_protocol_handle_incoming(in_json);
    ASSERT_TRUE(res != nullptr);

    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, res);
    ASSERT_FALSE(err);
    ASSERT_STR_EQ(doc["type"].as<const char*>(), "RESPONSE");
    ASSERT_STR_EQ(doc["correlationId"].as<const char*>(), "cmd_101");
    ASSERT_STR_EQ(doc["deviceId"].as<const char*>(), "esp32-001");
    ASSERT_STR_EQ(doc["payload"]["status"].as<const char*>(), "success");
    ASSERT_STR_EQ(doc["payload"]["data"]["applied"]["state"].as<const char*>(), "ON");
    ASSERT_TRUE(s_protocol_fan_state);

    bunny_protocol_free_message(res);
}

TEST_CASE(test_protocol_duplicate_command_idempotent)
{
    bunny_protocol_init();
    setup_protocol_capabilities();
    s_relay_exec_count = 0;

    const char* in_json = "{\"type\":\"COMMAND\",\"messageId\":\"relay_cmd_001\",\"payload\":{\"method\":\"toggleRelay\",\"params\":{\"action\":\"ON\"}}}";
    char* res1 = bunny_protocol_handle_incoming(in_json);
    ASSERT_TRUE(res1 != nullptr);
    ASSERT_EQ(s_relay_exec_count, 1);

    // Second execution with same messageId
    char* res2 = bunny_protocol_handle_incoming(in_json);
    ASSERT_TRUE(res2 != nullptr);
    ASSERT_EQ(s_relay_exec_count, 1); // Action NOT executed again!

    // Verify both responses are byte-for-byte identical
    ASSERT_STR_EQ(res1, res2);

    bunny_protocol_free_message(res1);
    bunny_protocol_free_message(res2);
}

TEST_CASE(test_protocol_duplicate_await_response_false)
{
    bunny_protocol_init();
    setup_protocol_capabilities();
    s_relay_exec_count = 0;

    const char* in_json = "{\"type\":\"COMMAND\",\"messageId\":\"relay_cmd_await_false\",\"payload\":{\"method\":\"toggleRelay\",\"params\":{\"action\":\"ON\"},\"awaitResponse\":false}}";
    char* res1 = bunny_protocol_handle_incoming(in_json);
    ASSERT_TRUE(res1 == nullptr);
    ASSERT_EQ(s_relay_exec_count, 1);

    // Duplicate call
    char* res2 = bunny_protocol_handle_incoming(in_json);
    ASSERT_TRUE(res2 == nullptr);
    ASSERT_EQ(s_relay_exec_count, 1); // Action NOT executed again!
}

TEST_CASE(test_protocol_duplicate_response_exceeds_limit_fallback)
{
    bunny_protocol_init();
    setup_protocol_capabilities();
    s_echo_exec_count = 0;

    // Create a payload that will yield a response > 512 bytes
    std::string big_param(550, 'A');
    std::string in_json = "{\"type\":\"COMMAND\",\"messageId\":\"echo_big_001\",\"payload\":{\"method\":\"echoLong\",\"params\":{\"data\":\"" + big_param + "\"}}}";

    char* res1 = bunny_protocol_handle_incoming(in_json.c_str());
    ASSERT_TRUE(res1 != nullptr);
    ASSERT_EQ(s_echo_exec_count, 1);
    ASSERT_TRUE(strlen(res1) > 512);

    // Duplicate call with same messageId
    char* res2 = bunny_protocol_handle_incoming(in_json.c_str());
    ASSERT_TRUE(res2 != nullptr);
    ASSERT_EQ(s_echo_exec_count, 1); // Action NOT executed again!

    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, res2);
    ASSERT_FALSE(err);
    ASSERT_STR_EQ(doc["type"].as<const char*>(), "ERROR");
    ASSERT_STR_EQ(doc["correlationId"].as<const char*>(), "echo_big_001");
    ASSERT_STR_EQ(doc["payload"]["code"].as<const char*>(), "DUPLICATE_MSG");
    ASSERT_STR_EQ(doc["payload"]["category"].as<const char*>(), "protocol");
    ASSERT_STR_EQ(doc["payload"]["message"].as<const char*>(), "Message already executed, but response exceeded cache limit (512 B)");
    ASSERT_FALSE(doc["payload"]["retryable"].as<bool>());

    bunny_protocol_free_message(res1);
    bunny_protocol_free_message(res2);
}

TEST_CASE(test_protocol_duplicate_error_response_cached)
{
    bunny_protocol_init();
    setup_protocol_capabilities();
    s_relay_exec_count = 0;

    // Call toggleRelay with invalid params (missing "action")
    const char* in_json = "{\"type\":\"COMMAND\",\"messageId\":\"relay_err_001\",\"payload\":{\"method\":\"toggleRelay\",\"params\":{}}}";
    char* res1 = bunny_protocol_handle_incoming(in_json);
    ASSERT_TRUE(res1 != nullptr);
    ASSERT_EQ(s_relay_exec_count, 0);

    JsonDocument doc1;
    DeserializationError err1 = deserializeJson(doc1, res1);
    ASSERT_FALSE(err1);
    ASSERT_STR_EQ(doc1["type"].as<const char*>(), "ERROR");
    ASSERT_STR_EQ(doc1["payload"]["code"].as<const char*>(), "INVALID_PARAMS");

    // Second execution with same messageId
    char* res2 = bunny_protocol_handle_incoming(in_json);
    ASSERT_TRUE(res2 != nullptr);
    ASSERT_EQ(s_relay_exec_count, 0); // Still 0!

    // Verify both error responses are identical byte-for-byte
    ASSERT_STR_EQ(res1, res2);

    bunny_protocol_free_message(res1);
    bunny_protocol_free_message(res2);
}

TEST_CASE(test_protocol_circular_cache_eviction_allows_reexecution)
{
    bunny_protocol_init();
    setup_protocol_capabilities();
    s_relay_exec_count = 0;

    // Send first message
    const char* first_json = "{\"type\":\"COMMAND\",\"messageId\":\"evict_0\",\"payload\":{\"method\":\"toggleRelay\",\"params\":{\"action\":\"ON\"}}}";
    char* res0 = bunny_protocol_handle_incoming(first_json);
    ASSERT_TRUE(res0 != nullptr);
    ASSERT_EQ(s_relay_exec_count, 1);
    bunny_protocol_free_message(res0);

    // Send 16 subsequent distinct messages (capacity = 16)
    for (int i = 1; i <= 16; ++i) {
        std::string mid = "evict_" + std::to_string(i);
        std::string json = "{\"type\":\"COMMAND\",\"messageId\":\"" + mid + "\",\"payload\":{\"method\":\"toggleRelay\",\"params\":{\"action\":\"ON\"}}}";
        char* res = bunny_protocol_handle_incoming(json.c_str());
        ASSERT_TRUE(res != nullptr);
        bunny_protocol_free_message(res);
    }
    ASSERT_EQ(s_relay_exec_count, 17);

    // "evict_0" has been evicted from the 16-entry circular buffer.
    // Re-sending it must be treated as a new message and re-execute!
    char* res0_again = bunny_protocol_handle_incoming(first_json);
    ASSERT_TRUE(res0_again != nullptr);
    ASSERT_EQ(s_relay_exec_count, 18);
    bunny_protocol_free_message(res0_again);
}

TEST_CASE(test_protocol_no_memory_leaks)
{
    bunny_protocol_init();
    setup_protocol_capabilities();

    size_t malloc_start = bunny_test::g_protocol_malloc_count;
    size_t free_start = bunny_test::g_protocol_free_count;

    for (int i = 0; i < 5; ++i) {
        std::string mid = "leak_test_" + std::to_string(i);
        std::string json = "{\"type\":\"COMMAND\",\"messageId\":\"" + mid + "\",\"payload\":{\"method\":\"setFanState\",\"params\":{\"state\":\"ON\"}}}";

        // First call
        char* res1 = bunny_protocol_handle_incoming(json.c_str());
        ASSERT_TRUE(res1 != nullptr);
        bunny_protocol_free_message(res1);

        // Duplicate call
        char* res2 = bunny_protocol_handle_incoming(json.c_str());
        ASSERT_TRUE(res2 != nullptr);
        bunny_protocol_free_message(res2);
    }

    size_t net_malloc = bunny_test::g_protocol_malloc_count - malloc_start;
    size_t net_free = bunny_test::g_protocol_free_count - free_start;
    ASSERT_EQ(net_malloc, net_free);
}

TEST_CASE(test_protocol_handle_sensor_request)
{
    bunny_protocol_init();
    setup_protocol_capabilities();

    const char* in_json = "{\"type\":\"REQUEST\",\"messageId\":\"req_temp\",\"payload\":{\"method\":\"temperature\"}}";
    char* res = bunny_protocol_handle_incoming(in_json);
    ASSERT_TRUE(res != nullptr);

    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, res);
    ASSERT_FALSE(err);
    ASSERT_STR_EQ(doc["type"].as<const char*>(), "RESPONSE");
    ASSERT_STR_EQ(doc["correlationId"].as<const char*>(), "req_temp");
    ASSERT_STR_EQ(doc["payload"]["status"].as<const char*>(), "success");
    ASSERT_STR_EQ(doc["payload"]["data"]["sensor"].as<const char*>(), "temperature");
    ASSERT_DOUBLE_EQ(doc["payload"]["data"]["value"].as<double>(), 25.5);

    bunny_protocol_free_message(res);
}

TEST_CASE(test_protocol_emit_event_helper)
{
    bool emitted = bunny_protocol_emit_event("motion_detected", "{\"zone\":\"entrance\"}");
    ASSERT_TRUE(emitted);
}

void run_protocol_tests()
{
    RUN_TEST(test_protocol_handle_valid_command);
    RUN_TEST(test_protocol_duplicate_command_idempotent);
    RUN_TEST(test_protocol_duplicate_await_response_false);
    RUN_TEST(test_protocol_duplicate_response_exceeds_limit_fallback);
    RUN_TEST(test_protocol_duplicate_error_response_cached);
    RUN_TEST(test_protocol_circular_cache_eviction_allows_reexecution);
    RUN_TEST(test_protocol_no_memory_leaks);
    RUN_TEST(test_protocol_handle_sensor_request);
    RUN_TEST(test_protocol_emit_event_helper);
}

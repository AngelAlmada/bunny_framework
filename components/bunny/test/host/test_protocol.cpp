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

TEST_CASE(test_protocol_handle_duplicate_message)
{
    bunny_protocol_init();
    setup_protocol_capabilities();

    const char* in_json = "{\"type\":\"COMMAND\",\"messageId\":\"dup_001\",\"payload\":{\"method\":\"setFanState\",\"params\":{\"state\":\"ON\"}}}";
    char* res1 = bunny_protocol_handle_incoming(in_json);
    ASSERT_TRUE(res1 != nullptr);
    bunny_protocol_free_message(res1);

    // Second execution with same messageId
    char* res2 = bunny_protocol_handle_incoming(in_json);
    ASSERT_TRUE(res2 != nullptr);

    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, res2);
    ASSERT_FALSE(err);
    ASSERT_STR_EQ(doc["type"].as<const char*>(), "ERROR");
    ASSERT_STR_EQ(doc["correlationId"].as<const char*>(), "dup_001");
    ASSERT_STR_EQ(doc["payload"]["code"].as<const char*>(), "DUPLICATE_MSG");
    ASSERT_STR_EQ(doc["payload"]["category"].as<const char*>(), "protocol");
    ASSERT_FALSE(doc["payload"]["retryable"].as<bool>());

    bunny_protocol_free_message(res2);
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
    RUN_TEST(test_protocol_handle_duplicate_message);
    RUN_TEST(test_protocol_handle_sensor_request);
    RUN_TEST(test_protocol_emit_event_helper);
}

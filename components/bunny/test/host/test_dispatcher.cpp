#include "test_framework.h"
#include "protocol/protocol.h"
#include "runtime/dispatcher.h"
#include "registry/registry.h"
#include "builder/command_builder.h"
#include "capabilities/command_capability.h"
#include "capabilities/state_capability.h"
#include "capabilities/sensor_capability.h"
#include "ArduinoJson.h"
#include <string>
#include <algorithm>

namespace bunny {
// Implement execute_impl for host tests without dragging in all of bunny_sdk.cpp
CommandCapability* CommandBuilder::execute_impl(CommandExecuteFn exec_fn) {
    auto* cap = new CommandCapability(_name, _meta, std::move(exec_fn));
    Registry::instance().register_capability(cap);
    return cap;
}
} // namespace bunny

// Static states and tracking flags for dispatcher tests
static std::string s_disp_fan_state = "OFF";
static double s_disp_brightness = 50.0;
static bool s_void_params_called = false;
static bool s_void_noargs_called = false;
static bool s_bool_accept_called = false;
static bool s_bool_reject_called = false;

static void setup_dispatcher_test_capabilities()
{
    static bool s_initialized = false;
    if (s_initialized) return;
    s_initialized = true;

    // 1. State: fanState (STRING)
    bunny::Metadata fan_meta;
    fan_meta.description = "Fan state";
    auto* fan_state = new bunny::StateCapability("fanState", fan_meta, bunny::Type::STRING,
        []() -> const char* { return s_disp_fan_state.c_str(); },
        [](const char* val) {
            if (val) s_disp_fan_state = val;
        }
    );
    bunny::Registry::instance().register_capability(fan_state);

    // 2. State: brightness (NUMBER) with clamp in setter for effective value test
    bunny::Metadata bright_meta;
    bright_meta.description = "Display brightness (0-100)";
    auto* bright_state = new bunny::StateCapability("brightness", bright_meta, bunny::Type::NUMBER,
        []() -> const char* {
            static char buf[32];
            snprintf(buf, sizeof(buf), "%.1f", s_disp_brightness);
            return buf;
        },
        [](const char* val) {
            if (val) {
                double v = atof(val);
                if (v < 0.0) v = 0.0;
                if (v > 100.0) v = 100.0;
                s_disp_brightness = v;
            }
        }
    );
    bunny::Registry::instance().register_capability(bright_state);

    // 3. State: readOnlyState (STRING) without setter (nullptr)
    bunny::Metadata ro_meta;
    ro_meta.description = "Read only device state";
    auto* ro_state = new bunny::StateCapability("readOnlyState", ro_meta, bunny::Type::STRING,
        []() -> const char* { return "CONSTANT_VALUE"; },
        nullptr
    );
    bunny::Registry::instance().register_capability(ro_state);

    // State: asyncState (STRING) for awaitResponse:false tests
    bunny::Metadata async_meta;
    async_meta.description = "Async state for awaitResponse tests";
    auto* async_state = new bunny::StateCapability("asyncState", async_meta, bunny::Type::STRING,
        []() -> const char* { return s_disp_fan_state.c_str(); },
        [](const char* val) {
            if (val) s_disp_fan_state = val;
        }
    );
    bunny::Registry::instance().register_capability(async_state);

    // 4. Command with required params
    bunny::Metadata req_meta;
    req_meta.description = "Command requiring param 'token'";
    req_meta.params[req_meta.param_count++] = {"token", bunny::Type::STRING, "Authentication token", true};
    auto* req_cmd = new bunny::CommandCapability("cmdWithRequiredParam", req_meta, [](const bunny::Params&) -> bool {
        return true;
    });
    bunny::Registry::instance().register_capability(req_cmd);

    // 5. CommandBuilder test: void(const Params&)
    bunny::CommandBuilder("cmdVoidParams")
        .description("Command with void(const Params&)")
        .execute([](const bunny::Params& p) {
            (void)p;
            s_void_params_called = true;
        });

    // 6. CommandBuilder test: void()
    bunny::CommandBuilder("cmdVoidNoArgs")
        .description("Command with void()")
        .execute([]() {
            s_void_noargs_called = true;
        });

    // 7. CommandBuilder test: bool(const Params&) returning true
    bunny::CommandBuilder("cmdBoolAccept")
        .description("Command with bool returning true")
        .execute([](const bunny::Params& p) -> bool {
            (void)p;
            s_bool_accept_called = true;
            return true;
        });

    // 8. CommandBuilder test: bool(const Params&) returning false (should trigger INVALID_PARAMS)
    bunny::CommandBuilder("cmdBoolReject")
        .description("Command with bool returning false")
        .execute([](const bunny::Params& p) -> bool {
            (void)p;
            s_bool_reject_called = true;
            return false;
        });
}

// ─────────────────────────────────────────────────────────────────────────────
// Error Code Tests: INVALID_PARAMS, UNKNOWN_METHOD, UNKNOWN_STATE, PARSE_ERROR
// ─────────────────────────────────────────────────────────────────────────────

TEST_CASE(test_dispatcher_error_invalid_params_missing_method)
{
    setup_dispatcher_test_capabilities();
    const char* in = "{\"type\":\"COMMAND\",\"messageId\":\"err_m1\",\"payload\":{\"params\":{}}}";
    char* res = bunny_protocol_handle_incoming(in);
    ASSERT_TRUE(res != nullptr);

    JsonDocument doc;
    deserializeJson(doc, res);
    ASSERT_STR_EQ(doc["type"].as<const char*>(), "ERROR");
    ASSERT_STR_EQ(doc["payload"]["code"].as<const char*>(), "INVALID_PARAMS");
    ASSERT_STR_EQ(doc["payload"]["category"].as<const char*>(), "validation");
    ASSERT_FALSE(doc["payload"]["retryable"].as<bool>());
    bunny_protocol_free_message(res);
}

TEST_CASE(test_dispatcher_error_invalid_params_missing_params)
{
    setup_dispatcher_test_capabilities();
    const char* in = "{\"type\":\"COMMAND\",\"messageId\":\"err_m2\",\"payload\":{\"method\":\"cmdVoidNoArgs\"}}";
    char* res = bunny_protocol_handle_incoming(in);
    ASSERT_TRUE(res != nullptr);

    JsonDocument doc;
    deserializeJson(doc, res);
    ASSERT_STR_EQ(doc["type"].as<const char*>(), "ERROR");
    ASSERT_STR_EQ(doc["payload"]["code"].as<const char*>(), "INVALID_PARAMS");
    bunny_protocol_free_message(res);
}

TEST_CASE(test_dispatcher_error_invalid_params_missing_required_arg)
{
    setup_dispatcher_test_capabilities();
    const char* in = "{\"type\":\"COMMAND\",\"messageId\":\"err_m3\",\"payload\":{\"method\":\"cmdWithRequiredParam\",\"params\":{}}}";
    char* res = bunny_protocol_handle_incoming(in);
    ASSERT_TRUE(res != nullptr);

    JsonDocument doc;
    deserializeJson(doc, res);
    ASSERT_STR_EQ(doc["type"].as<const char*>(), "ERROR");
    ASSERT_STR_EQ(doc["payload"]["code"].as<const char*>(), "INVALID_PARAMS");
    bunny_protocol_free_message(res);
}

TEST_CASE(test_dispatcher_error_unknown_method)
{
    setup_dispatcher_test_capabilities();
    const char* in = "{\"type\":\"COMMAND\",\"messageId\":\"err_unk_m\",\"payload\":{\"method\":\"totallyFakeMethod123\",\"params\":{}}}";
    char* res = bunny_protocol_handle_incoming(in);
    ASSERT_TRUE(res != nullptr);

    JsonDocument doc;
    deserializeJson(doc, res);
    ASSERT_STR_EQ(doc["type"].as<const char*>(), "ERROR");
    ASSERT_STR_EQ(doc["payload"]["code"].as<const char*>(), "UNKNOWN_METHOD");
    ASSERT_STR_EQ(doc["payload"]["category"].as<const char*>(), "validation");
    bunny_protocol_free_message(res);
}

TEST_CASE(test_dispatcher_error_unknown_state_get)
{
    setup_dispatcher_test_capabilities();
    const char* in = "{\"type\":\"REQUEST\",\"messageId\":\"err_unk_s_get\",\"payload\":{\"method\":\"getState:nonExistentState\"}}";
    char* res = bunny_protocol_handle_incoming(in);
    ASSERT_TRUE(res != nullptr);

    JsonDocument doc;
    deserializeJson(doc, res);
    ASSERT_STR_EQ(doc["type"].as<const char*>(), "ERROR");
    ASSERT_STR_EQ(doc["payload"]["code"].as<const char*>(), "UNKNOWN_STATE");
    ASSERT_STR_EQ(doc["payload"]["category"].as<const char*>(), "validation");
    bunny_protocol_free_message(res);
}

TEST_CASE(test_dispatcher_error_unknown_state_set)
{
    setup_dispatcher_test_capabilities();
    const char* in = "{\"type\":\"COMMAND\",\"messageId\":\"err_unk_s_set\",\"payload\":{\"method\":\"setState:nonExistentState\",\"params\":{\"value\":\"ON\"}}}";
    char* res = bunny_protocol_handle_incoming(in);
    ASSERT_TRUE(res != nullptr);

    JsonDocument doc;
    deserializeJson(doc, res);
    ASSERT_STR_EQ(doc["type"].as<const char*>(), "ERROR");
    ASSERT_STR_EQ(doc["payload"]["code"].as<const char*>(), "UNKNOWN_STATE");
    ASSERT_STR_EQ(doc["payload"]["category"].as<const char*>(), "validation");
    bunny_protocol_free_message(res);
}

TEST_CASE(test_dispatcher_error_parse_error_malformed_json)
{
    const char* in = "{not-valid-json!#$";
    char* res = bunny_protocol_handle_incoming(in);
    ASSERT_TRUE(res != nullptr);

    JsonDocument doc;
    deserializeJson(doc, res);
    ASSERT_STR_EQ(doc["type"].as<const char*>(), "ERROR");
    ASSERT_STR_EQ(doc["payload"]["code"].as<const char*>(), "PARSE_ERROR");
    ASSERT_STR_EQ(doc["payload"]["category"].as<const char*>(), "protocol");
    bunny_protocol_free_message(res);
}

TEST_CASE(test_dispatcher_error_parse_error_unsupported_type)
{
    const char* in = "{\"type\":\"UNSUPPORTED_TYPE_XYZ\",\"messageId\":\"m_bad\",\"payload\":{}}";
    char* res = bunny_protocol_handle_incoming(in);
    ASSERT_TRUE(res != nullptr);

    JsonDocument doc;
    deserializeJson(doc, res);
    ASSERT_STR_EQ(doc["type"].as<const char*>(), "ERROR");
    ASSERT_STR_EQ(doc["payload"]["code"].as<const char*>(), "PARSE_ERROR");
    bunny_protocol_free_message(res);
}

// ─────────────────────────────────────────────────────────────────────────────
// setState Tests: Success, Type Validation, Missing Value, Read-Only, Effective Value
// ─────────────────────────────────────────────────────────────────────────────

TEST_CASE(test_dispatcher_set_state_string_success)
{
    setup_dispatcher_test_capabilities();
    s_disp_fan_state = "OFF";

    const char* in_set = "{\"type\":\"COMMAND\",\"messageId\":\"set_fan_01\",\"payload\":{\"method\":\"setState:fanState\",\"params\":{\"value\":\"ON\"}}}";
    char* res_set = bunny_protocol_handle_incoming(in_set);
    ASSERT_TRUE(res_set != nullptr);

    JsonDocument doc_set;
    deserializeJson(doc_set, res_set);
    ASSERT_STR_EQ(doc_set["type"].as<const char*>(), "RESPONSE");
    ASSERT_STR_EQ(doc_set["correlationId"].as<const char*>(), "set_fan_01");
    ASSERT_STR_EQ(doc_set["payload"]["status"].as<const char*>(), "success");
    ASSERT_STR_EQ(doc_set["payload"]["data"]["state"].as<const char*>(), "fanState");
    ASSERT_STR_EQ(doc_set["payload"]["data"]["value"].as<const char*>(), "ON");
    bunny_protocol_free_message(res_set);

    // Verify getState reflects the change
    const char* in_get = "{\"type\":\"REQUEST\",\"messageId\":\"get_fan_01\",\"payload\":{\"method\":\"getState:fanState\"}}";
    char* res_get = bunny_protocol_handle_incoming(in_get);
    ASSERT_TRUE(res_get != nullptr);

    JsonDocument doc_get;
    deserializeJson(doc_get, res_get);
    ASSERT_STR_EQ(doc_get["payload"]["data"]["value"].as<const char*>(), "ON");
    bunny_protocol_free_message(res_get);
}

TEST_CASE(test_dispatcher_set_state_missing_value_param)
{
    setup_dispatcher_test_capabilities();
    // params missing "value" key
    const char* in = "{\"type\":\"COMMAND\",\"messageId\":\"set_miss_val\",\"payload\":{\"method\":\"setState:fanState\",\"params\":{\"wrongKey\":\"ON\"}}}";
    char* res = bunny_protocol_handle_incoming(in);
    ASSERT_TRUE(res != nullptr);

    JsonDocument doc;
    deserializeJson(doc, res);
    ASSERT_STR_EQ(doc["type"].as<const char*>(), "ERROR");
    ASSERT_STR_EQ(doc["payload"]["code"].as<const char*>(), "INVALID_PARAMS");
    ASSERT_STR_EQ(doc["payload"]["category"].as<const char*>(), "validation");
    ASSERT_STR_EQ(doc["payload"]["message"].as<const char*>(), "setState requires payload.params.value");
    bunny_protocol_free_message(res);
}

TEST_CASE(test_dispatcher_set_state_invalid_param_type)
{
    setup_dispatcher_test_capabilities();
    // fanState expects STRING; send an object
    const char* in = "{\"type\":\"COMMAND\",\"messageId\":\"set_inv_type\",\"payload\":{\"method\":\"setState:fanState\",\"params\":{\"value\":{\"nested\":\"not_a_string\"}}}}";
    char* res = bunny_protocol_handle_incoming(in);
    ASSERT_TRUE(res != nullptr);

    JsonDocument doc;
    deserializeJson(doc, res);
    ASSERT_STR_EQ(doc["type"].as<const char*>(), "ERROR");
    ASSERT_STR_EQ(doc["payload"]["code"].as<const char*>(), "INVALID_PARAMS");
    bunny_protocol_free_message(res);
}

TEST_CASE(test_dispatcher_set_state_read_only_rejected)
{
    setup_dispatcher_test_capabilities();
    const char* in = "{\"type\":\"COMMAND\",\"messageId\":\"set_ro\",\"payload\":{\"method\":\"setState:readOnlyState\",\"params\":{\"value\":\"NEW_VAL\"}}}";
    char* res = bunny_protocol_handle_incoming(in);
    ASSERT_TRUE(res != nullptr);

    JsonDocument doc;
    deserializeJson(doc, res);
    ASSERT_STR_EQ(doc["type"].as<const char*>(), "ERROR");
    ASSERT_STR_EQ(doc["payload"]["code"].as<const char*>(), "INVALID_PARAMS");
    bunny_protocol_free_message(res);
}

TEST_CASE(test_dispatcher_set_state_effective_value_clamping)
{
    setup_dispatcher_test_capabilities();
    s_disp_brightness = 50.0;

    // Set brightness to 300; setter clamps to 100.0. Response must return effective value (100.0).
    const char* in = "{\"type\":\"COMMAND\",\"messageId\":\"set_bright_300\",\"payload\":{\"method\":\"setState:brightness\",\"params\":{\"value\":300}}}";
    char* res = bunny_protocol_handle_incoming(in);
    ASSERT_TRUE(res != nullptr);

    JsonDocument doc;
    deserializeJson(doc, res);
    ASSERT_STR_EQ(doc["type"].as<const char*>(), "RESPONSE");
    ASSERT_STR_EQ(doc["payload"]["status"].as<const char*>(), "success");
    ASSERT_STR_EQ(doc["payload"]["data"]["state"].as<const char*>(), "brightness");
    // Verify effective value is clamped to 100.0, NOT 300
    ASSERT_DOUBLE_EQ(doc["payload"]["data"]["value"].as<double>(), 100.0);
    bunny_protocol_free_message(res);

    // Verify getState:brightness returns the clamped value
    const char* in_get = "{\"type\":\"REQUEST\",\"messageId\":\"get_bright_01\",\"payload\":{\"method\":\"getState:brightness\"}}";
    char* res_get = bunny_protocol_handle_incoming(in_get);
    ASSERT_TRUE(res_get != nullptr);

    JsonDocument doc_get;
    deserializeJson(doc_get, res_get);
    ASSERT_DOUBLE_EQ(doc_get["payload"]["data"]["value"].as<double>(), 100.0);
    bunny_protocol_free_message(res_get);
}

// ─────────────────────────────────────────────────────────────────────────────
// CommandBuilder::execute Overloads Tests: void(const Params&), void(), bool(const Params&)
// ─────────────────────────────────────────────────────────────────────────────

TEST_CASE(test_dispatcher_command_builder_void_params)
{
    setup_dispatcher_test_capabilities();
    s_void_params_called = false;

    const char* in = "{\"type\":\"COMMAND\",\"messageId\":\"cmd_vp_1\",\"payload\":{\"method\":\"cmdVoidParams\",\"params\":{}}}";
    char* res = bunny_protocol_handle_incoming(in);
    ASSERT_TRUE(res != nullptr);

    JsonDocument doc;
    deserializeJson(doc, res);
    ASSERT_STR_EQ(doc["type"].as<const char*>(), "RESPONSE");
    ASSERT_STR_EQ(doc["payload"]["status"].as<const char*>(), "success");
    ASSERT_TRUE(s_void_params_called);
    bunny_protocol_free_message(res);
}

TEST_CASE(test_dispatcher_command_builder_void_noargs)
{
    setup_dispatcher_test_capabilities();
    s_void_noargs_called = false;

    const char* in = "{\"type\":\"COMMAND\",\"messageId\":\"cmd_vna_1\",\"payload\":{\"method\":\"cmdVoidNoArgs\",\"params\":{}}}";
    char* res = bunny_protocol_handle_incoming(in);
    ASSERT_TRUE(res != nullptr);

    JsonDocument doc;
    deserializeJson(doc, res);
    ASSERT_STR_EQ(doc["type"].as<const char*>(), "RESPONSE");
    ASSERT_STR_EQ(doc["payload"]["status"].as<const char*>(), "success");
    ASSERT_TRUE(s_void_noargs_called);
    bunny_protocol_free_message(res);
}

TEST_CASE(test_dispatcher_command_builder_bool_accept)
{
    setup_dispatcher_test_capabilities();
    s_bool_accept_called = false;

    const char* in = "{\"type\":\"COMMAND\",\"messageId\":\"cmd_ba_1\",\"payload\":{\"method\":\"cmdBoolAccept\",\"params\":{}}}";
    char* res = bunny_protocol_handle_incoming(in);
    ASSERT_TRUE(res != nullptr);

    JsonDocument doc;
    deserializeJson(doc, res);
    ASSERT_STR_EQ(doc["type"].as<const char*>(), "RESPONSE");
    ASSERT_STR_EQ(doc["payload"]["status"].as<const char*>(), "success");
    ASSERT_TRUE(s_bool_accept_called);
    bunny_protocol_free_message(res);
}

TEST_CASE(test_dispatcher_command_builder_bool_reject)
{
    setup_dispatcher_test_capabilities();
    s_bool_reject_called = false;

    const char* in = "{\"type\":\"COMMAND\",\"messageId\":\"cmd_br_1\",\"payload\":{\"method\":\"cmdBoolReject\",\"params\":{}}}";
    char* res = bunny_protocol_handle_incoming(in);
    ASSERT_TRUE(res != nullptr);

    JsonDocument doc;
    deserializeJson(doc, res);
    // Returning false in execute lambda MUST result in ERROR with INVALID_PARAMS
    ASSERT_STR_EQ(doc["type"].as<const char*>(), "ERROR");
    ASSERT_STR_EQ(doc["payload"]["code"].as<const char*>(), "INVALID_PARAMS");
    ASSERT_STR_EQ(doc["payload"]["category"].as<const char*>(), "validation");
    ASSERT_TRUE(s_bool_reject_called);
    bunny_protocol_free_message(res);
}

// ─────────────────────────────────────────────────────────────────────────────
// Envelope Context Propagation (instanceId, stepId)
// ─────────────────────────────────────────────────────────────────────────────

TEST_CASE(test_dispatcher_envelope_context_propagation)
{
    setup_dispatcher_test_capabilities();

    const char* in = "{\"type\":\"COMMAND\",\"messageId\":\"ctx_001\",\"instanceId\":\"inst_abc\",\"stepId\":\"step_xyz\",\"payload\":{\"method\":\"cmdVoidNoArgs\",\"params\":{}}}";
    char* res = bunny_protocol_handle_incoming(in);
    ASSERT_TRUE(res != nullptr);

    JsonDocument doc;
    deserializeJson(doc, res);
    ASSERT_STR_EQ(doc["type"].as<const char*>(), "RESPONSE");
    ASSERT_STR_EQ(doc["correlationId"].as<const char*>(), "ctx_001");
    ASSERT_STR_EQ(doc["instanceId"].as<const char*>(), "inst_abc");
    ASSERT_STR_EQ(doc["stepId"].as<const char*>(), "step_xyz");
    ASSERT_STR_EQ(doc["deviceId"].as<const char*>(), "esp32-001");
    bunny_protocol_free_message(res);
}

// ─────────────────────────────────────────────────────────────────────────────
// awaitResponse: false Tests (Command and setState)
// ─────────────────────────────────────────────────────────────────────────────

TEST_CASE(test_dispatcher_command_await_response_false)
{
    setup_dispatcher_test_capabilities();
    s_void_noargs_called = false;

    const char* in = "{\"type\":\"COMMAND\",\"messageId\":\"cmd_no_wait\",\"payload\":{\"method\":\"cmdVoidNoArgs\",\"params\":{},\"awaitResponse\":false}}";
    char* res = bunny_protocol_handle_incoming(in);
    ASSERT_TRUE(res == nullptr);
    ASSERT_TRUE(s_void_noargs_called);
}

TEST_CASE(test_dispatcher_set_state_await_response_false)
{
    setup_dispatcher_test_capabilities();
    s_disp_fan_state = "OFF";

    const char* in = "{\"type\":\"COMMAND\",\"messageId\":\"set_no_wait\",\"payload\":{\"method\":\"setState:asyncState\",\"params\":{\"value\":\"ON\"},\"awaitResponse\":false}}";
    char* res = bunny_protocol_handle_incoming(in);
    ASSERT_TRUE(res == nullptr);
    ASSERT_STR_EQ(s_disp_fan_state.c_str(), "ON");

    // Double-check with a getState request
    const char* in_get = "{\"type\":\"REQUEST\",\"messageId\":\"get_after_no_wait\",\"payload\":{\"method\":\"getState:asyncState\"}}";
    char* res_get = bunny_protocol_handle_incoming(in_get);
    ASSERT_TRUE(res_get != nullptr);

    JsonDocument doc;
    deserializeJson(doc, res_get);
    ASSERT_STR_EQ(doc["payload"]["data"]["value"].as<const char*>(), "ON");
    bunny_protocol_free_message(res_get);
}

void run_dispatcher_tests()
{
    RUN_TEST(test_dispatcher_error_invalid_params_missing_method);
    RUN_TEST(test_dispatcher_error_invalid_params_missing_params);
    RUN_TEST(test_dispatcher_error_invalid_params_missing_required_arg);
    RUN_TEST(test_dispatcher_error_unknown_method);
    RUN_TEST(test_dispatcher_error_unknown_state_get);
    RUN_TEST(test_dispatcher_error_unknown_state_set);
    RUN_TEST(test_dispatcher_error_parse_error_malformed_json);
    RUN_TEST(test_dispatcher_error_parse_error_unsupported_type);
    RUN_TEST(test_dispatcher_set_state_string_success);
    RUN_TEST(test_dispatcher_set_state_missing_value_param);
    RUN_TEST(test_dispatcher_set_state_invalid_param_type);
    RUN_TEST(test_dispatcher_set_state_read_only_rejected);
    RUN_TEST(test_dispatcher_set_state_effective_value_clamping);
    RUN_TEST(test_dispatcher_command_builder_void_params);
    RUN_TEST(test_dispatcher_command_builder_void_noargs);
    RUN_TEST(test_dispatcher_command_builder_bool_accept);
    RUN_TEST(test_dispatcher_command_builder_bool_reject);
    RUN_TEST(test_dispatcher_envelope_context_propagation);
    RUN_TEST(test_dispatcher_command_await_response_false);
    RUN_TEST(test_dispatcher_set_state_await_response_false);
}

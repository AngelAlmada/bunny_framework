#include "test_framework.h"
#include "registry/registry.h"
#include "builder/command_builder.h"
#include "builder/sensor_builder.h"
#include "builder/event_builder.h"
#include "builder/state_builder.h"
#include <ArduinoJson.h>
#include <vector>
#include <string>

using namespace bunny;

TEST_CASE(test_registry_full_returns_nullptr_and_does_not_leak)
{
    Registry::instance().reset_for_test();
    ASSERT_EQ(Registry::instance().count(), 0);

    // Register 32 capabilities
    for (size_t i = 0; i < MAX_CAPABILITIES; ++i) {
        char* name_buf = new char[32];
        snprintf(name_buf, 32, "cmd_%zu", i);
        CommandCapability* cap = CommandBuilder(name_buf).execute([]() {});
        ASSERT_TRUE(cap != nullptr);
    }

    ASSERT_EQ(Registry::instance().count(), MAX_CAPABILITIES);

    // 33rd capability should return nullptr and NOT increase count
    CommandCapability* cap33 = CommandBuilder("cmd_overflow").execute([]() {});
    ASSERT_TRUE(cap33 == nullptr);
    ASSERT_EQ(Registry::instance().count(), MAX_CAPABILITIES);

    Registry::instance().reset_for_test();
    ASSERT_EQ(Registry::instance().count(), 0);
}

TEST_CASE(test_heavy_capability_dynamic_fallback)
{
    Registry::instance().reset_for_test();

    // Create a 300-char string for parameter descriptions
    std::string long_desc(300, 'X');

    CommandBuilder builder("heavy_command");
    builder.description("A command with 8 heavy parameters exceeding 512 bytes");
    for (int i = 0; i < 8; ++i) {
        char* pname = new char[16];
        snprintf(pname, 16, "param_%d", i);
        builder.param(pname, Type::STRING, long_desc.c_str(), true);
    }

    CommandCapability* cap = builder.execute([]() {});
    ASSERT_TRUE(cap != nullptr);
    ASSERT_EQ(Registry::instance().count(), 1);

    // Serialize capability into manifest buffer (8192 bytes, same as network.c)
    char manifest_buf[8192] = {};
    size_t written = Registry::instance().serialize_capabilities(manifest_buf, sizeof(manifest_buf));
    ASSERT_TRUE(written > 512); // Must exceed stack fast-path

    // Validate valid JSON with ArduinoJson
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, manifest_buf);
    ASSERT_EQ(err, DeserializationError::Ok);

    ASSERT_TRUE(doc["commands"].is<JsonArray>());
    JsonArray commands = doc["commands"].as<JsonArray>();
    ASSERT_EQ(commands.size(), 1);
    ASSERT_STR_EQ(commands[0]["name"].as<const char*>(), "heavy_command");

    JsonArray params = commands[0]["params"].as<JsonArray>();
    ASSERT_EQ(params.size(), 8);
    ASSERT_STR_EQ(params[0]["description"].as<const char*>(), long_desc.c_str());

    Registry::instance().reset_for_test();
}

TEST_CASE(test_tricky_name_escaping_and_length)
{
    Registry::instance().reset_for_test();

    // Name > 64 chars with quotes and backslashes
    const char* tricky_name = "test/\"sensor\"\\with\\backslash_and_quotes_longer_than_sixty_four_characters_for_boundary_check";
    ASSERT_TRUE(strlen(tricky_name) > 64);

    SensorCapability* cap = SensorBuilder(tricky_name)
        .description("Testing quotes and backslashes escaping")
        .returns(Type::NUMBER)
        .build([]() -> double { return 42.0; });

    ASSERT_TRUE(cap != nullptr);

    char manifest_buf[2048] = {};
    size_t written = Registry::instance().serialize_capabilities(manifest_buf, sizeof(manifest_buf));
    ASSERT_TRUE(written > 0);

    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, manifest_buf);
    ASSERT_EQ(err, DeserializationError::Ok);

    ASSERT_TRUE(doc["sensors"].is<JsonArray>());
    JsonArray sensors = doc["sensors"].as<JsonArray>();
    ASSERT_EQ(sensors.size(), 1);
    ASSERT_STR_EQ(sensors[0]["name"].as<const char*>(), tricky_name);

    Registry::instance().reset_for_test();
}

TEST_CASE(test_limits_discarding_excess_items)
{
    Registry::instance().reset_for_test();

    CommandBuilder builder("limit_test_cmd");
    // Add 9 params (MAX_PARAMS is 8)
    for (int i = 0; i < 9; ++i) {
        char* pname = new char[16];
        snprintf(pname, 16, "p%d", i);
        builder.param(pname, Type::STRING);
    }
    // Add 9 tags (MAX_TAGS is 8)
    for (int i = 0; i < 9; ++i) {
        char* tname = new char[16];
        snprintf(tname, 16, "t%d", i);
        builder.tag(tname);
    }
    // Add 9 affects (MAX_AFFECTS is 8)
    for (int i = 0; i < 9; ++i) {
        char* aname = new char[16];
        snprintf(aname, 16, "a%d", i);
        builder.affects(aname);
    }

    CommandCapability* cap = builder.execute([]() {});
    ASSERT_TRUE(cap != nullptr);

    char manifest_buf[2048] = {};
    size_t written = Registry::instance().serialize_capabilities(manifest_buf, sizeof(manifest_buf));
    ASSERT_TRUE(written > 0);

    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, manifest_buf);
    ASSERT_EQ(err, DeserializationError::Ok);

    JsonObject cmd = doc["commands"][0];
    ASSERT_EQ(cmd["params"].as<JsonArray>().size(), 8);
    ASSERT_EQ(cmd["tags"].as<JsonArray>().size(), 8);
    ASSERT_EQ(cmd["affects"].as<JsonArray>().size(), 8);

    Registry::instance().reset_for_test();
}

TEST_CASE(test_manifest_buffer_too_small_clean_omission)
{
    Registry::instance().reset_for_test();

    CommandCapability* cap = CommandBuilder("a_command_that_wont_fit")
        .description("Testing small buffer omission")
        .execute([]() {});
    ASSERT_TRUE(cap != nullptr);

    // Provide a buffer of only 25 bytes. The command JSON is ~50 bytes.
    // It should be omitted cleanly without corrupting JSON.
    char small_buf[25] = {};
    size_t written = Registry::instance().serialize_capabilities(small_buf, sizeof(small_buf));
    ASSERT_TRUE(written > 0);
    ASSERT_STR_EQ(small_buf, "{}");

    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, small_buf);
    ASSERT_EQ(err, DeserializationError::Ok);

    Registry::instance().reset_for_test();
}

void run_registry_tests()
{
    RUN_TEST(test_registry_full_returns_nullptr_and_does_not_leak);
    RUN_TEST(test_heavy_capability_dynamic_fallback);
    RUN_TEST(test_tricky_name_escaping_and_length);
    RUN_TEST(test_limits_discarding_excess_items);
    RUN_TEST(test_manifest_buffer_too_small_clean_omission);
}

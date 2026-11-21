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

static const char* const TEST_CAP_NAMES[32] = {
    "c00", "c01", "c02", "c03", "c04", "c05", "c06", "c07",
    "c08", "c09", "c10", "c11", "c12", "c13", "c14", "c15",
    "c16", "c17", "c18", "c19", "c20", "c21", "c22", "c23",
    "c24", "c25", "c26", "c27", "c28", "c29", "c30", "c31"
};

TEST_CASE(test_registry_full_returns_nullptr_and_does_not_leak)
{
    Registry::instance().reset_for_test();
    ASSERT_EQ(Registry::instance().count(), 0);

    // Register 32 capabilities using static string literals (no test-side heap allocations)
    for (size_t i = 0; i < MAX_CAPABILITIES; ++i) {
        CommandCapability* cap = CommandBuilder(TEST_CAP_NAMES[i]).execute([]() {});
        ASSERT_TRUE(cap != nullptr);
    }

    ASSERT_EQ(Registry::instance().count(), MAX_CAPABILITIES);

    // 1. CommandBuilder: 33rd capability must return nullptr and have 0 net allocations
    size_t allocs_before = bunny_test::g_alloc_count;
    size_t deallocs_before = bunny_test::g_dealloc_count;

    CommandCapability* cap33 = CommandBuilder("cmd_overflow").execute([]() {});
    ASSERT_TRUE(cap33 == nullptr);
    ASSERT_EQ(Registry::instance().count(), MAX_CAPABILITIES);

    size_t net_allocs = (bunny_test::g_alloc_count - allocs_before) - (bunny_test::g_dealloc_count - deallocs_before);
    ASSERT_EQ(net_allocs, 0);

    // 2. SensorBuilder: registration on full registry must delete object and return nullptr
    allocs_before = bunny_test::g_alloc_count;
    deallocs_before = bunny_test::g_dealloc_count;

    SensorCapability* s_cap = SensorBuilder("sensor_overflow").build([]() -> double { return 0.0; });
    ASSERT_TRUE(s_cap == nullptr);
    ASSERT_EQ(Registry::instance().count(), MAX_CAPABILITIES);

    net_allocs = (bunny_test::g_alloc_count - allocs_before) - (bunny_test::g_dealloc_count - deallocs_before);
    ASSERT_EQ(net_allocs, 0);

    // 3. EventBuilder: registration on full registry must delete object and return nullptr
    allocs_before = bunny_test::g_alloc_count;
    deallocs_before = bunny_test::g_dealloc_count;

    EventCapability* e_cap = EventBuilder("event_overflow").build();
    ASSERT_TRUE(e_cap == nullptr);
    ASSERT_EQ(Registry::instance().count(), MAX_CAPABILITIES);

    net_allocs = (bunny_test::g_alloc_count - allocs_before) - (bunny_test::g_dealloc_count - deallocs_before);
    ASSERT_EQ(net_allocs, 0);

    // 4. StateBuilder: registration on full registry must delete object and return nullptr
    allocs_before = bunny_test::g_alloc_count;
    deallocs_before = bunny_test::g_dealloc_count;

    StateCapability* st_cap = StateBuilder("state_overflow", Type::STRING).build();
    ASSERT_TRUE(st_cap == nullptr);
    ASSERT_EQ(Registry::instance().count(), MAX_CAPABILITIES);

    net_allocs = (bunny_test::g_alloc_count - allocs_before) - (bunny_test::g_dealloc_count - deallocs_before);
    ASSERT_EQ(net_allocs, 0);

    Registry::instance().reset_for_test();
    ASSERT_EQ(Registry::instance().count(), 0);
}

TEST_CASE(test_heavy_capability_dynamic_fallback)
{
    Registry::instance().reset_for_test();

    // Create a 300-char string for parameter descriptions
    std::string long_desc(300, 'X');

    static const char* const P_NAMES[8] = {
        "p0", "p1", "p2", "p3", "p4", "p5", "p6", "p7"
    };

    CommandBuilder builder("heavy_command");
    builder.description("A command with 8 heavy parameters exceeding 512 bytes");
    for (int i = 0; i < 8; ++i) {
        builder.param(P_NAMES[i], Type::STRING, long_desc.c_str(), true);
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

    static const char* const ITEMS[9] = {
        "i0", "i1", "i2", "i3", "i4", "i5", "i6", "i7", "i8"
    };

    CommandBuilder builder("limit_test_cmd");
    // Add 9 params (MAX_PARAMS is 8)
    for (int i = 0; i < 9; ++i) {
        builder.param(ITEMS[i], Type::STRING);
    }
    // Add 9 tags (MAX_TAGS is 8)
    for (int i = 0; i < 9; ++i) {
        builder.tag(ITEMS[i]);
    }
    // Add 9 affects (MAX_AFFECTS is 8)
    for (int i = 0; i < 9; ++i) {
        builder.affects(ITEMS[i]);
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

TEST_CASE(test_manifest_includes_returns_void)
{
    Registry::instance().reset_for_test();

    // 1. Command without explicit returns -> defaults to VOID
    CommandCapability* cmd = CommandBuilder("test_void_cmd")
        .description("A void command")
        .execute([]() {});
    ASSERT_TRUE(cmd != nullptr);

    // 2. Command with explicit return
    CommandCapability* cmd_num = CommandBuilder("test_num_cmd")
        .returns(Type::NUMBER)
        .execute([]() {});
    ASSERT_TRUE(cmd_num != nullptr);

    // 3. Event without explicit returns -> defaults to VOID
    EventCapability* evt = EventBuilder("test_void_event")
        .description("A void event")
        .build();
    ASSERT_TRUE(evt != nullptr);

    // 4. Command without description and without return -> tests leading comma avoidance with VOID
    CommandCapability* cmd_nodesc = CommandBuilder("test_no_desc_cmd")
        .execute([]() {});
    ASSERT_TRUE(cmd_nodesc != nullptr);

    char manifest_buf[2048] = {};
    size_t written = Registry::instance().serialize_capabilities(manifest_buf, sizeof(manifest_buf));
    ASSERT_TRUE(written > 0);

    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, manifest_buf);
    ASSERT_EQ(err, DeserializationError::Ok);

    JsonArray commands = doc["commands"].as<JsonArray>();
    ASSERT_EQ(commands.size(), 3);
    ASSERT_STR_EQ(commands[0]["returns"].as<const char*>(), "void");
    ASSERT_STR_EQ(commands[1]["returns"].as<const char*>(), "number");
    ASSERT_STR_EQ(commands[2]["returns"].as<const char*>(), "void");

    JsonArray events = doc["events"].as<JsonArray>();
    ASSERT_EQ(events.size(), 1);
    ASSERT_STR_EQ(events[0]["returns"].as<const char*>(), "void");

    Registry::instance().reset_for_test();
}

void run_registry_tests()
{
    RUN_TEST(test_registry_full_returns_nullptr_and_does_not_leak);
    RUN_TEST(test_heavy_capability_dynamic_fallback);
    RUN_TEST(test_tricky_name_escaping_and_length);
    RUN_TEST(test_limits_discarding_excess_items);
    RUN_TEST(test_manifest_buffer_too_small_clean_omission);
    RUN_TEST(test_manifest_includes_returns_void);
}

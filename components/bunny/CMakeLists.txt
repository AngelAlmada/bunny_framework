# Check for user configuration file
if(NOT EXISTS "${PROJECT_DIR}/config/device.json")
    message(FATAL_ERROR
        "\n====================================================================\n"
        "ERROR: No se encontro el archivo de configuracion 'config/device.json'.\n"
        "Copia 'config/device.example.json' a 'config/device.json' y configura\n"
        "tus credenciales WiFi y parametros del dispositivo:\n\n"
        "  cp config/device.example.json config/device.json\n"
        "====================================================================\n"
    )
endif()

# Read user config at build-time so firmware defaults match config/device.json.
file(READ "${PROJECT_DIR}/config/device.json" BUNNY_DEVICE_JSON)
string(JSON BUNNY_DEVICE_ID GET "${BUNNY_DEVICE_JSON}" device id)
string(JSON BUNNY_DEVICE_NAME GET "${BUNNY_DEVICE_JSON}" device name)
string(JSON BUNNY_DEVICE_DESCRIPTION GET "${BUNNY_DEVICE_JSON}" device description)
string(JSON BUNNY_DEVICE_TYPE GET "${BUNNY_DEVICE_JSON}" device type)
string(JSON BUNNY_DEVICE_VERSION GET "${BUNNY_DEVICE_JSON}" device version)
string(JSON BUNNY_WIFI_SSID GET "${BUNNY_DEVICE_JSON}" network wifi ssid)
string(JSON BUNNY_WIFI_PASSWORD GET "${BUNNY_DEVICE_JSON}" network wifi password)
string(JSON BUNNY_WIFI_AUTH_TYPE GET "${BUNNY_DEVICE_JSON}" network wifi auth_type)
string(JSON BUNNY_WIFI_MAX_RETRIES GET "${BUNNY_DEVICE_JSON}" network wifi max_retries)
string(JSON BUNNY_WIFI_TIMEOUT_MS GET "${BUNNY_DEVICE_JSON}" network wifi timeout_ms)
string(JSON BUNNY_DISCOVERY_ENABLED GET "${BUNNY_DEVICE_JSON}" discovery enabled)
string(JSON BUNNY_DISCOVERY_UDP_PORT GET "${BUNNY_DEVICE_JSON}" discovery udp_port)
string(JSON BUNNY_DISCOVERY_BROADCAST_INTERVAL_MS GET "${BUNNY_DEVICE_JSON}" discovery broadcast_interval_ms)
string(JSON BUNNY_WEBHOOK_PORT GET "${BUNNY_DEVICE_JSON}" webhook port)
string(JSON BUNNY_WEBHOOK_PATH GET "${BUNNY_DEVICE_JSON}" webhook path)
string(JSON BUNNY_SESSION_TIMEOUT_MS ERROR_VARIABLE JSON_TIMEOUT_ERR GET "${BUNNY_DEVICE_JSON}" webhook session_timeout_ms)
if(JSON_TIMEOUT_ERR OR NOT BUNNY_SESSION_TIMEOUT_MS)
    set(BUNNY_SESSION_TIMEOUT_MS 15000)
endif()

string(JSON BUNNY_AUTH_TOKEN ERROR_VARIABLE JSON_AUTH_ERR GET "${BUNNY_DEVICE_JSON}" security auth_token)
if(JSON_AUTH_ERR OR NOT DEFINED BUNNY_AUTH_TOKEN)
    set(BUNNY_AUTH_TOKEN "")
endif()

if(BUNNY_DISCOVERY_ENABLED)
    set(BUNNY_DISCOVERY_ENABLED_C 1)
else()
    set(BUNNY_DISCOVERY_ENABLED_C 0)
endif()

idf_component_register(
    SRCS
        # C++ SDK — entry point, builders, registry
        "bunny_sdk.cpp"
        "builder/builders.cpp"
        # Capabilities
        "capabilities/sensor_capability.cpp"
        "capabilities/command_capability.cpp"
        "capabilities/event_capability.cpp"
        "capabilities/state_capability.cpp"
        # Registry
        "registry/registry.cpp"
        # Runtime, protocol, network
        "runtime/dispatcher.cpp"
        "protocol/protocol.cpp"

        "protocol/dedup_cache.cpp"
        "protocol/bcp_envelope.cpp"
        "protocol/type_converter.cpp"
        "network/network.c"
        "network/wifi.c"
        "network/discovery.c"
        "platform/esp32/bunny_gpio.cpp"
        # Config
        "config/config.c"
    INCLUDE_DIRS
        "."
        "include"
    REQUIRES
        esp_http_server
        esp_timer
        esp_netif
        esp_wifi
        esp_event
        nvs_flash
        lwip
        esp_driver_gpio
        esp_driver_ledc
        esp_adc
)

target_compile_definitions(${COMPONENT_LIB} PRIVATE
    BUNNY_DEVICE_ID="${BUNNY_DEVICE_ID}"
    BUNNY_DEVICE_NAME="${BUNNY_DEVICE_NAME}"
    BUNNY_DEVICE_DESCRIPTION="${BUNNY_DEVICE_DESCRIPTION}"
    BUNNY_DEVICE_TYPE="${BUNNY_DEVICE_TYPE}"
    BUNNY_DEVICE_VERSION="${BUNNY_DEVICE_VERSION}"
    BUNNY_WIFI_SSID="${BUNNY_WIFI_SSID}"
    BUNNY_WIFI_PASSWORD="${BUNNY_WIFI_PASSWORD}"
    BUNNY_WIFI_AUTH_TYPE="${BUNNY_WIFI_AUTH_TYPE}"
    BUNNY_WIFI_MAX_RETRIES=${BUNNY_WIFI_MAX_RETRIES}
    BUNNY_WIFI_TIMEOUT_MS=${BUNNY_WIFI_TIMEOUT_MS}
    BUNNY_DISCOVERY_ENABLED=${BUNNY_DISCOVERY_ENABLED_C}
    BUNNY_DISCOVERY_UDP_PORT=${BUNNY_DISCOVERY_UDP_PORT}
    BUNNY_DISCOVERY_BROADCAST_INTERVAL_MS=${BUNNY_DISCOVERY_BROADCAST_INTERVAL_MS}
    BUNNY_WEBHOOK_PORT=${BUNNY_WEBHOOK_PORT}
    BUNNY_WEBHOOK_PATH="${BUNNY_WEBHOOK_PATH}"
    BUNNY_SESSION_TIMEOUT_MS=${BUNNY_SESSION_TIMEOUT_MS}
    BUNNY_SECURITY_AUTH_TOKEN="${BUNNY_AUTH_TOKEN}"
)

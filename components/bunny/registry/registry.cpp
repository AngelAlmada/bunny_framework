#include "registry.h"
#include "../utils/json_builder.h"
#include "esp_log.h"
#include <cstring>
#include <cstdio>
#include <vector>

namespace bunny {

Registry& Registry::instance() {
    static Registry s_instance;
    return s_instance;
}

bool Registry::register_capability(ICapability* cap) {
    if (!cap) return false;
    if (_count >= MAX_CAPABILITIES) {
        ESP_LOGE("bunny_registry", "Registry full (MAX_CAPABILITIES=%zu). Cannot register capability '%s'",
                 MAX_CAPABILITIES, cap->name() ? cap->name() : "unnamed");
        return false;
    }
    _caps[_count++] = cap;
    return true;
}

ICapability* Registry::find(const char* name, CapabilityKind kind) const {
    for (size_t i = 0; i < _count; ++i) {
        if (_caps[i]->kind() == kind && strcmp(_caps[i]->name(), name) == 0) {
            return _caps[i];
        }
    }
    return nullptr;
}

void Registry::reset_for_test() {
    for (size_t i = 0; i < _count; ++i) {
        delete _caps[i];
        _caps[i] = nullptr;
    }
    _count = 0;
}

size_t Registry::serialize_capabilities(char* buf, size_t len) const {
    if (!buf || len == 0) return 0;
    buf[0] = '\0';
    size_t pos = 0;

    json::append(buf, len, pos, "{");

    // Iterate per kind to group them
    const CapabilityKind kinds[] = {
        CapabilityKind::SENSOR,
        CapabilityKind::COMMAND,
        CapabilityKind::EVENT,
        CapabilityKind::STATE,
    };
    const char* kind_keys[] = {
        "\"sensors\":",
        "\"commands\":",
        "\"events\":",
        "\"states\":",
    };

    bool first_group = true;
    for (size_t k = 0; k < 4; ++k) {
        bool first_item = true;

        for (size_t i = 0; i < _count; ++i) {
            if (_caps[i]->kind() != kinds[k]) continue;

            // Fast path: stack buffer (512 bytes)
            char cap_buf[512];
            cap_buf[0] = '\0';
            const char* cap_str = cap_buf;
            size_t cap_len = _caps[i]->serialize(cap_buf, sizeof(cap_buf));

            std::vector<char> dyn_buf;
            if (cap_len == 0) {
                // Fallback: heap allocation up to 4096 bytes
                dyn_buf.resize(4096);
                dyn_buf[0] = '\0';
                cap_len = _caps[i]->serialize(dyn_buf.data(), dyn_buf.size());
                if (cap_len > 0) {
                    cap_str = dyn_buf.data();
                }
            }

            if (cap_len == 0) {
                ESP_LOGE("bunny_registry", "Capability '%s' exceeds serialization limit (4096 B). Omitted.",
                         _caps[i]->name() ? _caps[i]->name() : "unnamed");
                continue;
            }

            // Check if serialized capability fits in the manifest buffer with margin for closing ']' and '}'
            const size_t json_close_margin = 16;
            if (pos + cap_len + json_close_margin >= len) {
                ESP_LOGE("bunny_registry", "Capability '%s' (%zu B) does not fit in manifest buffer (pos=%zu, len=%zu). Omitted.",
                         _caps[i]->name() ? _caps[i]->name() : "unnamed", cap_len, pos, len);
                continue;
            }

            if (first_item) {
                if (!first_group) json::append(buf, len, pos, ",");
                json::append(buf, len, pos, kind_keys[k]);
                json::append(buf, len, pos, "[");
                first_group = false;
                first_item  = false;
            } else {
                json::append(buf, len, pos, ",");
            }

            json::append(buf, len, pos, cap_str);
        }

        if (!first_item) {
            json::append(buf, len, pos, "]");
        }
    }

    json::append(buf, len, pos, "}");
    return pos;
}

} // namespace bunny

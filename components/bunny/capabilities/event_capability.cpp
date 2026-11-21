#include "event_capability.h"
#include "../utils/json_builder.h"
#include "../protocol/protocol.h"
#include <cstdio>

namespace bunny {

EventCapability::EventCapability(const char* name, const Metadata& meta, EventEmitFn on_emit)
    : _name(name), _meta(meta), _on_emit(std::move(on_emit)) {}

void EventCapability::emit() const {
    /* Transport layer (network module) handles sending to motor de procesos.
       The optional local hook runs for hardware side-effects only. */
    if (_on_emit) _on_emit();
    (void)bunny_protocol_emit_event(_name, "{}");
}

size_t EventCapability::serialize(char* buf, size_t len) const {
    size_t pos = 0;
    bool truncated = false;

    json::append(buf, len, pos, "{\"name\":\"", &truncated);
    json::append_json_escaped(buf, len, pos, _name ? _name : "", &truncated);
    json::append(buf, len, pos, "\",\"kind\":\"event\"", &truncated);

    size_t before_meta = pos;
    json::append(buf, len, pos, ",", &truncated);
    size_t meta_len = json::serialize_metadata(buf + pos, len > pos ? len - pos : 0, _meta, &truncated);
    if (meta_len == 0) {
        pos = before_meta;
        if (pos < len) buf[pos] = '\0';
    } else {
        pos += meta_len;
    }
    json::append(buf, len, pos, "}", &truncated);

    if (truncated) {
        if (len > 0) buf[0] = '\0';
        return 0;
    }
    return pos;
}

} // namespace bunny

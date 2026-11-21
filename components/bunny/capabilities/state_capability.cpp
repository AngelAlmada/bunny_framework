#include "state_capability.h"
#include "../utils/json_builder.h"
#include <cstdio>

namespace bunny {

StateCapability::StateCapability(const char* name, const Metadata& meta,
                                 Type state_type,
                                 StateGetFn get_fn, StateSetFn set_fn)
    : _name(name), _meta(meta), _state_type(state_type),
      _get_fn(std::move(get_fn)), _set_fn(std::move(set_fn)) {}

const char* StateCapability::get() const {
    if (_get_fn) return _get_fn();
    return nullptr;
}

void StateCapability::set(const char* val) const {
    if (_set_fn) _set_fn(val);
}

size_t StateCapability::serialize(char* buf, size_t len) const {
    size_t pos = 0;
    bool truncated = false;

    json::append(buf, len, pos, "{\"name\":\"", &truncated);
    json::append_json_escaped(buf, len, pos, _name ? _name : "", &truncated);
    json::append(buf, len, pos, "\",\"kind\":\"state\",\"stateType\":\"", &truncated);
    json::append(buf, len, pos, type_name(_state_type), &truncated);
    json::append(buf, len, pos, "\"", &truncated);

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

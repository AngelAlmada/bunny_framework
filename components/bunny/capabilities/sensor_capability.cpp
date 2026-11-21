#include "sensor_capability.h"
#include "../utils/json_builder.h"
#include <cstdio>

namespace bunny {

SensorCapability::SensorCapability(const char* name, const Metadata& meta, SensorReadFn read_fn)
    : _name(name), _meta(meta), _read_fn(std::move(read_fn)) {}

double SensorCapability::read() const {
    if (_read_fn) return _read_fn();
    return 0.0;
}

size_t SensorCapability::serialize(char* buf, size_t len) const {
    size_t pos = 0;
    bool truncated = false;

    json::append(buf, len, pos, "{\"name\":\"", &truncated);
    json::append_json_escaped(buf, len, pos, _name ? _name : "", &truncated);
    json::append(buf, len, pos, "\",\"kind\":\"sensor\"", &truncated);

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

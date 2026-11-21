#include "dedup_cache.h"
#include <cstring>

namespace bunny {

DedupCache::DedupCache()
    : _count(0), _next(0)
{
    clear();
}

bool DedupCache::is_duplicate(const char* message_id) const
{
    return find(message_id) != nullptr;
}

const DedupCache::Entry* DedupCache::find(const char* message_id) const
{
    if (!message_id || !message_id[0]) {
        return nullptr;
    }

    for (size_t i = 0; i < _count; ++i) {
        if (strcmp(_entries[i].message_id, message_id) == 0) {
            return &_entries[i];
        }
    }
    return nullptr;
}

void DedupCache::remember(const char* message_id, const char* response, bool await_response_false)
{
    if (!message_id || !message_id[0]) {
        return;
    }

    Entry& entry = _entries[_next];
    memset(&entry, 0, sizeof(Entry));

    strncpy(entry.message_id, message_id, MAX_ID_LEN - 1);
    entry.message_id[MAX_ID_LEN - 1] = '\0';

    entry.await_response_false = await_response_false;

    if (response) {
        size_t resp_len = strlen(response);
        if (resp_len < MAX_RESPONSE_LEN) {
            memcpy(entry.response, response, resp_len);
            entry.response[resp_len] = '\0';
            entry.has_response = true;
        } else {
            entry.has_response = false;
        }
    } else {
        entry.has_response = false;
    }

    _next = (_next + 1U) % DEFAULT_CAPACITY;
    if (_count < DEFAULT_CAPACITY) {
        ++_count;
    }
}

void DedupCache::clear()
{
    memset(_entries, 0, sizeof(_entries));
    _count = 0;
    _next = 0;
}

} // namespace bunny

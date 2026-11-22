#pragma once

#include <cstddef>
#include <cstdint>

namespace bunny {

class DedupCache {
public:
    static constexpr size_t DEFAULT_CAPACITY = 16;
    static constexpr size_t MAX_ID_LEN = 64;
    static constexpr size_t MAX_RESPONSE_LEN = 512;

    struct Entry {
        char message_id[MAX_ID_LEN];
        char response[MAX_RESPONSE_LEN];
        bool has_response;
        bool await_response_false;
    };

    DedupCache();

    /** Checks if a message_id is present in the cache */
    bool is_duplicate(const char* message_id) const;

    /** Finds an entry for a given message_id, or nullptr if not found */
    const Entry* find(const char* message_id) const;

    /**
     * Stores a message_id and its serialized response (if any).
     * If response fits in MAX_RESPONSE_LEN, it is copied and has_response is true.
     * If response exceeds MAX_RESPONSE_LEN, has_response is false.
     * If await_response_false is true, await_response_false is marked true.
     */
    void remember(const char* message_id, const char* response = nullptr, bool await_response_false = false);

    /** Clears all cache entries */
    void clear();

    size_t count() const { return _count; }

private:
    Entry _entries[DEFAULT_CAPACITY];
    size_t _count;
    size_t _next;
};

} // namespace bunny

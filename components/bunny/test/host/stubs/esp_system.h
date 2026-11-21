#pragma once
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

static inline uint32_t esp_get_free_heap_size(void) {
    return 180000;
}

#ifdef __cplusplus
}
#endif

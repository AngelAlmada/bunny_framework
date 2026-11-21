#include "test_framework.h"
#include <iostream>
#include <new>
#include <cstdlib>

namespace bunny_test {
    size_t g_alloc_count = 0;
    size_t g_dealloc_count = 0;
    size_t g_protocol_malloc_count = 0;
    size_t g_protocol_free_count = 0;
}

void* operator new(size_t size) {
    ++bunny_test::g_alloc_count;
    void* p = std::malloc(size);
    if (!p) throw std::bad_alloc();
    return p;
}

void operator delete(void* p) noexcept {
    if (p) {
        ++bunny_test::g_dealloc_count;
        std::free(p);
    }
}

void operator delete(void* p, size_t) noexcept {
    if (p) {
        ++bunny_test::g_dealloc_count;
        std::free(p);
    }
}

void* operator new[](size_t size) {
    ++bunny_test::g_alloc_count;
    void* p = std::malloc(size);
    if (!p) throw std::bad_alloc();
    return p;
}

void operator delete[](void* p) noexcept {
    if (p) {
        ++bunny_test::g_dealloc_count;
        std::free(p);
    }
}

void operator delete[](void* p, size_t) noexcept {
    if (p) {
        ++bunny_test::g_dealloc_count;
        std::free(p);
    }
}

void run_dedup_tests();
void run_type_converter_tests();
void run_bcp_envelope_tests();
void run_protocol_tests();
void run_dispatcher_tests();
void run_registry_tests();

int main()
{
    std::cout << "========================================" << std::endl;
    std::cout << "🐇 Bunny Framework - Host Test Suite" << std::endl;
    std::cout << "========================================" << std::endl << std::endl;

    std::cout << "--- 1. DedupCache Unit Tests ---" << std::endl;
    run_dedup_tests();
    std::cout << std::endl;

    std::cout << "--- 2. TypeConverter Unit Tests ---" << std::endl;
    run_type_converter_tests();
    std::cout << std::endl;

    std::cout << "--- 3. BcpEnvelope Unit Tests ---" << std::endl;
    run_bcp_envelope_tests();
    std::cout << std::endl;

    std::cout << "--- 4. Protocol End-to-End Tests ---" << std::endl;
    run_protocol_tests();
    std::cout << std::endl;

    std::cout << "--- 5. Dispatcher & setState Tests ---" << std::endl;
    run_dispatcher_tests();
    std::cout << std::endl;

    std::cout << "--- 6. Registry & Manifest Serialization Tests ---" << std::endl;
    run_registry_tests();
    std::cout << std::endl;

    std::cout << "========================================" << std::endl;
    std::cout << "Summary: " << bunny_test::g_tests_passed << " passed, "
              << bunny_test::g_tests_failed << " failed." << std::endl;
    std::cout << "========================================" << std::endl;

    return (bunny_test::g_tests_failed == 0) ? 0 : 1;
}

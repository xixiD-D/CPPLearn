#include "mempool.hpp"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

#define CHECK(condition)                                                        \
    do {                                                                        \
        if (!(condition)) {                                                     \
            throw std::runtime_error("line " + std::to_string(__LINE__) +      \
                                     ": " #condition);                          \
        }                                                                       \
    } while (false)

void TestBasic()
{
    cpplearn::FixedMemoryPool pool(32);
    std::vector<void*> pointers(100);

    for (std::size_t i = 0; i < pointers.size(); ++i) {
        pointers[i] = pool.Allocate();
        CHECK(pointers[i] != nullptr);
        std::memset(pointers[i], static_cast<int>(i), 32);
    }
    CHECK(pool.Used() == pointers.size());

    for (std::size_t i = 0; i < pointers.size(); ++i) {
        const auto* bytes = static_cast<unsigned char*>(pointers[i]);
        for (std::size_t j = 0; j < 32; ++j) {
            CHECK(bytes[j] == static_cast<unsigned char>(i));
        }
        CHECK(pool.Deallocate(pointers[i]));
    }
    CHECK(pool.Used() == 0);
}

void TestReuseAndAlignment()
{
    cpplearn::FixedMemoryPool pool(24);
    void* a = pool.Allocate();
    void* b = pool.Allocate();
    CHECK(reinterpret_cast<std::uintptr_t>(a) % alignof(std::max_align_t) == 0);
    CHECK(pool.Deallocate(b));
    CHECK(pool.Deallocate(a));

    void* c = pool.Allocate();
    void* d = pool.Allocate();
    CHECK(c == a);
    CHECK(d == b); // 自由链表头插法带来 LIFO 复用。
}

void TestGrow()
{
    cpplearn::FixedMemoryPool pool(32);
    const std::size_t one_page = pool.BlocksPerPage();
    std::vector<void*> pointers(1000);

    for (void*& pointer : pointers) {
        pointer = pool.Allocate();
        CHECK(pointer != nullptr);
        std::memset(pointer, 0x5A, 32);
    }
    CHECK(pool.PageCount() == (pointers.size() + one_page - 1) / one_page);
    CHECK(pool.Used() == pointers.size());

    for (void* pointer : pointers) {
        CHECK(pool.Deallocate(pointer));
    }
}

void TestReset()
{
    cpplearn::FixedMemoryPool pool(64);
    for (int i = 0; i < 200; ++i) {
        CHECK(pool.Allocate() != nullptr);
    }
    CHECK(pool.Used() == 200);
    const std::size_t pages = pool.PageCount();

    pool.Reset();
    CHECK(pool.Used() == 0);
    CHECK(pool.PageCount() == pages);
    for (int i = 0; i < 200; ++i) {
        CHECK(pool.Allocate() != nullptr);
    }
}

void TestInvalidArguments()
{
    bool zero_rejected = false;
    try {
        cpplearn::FixedMemoryPool pool(0);
    } catch (const std::invalid_argument&) {
        zero_rejected = true;
    }
    CHECK(zero_rejected);

    bool oversized_rejected = false;
    try {
        cpplearn::FixedMemoryPool pool(cpplearn::FixedMemoryPool::kPageSize + 1);
    } catch (const std::length_error&) {
        oversized_rejected = true;
    }
    CHECK(oversized_rejected);

    cpplearn::FixedMemoryPool pool(32);
    CHECK(!pool.Deallocate(nullptr));
}

#ifdef MEMPOOL_DEBUG
void TestDoubleFree()
{
    cpplearn::FixedMemoryPool pool(32);
    void* pointer = pool.Allocate();
    CHECK(pool.Deallocate(pointer));
    CHECK(!pool.Deallocate(pointer));
}
#endif

struct TestCase {
    const char* name;
    void (*run)();
};

} // namespace

int main()
{
    const TestCase tests[] = {
        {"basic allocation/read/write/free", TestBasic},
        {"address reuse and alignment", TestReuseAndAlignment},
        {"automatic page growth", TestGrow},
        {"reset and reuse", TestReset},
        {"invalid arguments", TestInvalidArguments},
#ifdef MEMPOOL_DEBUG
        {"double-free detection (debug)", TestDoubleFree},
#endif
    };

    int failures = 0;
    for (const auto& test : tests) {
        try {
            test.run();
            std::cout << "[PASS] " << test.name << '\n';
        } catch (const std::exception& error) {
            ++failures;
            std::cerr << "[FAIL] " << test.name << ": " << error.what() << '\n';
        } catch (...) {
            ++failures;
            std::cerr << "[FAIL] " << test.name << ": unknown exception\n";
        }
    }

    std::cout << "FixedMemoryPool: " << (failures == 0 ? "PASS" : "FAIL") << '\n';
    return failures == 0 ? 0 : 1;
}

#include "mp_pool.hpp"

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
    cpplearn::MemoryPool pool;
    std::vector<unsigned char*> pointers(10);

    for (std::size_t i = 0; i < pointers.size(); ++i) {
        pointers[i] = static_cast<unsigned char*>(pool.Allocate(512));
        CHECK(pointers[i] != nullptr);
        std::memset(pointers[i], static_cast<int>(i), 512);
    }
    CHECK(pool.Used() >= 5120);

    for (std::size_t i = 0; i < pointers.size(); ++i) {
        for (std::size_t j = 0; j < 512; ++j) {
            CHECK(pointers[i][j] == static_cast<unsigned char>(i));
        }
    }
}

void TestAlignment()
{
    cpplearn::MemoryPool pool;
    for (std::size_t size = 1; size <= 64; ++size) {
        void* pointer = pool.Allocate(size);
        CHECK(pointer != nullptr);
        CHECK(reinterpret_cast<std::uintptr_t>(pointer) % cpplearn::MemoryPool::kAlignment == 0);
    }
}

void TestUnalignedAllocation()
{
    cpplearn::MemoryPool pool;
    auto* first = static_cast<std::byte*>(pool.AllocateUnaligned(1));
    auto* second = static_cast<std::byte*>(pool.AllocateUnaligned(1));
    CHECK(first != nullptr);
    CHECK(second == first + 1);
    *first = std::byte{0x11};
    *second = std::byte{0x22};
    CHECK(first[0] == std::byte{0x11});
    CHECK(second[0] == std::byte{0x22});
}

void TestCalloc()
{
    cpplearn::MemoryPool pool;
    auto* bytes = static_cast<unsigned char*>(pool.Calloc(256));
    CHECK(bytes != nullptr);
    for (std::size_t i = 0; i < 256; ++i) {
        CHECK(bytes[i] == 0);
    }

    std::memset(bytes, 0xAB, 256);
    pool.Reset();
    bytes = static_cast<unsigned char*>(pool.Calloc(256));
    for (std::size_t i = 0; i < 256; ++i) {
        CHECK(bytes[i] == 0);
    }
}

void TestLargeAllocationAndSlotReuse()
{
    cpplearn::MemoryPool pool;
    void* first = pool.Allocate(8192);
    CHECK(first != nullptr);
    std::memset(first, 0x5A, 8192);
    CHECK(pool.Used() >= sizeof(void*)); // 大块登记节点从池内分配。
    CHECK(pool.Deallocate(first));

    const std::size_t used_before_reuse = pool.Used();
    void* second = pool.Allocate(8192);
    CHECK(second != nullptr);
    CHECK(pool.Used() == used_before_reuse); // 复用空登记槽，不新增节点。
    CHECK(pool.Deallocate(second));

    void* small = pool.Allocate(128);
    CHECK(!pool.Deallocate(small));
    CHECK(!pool.Deallocate(nullptr));
}

void TestGrow()
{
    cpplearn::MemoryPool pool;
    std::vector<unsigned char*> pointers(58);

    for (std::size_t i = 0; i < pointers.size(); ++i) {
        pointers[i] = static_cast<unsigned char*>(pool.Allocate(256));
        CHECK(pointers[i] != nullptr);
        std::memset(pointers[i], static_cast<int>(i), 256);
    }
    CHECK(pool.PageCount() > 1);

    for (std::size_t i = 0; i < pointers.size(); ++i) {
        for (std::size_t j = 0; j < 256; ++j) {
            CHECK(pointers[i][j] == static_cast<unsigned char>(i));
        }
    }
}

void TestReset()
{
    cpplearn::MemoryPool pool;
    for (int i = 0; i < 58; ++i) {
        CHECK(pool.Allocate(256) != nullptr);
    }
    CHECK(pool.Allocate(8192) != nullptr);
    CHECK(pool.Used() > 0);
    const std::size_t pages = pool.PageCount();

    pool.Reset();
    CHECK(pool.Used() == 0);
    CHECK(pool.PageCount() == pages);

    for (int i = 0; i < 58; ++i) {
        auto* pointer = static_cast<unsigned char*>(pool.Allocate(256));
        CHECK(pointer != nullptr);
        pointer[0] = 0x77;
        CHECK(pointer[0] == 0x77);
    }
}

void TestExplicitAlignment()
{
    cpplearn::MemoryPool pool;
    void* first = pool.AllocateAligned(100, 64);
    CHECK(first != nullptr);
    CHECK(reinterpret_cast<std::uintptr_t>(first) % 64 == 0);
    CHECK(pool.Deallocate(first));

    void* second = pool.AllocateAligned(128, 128);
    CHECK(second != nullptr);
    CHECK(reinterpret_cast<std::uintptr_t>(second) % 128 == 0);
    CHECK(pool.Deallocate(second));
    CHECK(pool.AllocateAligned(0, 64) == nullptr);

    bool invalid_alignment_rejected = false;
    try {
        (void)pool.AllocateAligned(64, 3);
    } catch (const std::invalid_argument&) {
        invalid_alignment_rejected = true;
    }
    CHECK(invalid_alignment_rejected);
}

void TestInvalidArguments()
{
    bool zero_page_rejected = false;
    try {
        cpplearn::MemoryPool pool(0);
    } catch (const std::invalid_argument&) {
        zero_page_rejected = true;
    }
    CHECK(zero_page_rejected);

    cpplearn::MemoryPool pool;
    CHECK(pool.Allocate(0) == nullptr);
    CHECK(pool.AllocateUnaligned(0) == nullptr);
    CHECK(pool.Calloc(0) == nullptr);
    CHECK(pool.MaxSmallSize() == cpplearn::MemoryPool::kMaxSmallSize);
}

struct TestCase {
    const char* name;
    void (*run)();
};

} // namespace

int main()
{
    const TestCase tests[] = {
        {"small allocation and data isolation", TestBasic},
        {"default 32-byte alignment", TestAlignment},
        {"unaligned allocation", TestUnalignedAllocation},
        {"calloc zero initialization", TestCalloc},
        {"large allocation and slot reuse", TestLargeAllocationAndSlotReuse},
        {"automatic page growth", TestGrow},
        {"reset and reuse", TestReset},
        {"explicit aligned allocation", TestExplicitAlignment},
        {"invalid arguments and zero sizes", TestInvalidArguments},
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

    std::cout << "MemoryPool: " << (failures == 0 ? "PASS" : "FAIL") << '\n';
    return failures == 0 ? 0 : 1;
}

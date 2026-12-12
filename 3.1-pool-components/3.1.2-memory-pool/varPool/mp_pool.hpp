#pragma once

#include <cstddef>
#include <memory>
#include <vector>

namespace cpplearn {

// nginx 风格不定长内存池：小块顺序分配，大块单独登记，整池重置或销毁。
// 非线程安全；Reset 后，此前从池中取得的全部指针均失效。
class MemoryPool {
public:
    static constexpr std::size_t kDefaultPageSize = 4096;
    static constexpr std::size_t kAlignment = 32;
    static constexpr std::size_t kMaxSmallSize = kDefaultPageSize - 1;

    explicit MemoryPool(std::size_t page_size = kDefaultPageSize);
    ~MemoryPool();

    MemoryPool(const MemoryPool&) = delete;
    MemoryPool& operator=(const MemoryPool&) = delete;
    MemoryPool(MemoryPool&&) = delete;
    MemoryPool& operator=(MemoryPool&&) = delete;

    // size == 0 返回 nullptr；其他失败通过异常报告。
    void* Allocate(std::size_t size);
    void* AllocateUnaligned(std::size_t size);
    void* Calloc(std::size_t size);
    void* AllocateAligned(std::size_t size, std::size_t alignment);

    // 仅大块会被立即释放并返回 true；小块或未知地址返回 false。
    bool Deallocate(void* ptr) noexcept;

    // 释放大块并复用所有小块页，不归还页本身。
    void Reset() noexcept;

    std::size_t Used() const noexcept;
    std::size_t PageCount() const noexcept { return pages_.size(); }
    std::size_t MaxSmallSize() const noexcept { return max_small_size_; }

private:
    struct Page;
    struct Large;

    struct PageDeleter {
        void operator()(Page* page) const noexcept;
    };
    using PagePtr = std::unique_ptr<Page, PageDeleter>;

    struct Page {
        std::byte* begin;
        std::byte* last;
        std::byte* end;
        Page* next;
        std::size_t failed;
    };

    struct Large {
        Large* next;
        void* allocation;
        std::size_t alignment; // 0 表示普通 new，其余表示 C++17 对齐 new。
    };

    static std::byte* AlignUp(std::byte* ptr, std::size_t alignment) noexcept;
    static void DeleteLargeBlock(void* ptr, std::size_t alignment) noexcept;

    void* AllocateSmall(std::size_t size, bool aligned);
    void* AllocateLarge(std::size_t size, std::size_t alignment);
    Page& AddPage();
    void ReleaseLarge() noexcept;

    std::size_t page_size_;
    std::size_t max_small_size_;
    Page* current_ = nullptr;
    Large* large_ = nullptr;
    std::vector<PagePtr> pages_;
};

} // namespace cpplearn

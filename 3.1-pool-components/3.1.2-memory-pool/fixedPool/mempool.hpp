#pragma once

#include <cstddef>
#include <memory>
#include <new>
#include <vector>

namespace cpplearn {

// 定长内存池：固定块大小，分配/释放 O(1)，池满按页扩容。
// 非线程安全；调用者必须保证释放的是本池返回且尚未释放的块。
class FixedMemoryPool {
public:
    static constexpr std::size_t kPageSize = 4096;

    // block_size 会向上对齐到 alignof(std::max_align_t)。
    // 参数非法时抛出 std::invalid_argument / std::length_error；
    // 系统内存不足时抛出 std::bad_alloc。
    explicit FixedMemoryPool(std::size_t block_size);
    ~FixedMemoryPool() = default;

    FixedMemoryPool(const FixedMemoryPool&) = delete;
    FixedMemoryPool& operator=(const FixedMemoryPool&) = delete;
    FixedMemoryPool(FixedMemoryPool&&) = delete;
    FixedMemoryPool& operator=(FixedMemoryPool&&) = delete;

    void* Allocate();
    bool Deallocate(void* ptr) noexcept;
    void Reset() noexcept;

    std::size_t Used() const noexcept { return total_count_ - free_count_; }
    std::size_t PageCount() const noexcept { return pages_.size(); }
    std::size_t BlockSize() const noexcept { return block_size_; }
    std::size_t BlocksPerPage() const noexcept { return blocks_per_page_; }

private:
    struct PageDeleter {
        void operator()(void* page) const noexcept { ::operator delete(page); }
    };
    using PagePtr = std::unique_ptr<void, PageDeleter>;

    static std::size_t NormalizeBlockSize(std::size_t size);
    void AddPage();

    std::size_t block_size_ = 0;
    std::size_t blocks_per_page_ = 0;
    std::size_t free_count_ = 0;
    std::size_t total_count_ = 0;
    void* free_list_ = nullptr;

    // 每页由 unique_ptr 持有，构造或 vector 扩容失败时也能自动释放。
    std::vector<PagePtr> pages_;
};

} // namespace cpplearn

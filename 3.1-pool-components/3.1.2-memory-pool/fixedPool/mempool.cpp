#include "mempool.hpp"

#include <cstddef>
#include <limits>
#include <new>
#include <stdexcept>
#include <utility>

namespace cpplearn {

std::size_t FixedMemoryPool::NormalizeBlockSize(std::size_t size)
{
    if (size == 0) {
        throw std::invalid_argument("block size must be greater than zero");
    }

    constexpr std::size_t alignment = alignof(std::max_align_t);
    if (size < sizeof(void*)) {
        size = sizeof(void*);
    }
    if (size > std::numeric_limits<std::size_t>::max() - (alignment - 1)) {
        throw std::length_error("block size overflows during alignment");
    }

    size = (size + alignment - 1) / alignment * alignment;
    if (size > kPageSize) {
        throw std::length_error("one block cannot exceed one page");
    }
    return size;
}

FixedMemoryPool::FixedMemoryPool(std::size_t block_size)
    : block_size_(NormalizeBlockSize(block_size))
    , blocks_per_page_(kPageSize / block_size_)
{
    AddPage();
}

void FixedMemoryPool::AddPage()
{
    // operator new 返回的存储满足 std::max_align_t 对齐要求。
    PagePtr page(::operator new(kPageSize));
    void* memory = page.get();

    // push_back 若抛出异常，page 会自动释放原始存储。
    pages_.push_back(std::move(page));

    auto* block = static_cast<std::byte*>(memory);
    for (std::size_t i = 0; i < blocks_per_page_; ++i) {
        *reinterpret_cast<void**>(block) = free_list_;
        free_list_ = block;
        block += block_size_;
    }
    free_count_ += blocks_per_page_;
    total_count_ += blocks_per_page_;
}

void* FixedMemoryPool::Allocate()
{
    if (free_list_ == nullptr) {
        AddPage();
    }

    void* result = free_list_;
    free_list_ = *static_cast<void**>(free_list_);
    --free_count_;
    return result;
}

bool FixedMemoryPool::Deallocate(void* ptr) noexcept
{
    if (ptr == nullptr) {
        return false;
    }

#ifdef MEMPOOL_DEBUG
    // 调试模式额外检测重复释放；O(n)，不作为生产热路径的保证。
    for (void* node = free_list_; node != nullptr;
         node = *static_cast<void**>(node)) {
        if (node == ptr) {
            return false;
        }
    }
#endif

    *static_cast<void**>(ptr) = free_list_;
    free_list_ = ptr;
    ++free_count_;
    return true;
}

void FixedMemoryPool::Reset() noexcept
{
    free_list_ = nullptr;
    free_count_ = 0;

    for (const auto& page : pages_) {
        auto* block = static_cast<std::byte*>(page.get());
        for (std::size_t i = 0; i < blocks_per_page_; ++i) {
            *reinterpret_cast<void**>(block) = free_list_;
            free_list_ = block;
            block += block_size_;
        }
    }
    free_count_ = total_count_;
}


} // namespace cpplearn

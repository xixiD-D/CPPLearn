#include "mp_pool.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <limits>
#include <new>
#include <stdexcept>
#include <utility>

namespace cpplearn {

void MemoryPool::PageDeleter::operator()(Page* page) const noexcept
{
    ::operator delete(static_cast<void*>(page), std::align_val_t(kAlignment));
}

MemoryPool::MemoryPool(std::size_t page_size)
    : page_size_(page_size)
    , max_small_size_(std::min(page_size, kMaxSmallSize))
{
    // 大块登记节点从小块页取得，首页必须能容纳它，避免递归进入大块路径。
    if (page_size < sizeof(Large)) {
        throw std::invalid_argument("page size is too small for pool metadata");
    }
    if (page_size > std::numeric_limits<std::size_t>::max()
                        - sizeof(Page) - (kAlignment - 1)) {
        throw std::length_error("page size overflows allocation size");
    }
    AddPage();
}

MemoryPool::~MemoryPool()
{
    ReleaseLarge();
}

std::byte* MemoryPool::AlignUp(std::byte* ptr, std::size_t alignment) noexcept
{
    const auto address = reinterpret_cast<std::uintptr_t>(ptr);
    const auto aligned = (address + alignment - 1) & ~(alignment - 1);
    return reinterpret_cast<std::byte*>(aligned);
}

void MemoryPool::DeleteLargeBlock(void* ptr, std::size_t alignment) noexcept
{
    if (alignment == 0) {
        ::operator delete(ptr);
    } else {
        ::operator delete(ptr, std::align_val_t(alignment));
    }
}

MemoryPool::Page& MemoryPool::AddPage()
{
    const std::size_t allocation_size = sizeof(Page) + kAlignment - 1 + page_size_;
    void* raw = ::operator new(allocation_size, std::align_val_t(kAlignment));
    PagePtr page(static_cast<Page*>(raw));

    page->begin = AlignUp(reinterpret_cast<std::byte*>(raw) + sizeof(Page), kAlignment);
    page->last = page->begin;
    page->end = page->begin + page_size_;
    page->next = nullptr;
    page->failed = 0;

    // 先让 vector 取得所有权；此后步骤不再抛异常。
    pages_.push_back(std::move(page));
    Page* added = pages_.back().get();

    if (current_ == nullptr) {
        current_ = added;
        return *added;
    }

    Page* new_current = current_;
    Page* tail = current_;
    while (tail->next != nullptr) {
        if (tail->failed++ > 4) {
            new_current = tail->next;
        }
        tail = tail->next;
    }
    tail->next = added;
    current_ = new_current;
    return *added;
}

void* MemoryPool::AllocateSmall(std::size_t size, bool aligned)
{
    for (Page* page = current_; page != nullptr; page = page->next) {
        std::byte* result = aligned ? AlignUp(page->last, kAlignment) : page->last;
        if (size <= static_cast<std::size_t>(page->end - result)) {
            page->last = result + size;
            return result;
        }
    }

    Page& page = AddPage();
    std::byte* result = aligned ? AlignUp(page.last, kAlignment) : page.last;
    if (size > static_cast<std::size_t>(page.end - result)) {
        throw std::length_error("small allocation exceeds new page capacity");
    }
    page.last = result + size;
    return result;
}

void* MemoryPool::AllocateLarge(std::size_t size, std::size_t alignment)
{
    void* result = alignment == 0
                       ? ::operator new(size)
                       : ::operator new(size, std::align_val_t(alignment));

    std::size_t scanned = 0;
    for (Large* large = large_; large != nullptr; large = large->next) {
        if (large->allocation == nullptr) {
            large->allocation = result;
            large->alignment = alignment;
            return result;
        }
        if (scanned++ > 3) {
            break;
        }
    }

    Large* large = nullptr;
    try {
        large = static_cast<Large*>(Allocate(sizeof(Large)));
    } catch (...) {
        DeleteLargeBlock(result, alignment);
        throw;
    }

    large->allocation = result;
    large->alignment = alignment;
    large->next = large_;
    large_ = large;
    return result;
}

void* MemoryPool::Allocate(std::size_t size)
{
    if (size == 0) {
        return nullptr;
    }
    return size <= max_small_size_ ? AllocateSmall(size, true)
                                   : AllocateLarge(size, 0);
}

void* MemoryPool::AllocateUnaligned(std::size_t size)
{
    if (size == 0) {
        return nullptr;
    }
    return size <= max_small_size_ ? AllocateSmall(size, false)
                                   : AllocateLarge(size, 0);
}

void* MemoryPool::Calloc(std::size_t size)
{
    void* result = Allocate(size);
    if (result != nullptr) {
        std::memset(result, 0, size);
    }
    return result;
}

void* MemoryPool::AllocateAligned(std::size_t size, std::size_t alignment)
{
    if (alignment < alignof(void*) || (alignment & (alignment - 1)) != 0) {
        throw std::invalid_argument("alignment must be a power of two and at least pointer alignment");
    }
    if (size == 0) {
        return nullptr;
    }

    // 默认 new 已能满足不超过 max_align_t 的对齐，无需使用对齐 delete。
    if (alignment <= alignof(std::max_align_t)) {
        return AllocateLarge(size, 0);
    }
    return AllocateLarge(size, alignment);
}

bool MemoryPool::Deallocate(void* ptr) noexcept
{
    if (ptr == nullptr) {
        return false;
    }

    for (Large* large = large_; large != nullptr; large = large->next) {
        if (large->allocation == ptr) {
            DeleteLargeBlock(ptr, large->alignment);
            large->allocation = nullptr;
            large->alignment = 0;
            return true;
        }
    }
    return false;
}

void MemoryPool::ReleaseLarge() noexcept
{
    for (Large* large = large_; large != nullptr; large = large->next) {
        if (large->allocation != nullptr) {
            DeleteLargeBlock(large->allocation, large->alignment);
            large->allocation = nullptr;
            large->alignment = 0;
        }
    }
    large_ = nullptr;
}

void MemoryPool::Reset() noexcept
{
    ReleaseLarge();
    for (const auto& page : pages_) {
        page->last = page->begin;
        page->failed = 0;
    }
    current_ = pages_.empty() ? nullptr : pages_.front().get();
}

std::size_t MemoryPool::Used() const noexcept
{
    std::size_t used = 0;
    for (const auto& page : pages_) {
        used += static_cast<std::size_t>(page->last - page->begin);
    }
    return used;
}

} // namespace cpplearn

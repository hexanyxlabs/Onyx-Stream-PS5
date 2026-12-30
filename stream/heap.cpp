/*
 * ps5-native-app-boilerplate - Minimal target C++ allocation runtime.
 * Copyright (C) 2026 BlackBearReloaded
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Bridges standard C++ allocation operators to the clean-room libc module
 * without introducing exceptions, RTTI, or the complete libc++ runtime.
 */

// Modified in December 2026 by Hexanyx for Onyx Stream: C allocation subset,
// 64-byte alignment, direct memory for large blocks, reuse of free ranges.
namespace std {using size_t=unsigned long;using uintptr_t=unsigned long;using uint64_t=unsigned long;using max_align_t=long double;}
#define UINT64_C(x) x##UL

extern "C"
{
    void *mmap(void *address, std::size_t length, int protection, int flags, int descriptor,
               long offset);
    int munmap(void *address, std::size_t length);
    int sceKernelAllocateMainDirectMemory(std::size_t size, std::size_t alignment, int type, long *physical);
    int sceKernelMapDirectMemory(void **address, std::size_t size, int protection, int flags, long physical,
                                 std::size_t alignment);
    int sceKernelReleaseDirectMemory(long physical, std::size_t size);
}

namespace
{
// The clean-room libc.prx intentionally supplies the loader-facing heap
// contract, not a general-purpose heap. Keep the module byte-identical and
// give the executable one coherent allocator family backed by anonymous pages.
constexpr std::size_t kPageSize = 0x4000;
constexpr std::size_t kPoolChunkSize = 32 * 1024 * 1024;
constexpr std::size_t kDirectMapThreshold = 128 * 1024;
// The native compiler emits 256-bit aligned stores when initializing some
// library objects returned by ordinary operator new. Match that target ABI
// expectation for the complete malloc/new family.
constexpr std::size_t kDefaultAlignment = 64;
static_assert(kDefaultAlignment >= alignof(std::max_align_t));
constexpr std::uint64_t kAllocatedMagic = UINT64_C(0x49505456414C4C43);
constexpr std::uint64_t kFreeMagic = UINT64_C(0x4950545646524545);
constexpr int kProtectionReadWrite = 3;
constexpr int kMapPrivateAnonymous = 0x1002;

struct alignas(std::max_align_t) AllocationHeader
{
    std::uint64_t magic;
    std::size_t capacity;
    std::size_t requested;
    void *mapping;
    std::size_t mapped_size;
    AllocationHeader *next_free;
    std::size_t in_arena;
};
static_assert(sizeof(AllocationHeader) == 64);

unsigned char *g_pool_cursor = nullptr;
unsigned char *g_pool_limit = nullptr;
// Onyx: one list per power of two, so that several threads do not wait for a long search.
AllocationHeader *g_free_list[64] = {};
int list_for(std::size_t size) noexcept { return 63 - __builtin_clzl(size | 1); }
int g_allocator_lock = 0;

void lock_allocator() noexcept
{
    while (__atomic_test_and_set(&g_allocator_lock, __ATOMIC_ACQUIRE))
    {
        __builtin_ia32_pause();
    }
}

void unlock_allocator() noexcept
{
    __atomic_clear(&g_allocator_lock, __ATOMIC_RELEASE);
}

[[nodiscard]] bool valid_alignment(std::size_t alignment) noexcept
{
    return alignment >= sizeof(void *) && (alignment & (alignment - 1)) == 0;
}

[[nodiscard]] std::uintptr_t align_up(std::uintptr_t value, std::size_t alignment) noexcept
{
    return (value + alignment - 1) & ~(static_cast<std::uintptr_t>(alignment) - 1);
}

// Onyx: mmap only reaches about 400 MB on the console, too little for the
// pictures of a 4K video. Large blocks come from direct memory instead, of which
// a title has 12 GB. It is taken in big segments that are kept, and the free
// parts of them are joined again, so films of different sizes can follow.
constexpr std::size_t kSegment = 256UL * 1024 * 1024;
constexpr std::size_t kSegmentAlignment = 2 * 1024 * 1024;
constexpr int kSegments = 16, kRanges = 8192, kCachedMemory = 11;
struct Range { unsigned char *at; std::size_t size; };
Range g_range[kRanges];                          // free parts, sorted by address
int g_ranges = 0, g_segments = 0;

void give_back(unsigned char *at, std::size_t size) noexcept
{
    int low = 0, high = g_ranges;
    while (low < high)
    {
        const int middle = (low + high) / 2;
        if (g_range[middle].at < at) low = middle + 1; else high = middle;
    }
    const bool before = low > 0 && g_range[low - 1].at + g_range[low - 1].size == at;
    const bool after = low < g_ranges && at + size == g_range[low].at;
    if (before && after)
    {
        g_range[low - 1].size += size + g_range[low].size;
        --g_ranges;
        for (int i = low; i < g_ranges; ++i) g_range[i] = g_range[i + 1];
    }
    else if (before) g_range[low - 1].size += size;
    else if (after) { g_range[low].at = at; g_range[low].size += size; }
    else if (g_ranges < kRanges)
    {
        for (int i = g_ranges++; i > low; --i) g_range[i] = g_range[i - 1];
        g_range[low] = {at, size};
    }
}

// The lock is held. The size is a multiple of the page size.
[[nodiscard]] unsigned char *take(std::size_t size) noexcept
{
    for (;;)
    {
        int best = -1;
        for (int i = 0; i < g_ranges; ++i)
            if (g_range[i].size >= size && (best < 0 || g_range[i].size < g_range[best].size)) best = i;
        if (best >= 0)
        {
            unsigned char *at = g_range[best].at;
            g_range[best].at += size;
            g_range[best].size -= size;
            if (!g_range[best].size)
            {
                --g_ranges;
                for (int i = best; i < g_ranges; ++i) g_range[i] = g_range[i + 1];
            }
            return at;
        }
        if (g_segments == kSegments || size > kSegment)
            return nullptr;
        long physical = 0;
        void *at = nullptr;
        if (sceKernelAllocateMainDirectMemory(kSegment, kSegmentAlignment, kCachedMemory, &physical))
            return nullptr;
        if (sceKernelMapDirectMemory(&at, kSegment, kProtectionReadWrite, 0, physical, kSegmentAlignment))
        {
            sceKernelReleaseDirectMemory(physical, kSegment);
            return nullptr;
        }
        ++g_segments;
        give_back(static_cast<unsigned char *>(at), kSegment);
    }
}

[[nodiscard]] void *map_allocation(std::size_t size, std::size_t alignment) noexcept
{
    constexpr std::size_t header_size = sizeof(AllocationHeader);
    constexpr std::size_t maximum = (~0UL);
    if (alignment - 1 > maximum - header_size || size > maximum - header_size - (alignment - 1))
        return nullptr;
    const std::size_t total = header_size + size + alignment - 1;
    if (total > (~0UL) - (kPageSize - 1))
        return nullptr;
    const std::size_t mapped_size = (total + kPageSize - 1) & ~(kPageSize - 1);
    lock_allocator();
    void *mapping = take(mapped_size);
    unlock_allocator();
    const bool in_arena = mapping != nullptr;
    if (!in_arena)
        mapping = mmap(nullptr, mapped_size, kProtectionReadWrite, kMapPrivateAnonymous, -1, 0);
    if (mapping == reinterpret_cast<void *>(-1))
        return nullptr;

    const std::uintptr_t payload_value =
        align_up(reinterpret_cast<std::uintptr_t>(mapping) + header_size, alignment);
    auto *header = reinterpret_cast<AllocationHeader *>(payload_value - header_size);
    header->magic = kAllocatedMagic;
    header->capacity = size;
    header->requested = size;
    header->mapping = mapping;
    header->mapped_size = mapped_size;
    header->in_arena = in_arena;
    header->next_free = nullptr;
    return reinterpret_cast<void *>(payload_value);
}

[[nodiscard]] void *allocate_storage(std::size_t size, std::size_t alignment) noexcept
{
    if (size == 0)
        size = 1;
    if (!valid_alignment(alignment))
        return nullptr;
    if (size >= kDirectMapThreshold)
        return map_allocation(size, alignment);

    constexpr std::size_t header_size = sizeof(AllocationHeader);
    if (size > (~0UL) - (kDefaultAlignment - 1))
        return nullptr;
    const std::size_t capacity = static_cast<std::size_t>(align_up(size, kDefaultAlignment));
    constexpr std::size_t maximum = (~0UL);
    if (alignment - 1 > maximum - header_size || capacity > maximum - header_size - (alignment - 1))
        return nullptr;
    const std::size_t required = header_size + capacity + alignment - 1;
    if (required > kPoolChunkSize)
        return map_allocation(size, alignment);

    lock_allocator();
    const int first = list_for(size), last = list_for(2 * size + 1024);
    for (int list = first; list <= last; ++list)
    for (AllocationHeader **link = &g_free_list[list]; *link; link = &(*link)->next_free)
    {
        AllocationHeader *header = *link;
        void *payload = header + 1;
        if (header->magic == kFreeMagic && header->capacity >= size &&
            // Onyx: small requests must not use up large blocks, or the pool keeps growing.
            header->capacity <= 2 * size + 1024 &&
            reinterpret_cast<std::uintptr_t>(payload) % alignment == 0)
        {
            *link = header->next_free;
            header->magic = kAllocatedMagic;
            header->requested = size;
            header->next_free = nullptr;
            unlock_allocator();
            return payload;
        }
    }

    std::uintptr_t payload_value = 0;
    if (g_pool_cursor)
        payload_value =
            align_up(reinterpret_cast<std::uintptr_t>(g_pool_cursor) + header_size, alignment);
    if (!g_pool_cursor || payload_value + capacity > reinterpret_cast<std::uintptr_t>(g_pool_limit))
    {
        void *mapping = take(kPoolChunkSize);
        if (!mapping) mapping =
            mmap(nullptr, kPoolChunkSize, kProtectionReadWrite, kMapPrivateAnonymous, -1, 0);
        if (mapping == reinterpret_cast<void *>(-1))
        {
            unlock_allocator();
            return nullptr;
        }
        g_pool_cursor = static_cast<unsigned char *>(mapping);
        g_pool_limit = g_pool_cursor + kPoolChunkSize;
        payload_value =
            align_up(reinterpret_cast<std::uintptr_t>(g_pool_cursor) + header_size, alignment);
    }
    if (payload_value + capacity > reinterpret_cast<std::uintptr_t>(g_pool_limit))
    {
        unlock_allocator();
        return nullptr;
    }

    auto *header = reinterpret_cast<AllocationHeader *>(payload_value - header_size);
    header->magic = kAllocatedMagic;
    header->capacity = capacity;
    header->requested = size;
    header->mapping = nullptr;
    header->mapped_size = 0;
    header->in_arena = 0;
    header->next_free = nullptr;
    g_pool_cursor =
        reinterpret_cast<unsigned char *>(align_up(payload_value + capacity, kDefaultAlignment));
    unlock_allocator();
    return reinterpret_cast<void *>(payload_value);
}

void deallocate_storage(void *address) noexcept
{
    if (!address)
        return;
    auto *header = static_cast<AllocationHeader *>(address) - 1;
    if (header->magic != kAllocatedMagic)
        return;
    if (header->mapped_size)
    {
        header->magic = kFreeMagic;
        if (header->in_arena)
        {
            lock_allocator();
            give_back(static_cast<unsigned char *>(header->mapping), header->mapped_size);
            unlock_allocator();
        }
        else (void)munmap(header->mapping, header->mapped_size);
        return;
    }

    lock_allocator();
    header->magic = kFreeMagic;
    AllocationHeader **list = &g_free_list[list_for(header->capacity)];
    header->next_free = *list;
    *list = header;
    unlock_allocator();
}

[[nodiscard]] void *allocate(std::size_t size) noexcept
{
    return allocate_storage(size, kDefaultAlignment);
}

[[nodiscard]] void *allocate_aligned(std::size_t size, std::size_t alignment) noexcept
{
    return allocate_storage(size, alignment < kDefaultAlignment ? kDefaultAlignment : alignment);
}

[[noreturn]] void allocation_failure() noexcept
{
    __builtin_trap();
}
} // namespace

extern "C" void *malloc(std::size_t size)
{
    return allocate_storage(size, kDefaultAlignment);
}

extern "C" void free(void *address)
{
    deallocate_storage(address);
}

extern "C" void *calloc(std::size_t count, std::size_t size)
{
    if (size != 0 && count > (~0UL) / size)
        return nullptr;
    const std::size_t total = count * size;
    auto *address = static_cast<unsigned char *>(allocate_storage(total, kDefaultAlignment));
    if (!address)
        return nullptr;
    for (std::size_t index = 0; index < total; ++index)
        address[index] = 0;
    return address;
}

extern "C" void *realloc(void *address, std::size_t size)
{
    if (!address)
        return allocate_storage(size, kDefaultAlignment);
    if (size == 0)
    {
        deallocate_storage(address);
        return nullptr;
    }

    auto *header = static_cast<AllocationHeader *>(address) - 1;
    if (header->magic != kAllocatedMagic)
        return nullptr;
    if (size <= header->capacity)
    {
        header->requested = size;
        return address;
    }

    void *replacement = allocate_storage(size, kDefaultAlignment);
    if (!replacement)
        return nullptr;
    const std::size_t copy_size = header->requested < size ? header->requested : size;
    auto *destination = static_cast<unsigned char *>(replacement);
    auto *source = static_cast<const unsigned char *>(address);
    for (std::size_t index = 0; index < copy_size; ++index)
        destination[index] = source[index];
    deallocate_storage(address);
    return replacement;
}

extern "C" int posix_memalign(void **address, std::size_t alignment, std::size_t size)
{
    if (!address || !valid_alignment(alignment))
        return 22;
    void *allocation = allocate_storage(size, alignment);
    if (!allocation)
        return 12;
    *address = allocation;
    return 0;
}


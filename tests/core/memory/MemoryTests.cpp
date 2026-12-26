#include "../CoreTests.hpp"
#include "../CoreTestHelpers.hpp"

using namespace CoreEngine;

static bool IsAligned(const void* address, uintptr_t alignment)
{
    return (reinterpret_cast<uintptr_t>(address) & (alignment - 1)) == 0;
}

// -----------------------------------------------------------------------------
// Memory allocators
// -----------------------------------------------------------------------------

static void TestLinearAllocator()
{
    LinearAllocator allocator(256);

    void* first = allocator.Allocate(10, 16);
    void* second = allocator.Allocate(32, 16);
    void* third = allocator.Allocate(4, 4);
    CHECK(first && second && third);
    CHECK(IsAligned(first, 16));
    CHECK(IsAligned(second, 16));
    CHECK(IsAligned(third, 4));

    // Allocations never overlap and grow upwards.
    auto a = reinterpret_cast<uintptr_t>(first);
    auto b = reinterpret_cast<uintptr_t>(second);
    auto c = reinterpret_cast<uintptr_t>(third);
    CHECK(b >= a + 10);
    CHECK(c >= b + 32);

    // Memory is writable across the whole block.
    std::memset(second, 0xAB, 32);
    CHECK(static_cast<unsigned char*>(second)[31] == 0xAB);

    // Requests larger than the remaining space fail without corrupting state.
    CHECK(allocator.Allocate(1024, 8) == nullptr);
    CHECK(allocator.Allocate(8, 8) != nullptr);

    // Clear resets the allocator to its first address.
    allocator.Clear();
    CHECK(allocator.Allocate(10, 16) == first);
}

static void TestStackAllocator()
{
    StackAllocator allocator(512);

    void* bottom = allocator.Allocate(32, 8);
    void* top = allocator.Allocate(16, 16);
    CHECK(bottom && top);
    CHECK(IsAligned(bottom, 8));
    CHECK(IsAligned(top, 16));
    CHECK(reinterpret_cast<uintptr_t>(top) >= reinterpret_cast<uintptr_t>(bottom) + 32);

    // LIFO: freeing the top and allocating the same shape reuses the same slot.
    allocator.Free(top);
    void* topAgain = allocator.Allocate(16, 16);
    CHECK(topAgain == top);

    // Unwinding the whole stack returns to the bottom slot.
    allocator.Free(topAgain);
    allocator.Free(bottom);
    CHECK(allocator.Allocate(32, 8) == bottom);

    // Out of memory returns nullptr.
    CHECK(allocator.Allocate(4096, 8) == nullptr);

    allocator.Clear();
    CHECK(allocator.Allocate(32, 8) == bottom);
}

static void TestMemoryManager()
{
    MemoryConfiguration config;
    config.LinearAllocateSize = 256;
    config.StackAllocateSize = 512;
    MemoryManager manager(config);

    // Per-frame memory is reset by Update().
    void* frameMemory = manager.AllocateOnPerframe(32, 16);
    CHECK(frameMemory && IsAligned(frameMemory, 16));
    manager.Update();
    CHECK(manager.AllocateOnPerframe(32, 16) == frameMemory);

    // LIFO frees unwind the stack completely.
    void* a = manager.AllocateOnStack(32, 8);
    void* b = manager.AllocateOnStack(16, 16);
    CHECK(a && b);
    manager.FreeOnStack(b);
    manager.FreeOnStack(a);
    manager.DetectMemoryLeak(); // no warning
    CHECK(manager.AllocateOnStack(32, 8) == a);
    manager.FreeOnStack(a);

    // Out-of-order free is deferred until everything above it is freed.
    a = manager.AllocateOnStack(32, 8);
    b = manager.AllocateOnStack(16, 16);
    void* c = manager.AllocateOnStack(24, 8);
    CHECK(a && b && c);
    manager.FreeOnStack(b);     // deferred: c is still alive
    manager.DetectMemoryLeak(); // warns: a and c (b is pending)
    void* d = manager.AllocateOnStack(8, 8);
    CHECK(reinterpret_cast<uintptr_t>(d) >= reinterpret_cast<uintptr_t>(c) + 24);
    manager.FreeOnStack(d);
    manager.FreeOnStack(c);                      // releases c, then pending b
    manager.DetectMemoryLeak();                  // warns: a
    CHECK(manager.AllocateOnStack(16, 16) == b); // b's slot is free again
    manager.FreeOnStack(b);
    manager.FreeOnStack(a);
    manager.DetectMemoryLeak(); // no warning

    // Unfreed allocation is reported, ClearOnStack drops it.
    CHECK(manager.AllocateOnStack(64, 8) == a);
    manager.DetectMemoryLeak(); // warns: a
    manager.ClearOnStack();
    manager.DetectMemoryLeak(); // no warning

    // Clear resets both allocators.
    manager.AllocateOnPerframe(16, 8);
    manager.AllocateOnStack(16, 8);
    manager.Clear();
    manager.DetectMemoryLeak(); // no warning
    CHECK(manager.AllocateOnPerframe(32, 16) == frameMemory);
    CHECK(manager.AllocateOnStack(32, 8) == a);
    manager.FreeOnStack(a);
}

static void TestMemoryChunkManager()
{
    MemoryChunkManagerConfiguration config;
    config.StackAllocateSize = 1024;
    config.BlockSize = 24;
    config.MaxBlockCountPerChunk = 2;
    config.BlockAlignment = 16;
    MemoryChunkManager manager(config);
    CHECK(manager.GetChunkCount() == 0);

    // The first chunk is created on demand and holds MaxBlockCountPerChunk blocks.
    void* first = manager.Allocate();
    void* second = manager.Allocate();
    CHECK(first && second && first != second);
    CHECK(IsAligned(first, 16) && IsAligned(second, 16));
    CHECK(manager.GetChunkCount() == 1);

    // A full chunk makes the manager create a new one.
    void* third = manager.Allocate();
    void* fourth = manager.Allocate();
    CHECK(third && fourth && third != fourth);
    CHECK(third != first && third != second);
    CHECK(manager.GetChunkCount() == 2);

    // Blocks are writable without touching their neighbours.
    void* blocks[] = {first, second, third, fourth};
    for (size_t i = 0; i < 4; ++i) std::memset(blocks[i], static_cast<int>(0x20 + i), 24);
    for (size_t i = 0; i < 4; ++i) CHECK(static_cast<unsigned char*>(blocks[i])[23] == 0x20 + i);

    // Free finds the owning chunk, and the freed block is reused before a new chunk is made.
    manager.Free(first);
    CHECK(manager.Allocate() == first);
    CHECK(manager.GetChunkCount() == 2);

    // Unknown addresses and nullptr are ignored (an error is logged for the former).
    int notOwned = 0;
    manager.Free(&notOwned);
    manager.Free(nullptr);

    // Freeing a block of the second chunk goes to that chunk.
    manager.Free(fourth);
    CHECK(manager.Allocate() == fourth);
    CHECK(manager.GetChunkCount() == 2);

    // Clear destroys every chunk; new chunks are created again on demand.
    manager.Clear();
    CHECK(manager.GetChunkCount() == 0);
    CHECK(manager.Allocate() != nullptr);
    CHECK(manager.GetChunkCount() == 1);

    // When the stack can't hold another chunk, Allocate returns nullptr.
    MemoryChunkManagerConfiguration smallConfig = config;
    smallConfig.StackAllocateSize = 128; // room for one MemoryChunk object only (x64)
    MemoryChunkManager smallManager(smallConfig);
    CHECK(smallManager.Allocate() && smallManager.Allocate());
    CHECK(smallManager.Allocate() == nullptr);
    CHECK(smallManager.GetChunkCount() == 1);
}

static void TestPoolAllocator()
{
    constexpr size_t BlockCount = 4;
    PoolAllocator pool(24, BlockCount, 16);
    CHECK(pool.GetBlockSize() == 24);
    CHECK(pool.GetBlockCount() == BlockCount);
    CHECK(pool.GetFreeBlockCount() == BlockCount);

    // Every block is distinct, aligned, ascending and at least one stride (32 bytes) apart.
    void* blocks[BlockCount] = {};
    for (size_t i = 0; i < BlockCount; ++i)
    {
        blocks[i] = pool.Allocate(24, 16);
        CHECK(blocks[i] != nullptr);
        CHECK(IsAligned(blocks[i], 16));
        if (i > 0) CHECK(reinterpret_cast<uintptr_t>(blocks[i]) >= reinterpret_cast<uintptr_t>(blocks[i - 1]) + 32);
    }
    CHECK(pool.GetFreeBlockCount() == 0);

    // Blocks are fully writable without touching their neighbours.
    for (size_t i = 0; i < BlockCount; ++i) std::memset(blocks[i], static_cast<int>(0x10 + i), 24);
    for (size_t i = 0; i < BlockCount; ++i)
    {
        CHECK(static_cast<unsigned char*>(blocks[i])[0] == 0x10 + i);
        CHECK(static_cast<unsigned char*>(blocks[i])[23] == 0x10 + i);
    }

    // Exhausted pool returns nullptr; smaller requests and weaker alignments still fit a block.
    CHECK(pool.Allocate(8, 8) == nullptr);

    // Blocks can be freed in any order; the most recently freed block is reused first.
    pool.Free(blocks[1]);
    pool.Free(blocks[3]);
    CHECK(pool.GetFreeBlockCount() == 2);
    CHECK(pool.Allocate(8, 4) == blocks[3]);
    CHECK(pool.Allocate(24, 16) == blocks[1]);
    CHECK(pool.GetFreeBlockCount() == 0);

    // Freeing nullptr is a no-op.
    pool.Free(nullptr);
    CHECK(pool.GetFreeBlockCount() == 0);

    // Clear returns every block, handed out again from the first one.
    pool.Clear();
    CHECK(pool.GetFreeBlockCount() == BlockCount);
    CHECK(pool.Allocate(1, 1) == blocks[0]);

    // Tiny blocks still hold the free-list pointer, and the default alignment is respected.
    PoolAllocator tinyPool(1, 3);
    void* a = tinyPool.Allocate(1, 1);
    void* b = tinyPool.Allocate(1, 1);
    CHECK(a && b && a != b);
    CHECK(IsAligned(a, alignof(std::max_align_t)) && IsAligned(b, alignof(std::max_align_t)));
    CHECK(reinterpret_cast<uintptr_t>(b) - reinterpret_cast<uintptr_t>(a) >= sizeof(void*));

    // Contains only accepts addresses inside the allocator's own memory.
    int notOwned = 0;
    CHECK(pool.Contains(blocks[0]) && pool.Contains(blocks[BlockCount - 1]));
    CHECK(tinyPool.Contains(a) && !pool.Contains(a));
    CHECK(!pool.Contains(&notOwned));
}

// A request that fills the memory to the last byte fits, one byte more doesn't and takes nothing.
static void TestAllocatorExactFit()
{
    LinearAllocator linear(64);
    const char* start = static_cast<char*>(linear.Allocate(64, 1));
    CHECK(start != nullptr);
    CHECK(linear.Allocate(1, 1) == nullptr);
    CHECK(linear.Contains(start) && linear.Contains(start + 63) && !linear.Contains(start + 64));

    // The alignment gap counts: 1 byte, 15 skipped, 48 left. malloc gives an address aligned to 16.
    linear.Clear();
    linear.Allocate(1, 1);
    CHECK(linear.Allocate(49, 16) == nullptr);
    CHECK(linear.Allocate(48, 16) == start + 16);
    CHECK(linear.Allocate(1, 1) == nullptr);

    // Every stack block has a header byte before it: 63 bytes fill 64.
    StackAllocator stack(64);
    CHECK(stack.Allocate(64, 1) == nullptr);
    const char* first = static_cast<char*>(stack.Allocate(63, 1));
    CHECK(first != nullptr);
    CHECK(stack.Allocate(1, 1) == nullptr);

    // Freeing gives back the alignment padding too.
    stack.Clear();
    CHECK(stack.Allocate(1, 1) == first);
    void* aligned = stack.Allocate(8, 32);
    CHECK(aligned != nullptr && IsAligned(aligned, 32));
    stack.Free(aligned);
    CHECK(stack.Allocate(1, 1) == first + 2);
}

// Frees the stack can't follow (twice, unknown, already released) leave it usable.
static void TestMemoryManagerBadFrees()
{
    MemoryConfiguration config;
    config.LinearAllocateSize = 64;
    config.StackAllocateSize = 256;
    MemoryManager manager(config);

    void* a = manager.AllocateOnStack(16, 8);
    void* b = manager.AllocateOnStack(16, 8);
    void* c = manager.AllocateOnStack(16, 8);
    int notOwned = 0;
    manager.FreeOnStack(a);
    manager.FreeOnStack(a); // Already waiting
    manager.FreeOnStack(b);
    manager.FreeOnStack(nullptr);
    manager.FreeOnStack(&notOwned);
    CHECK(manager.AllocateOnStack(1024, 8) == nullptr); // Too large: nothing recorded

    // a and b are still held until c goes: the next block lies above c.
    void* d = manager.AllocateOnStack(16, 8);
    CHECK(reinterpret_cast<uintptr_t>(d) >= reinterpret_cast<uintptr_t>(c) + 16);
    manager.FreeOnStack(d);
    manager.FreeOnStack(c); // Releases b and a with it
    manager.FreeOnStack(c); // Released already
    CHECK(manager.AllocateOnStack(16, 8) == a);
    manager.FreeOnStack(a);
}

std::vector<TestCase> GetMemoryTests()
{
    return {
        {"LinearAllocator", TestLinearAllocator},
        {"StackAllocator", TestStackAllocator},
        {"PoolAllocator", TestPoolAllocator},
        {"MemoryManager", TestMemoryManager},
        {"MemoryChunkManager", TestMemoryChunkManager},
        {"AllocatorExactFit", TestAllocatorExactFit},
        {"MemoryManagerBadFrees", TestMemoryManagerBadFrees},
    };
}

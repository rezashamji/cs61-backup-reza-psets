DO NOT GRADE

CS 61 Problem Set 1
===================

**Fill out both this file and `AUTHORS.md` before submitting.** We grade
anonymously, so put all personally identifying information, including
collaborators and citations, in `AUTHORS.md`.

Grading notes (if any)
----------------------


Metadata and Additional Data Structures/Function Information & Explanations: 
----------------------

Metadata information:
===================

Regarding metadata, 'size_t` has a size of 8 bytes and an alignment of 8 bytes, 'char*`has a size of 8 bytes and an alignment of 8 bytes and`int` has a size of 4 bytes and an alignment of 4 bytes. The total size of structs is initially considered as 28 bytes (8 + 8 + 8 + 4). However, due to the rules of alignment and padding, it is corrected to 32 bytes because the compiler adds padding to ensure that each member of the `struct` is stored at an address that satisfies its alignment requirement. The largest alignment requirement here is 8 bytes, so the total size of the structure must be a multiple of 8, leading to the final size of 32 bytes.

Implications of metadata with allocator functions:

align_size function:

This function ensures that every memory allocation is a multiple of 16 bytes, as required by the largest alignment constraint. It calculates the aligned size by adding the necessary padding to meet these alignment requirements. For example, an allocation request of 10 bytes will be rounded up to 16 bytes (10 + 6 bytes of padding).

m61_malloc function:

When allocating memory, the function calls align_size(sz + size_canary) to ensure not only the requested size (sz) but also the canary value are properly aligned. For a struct that requires 32 bytes, if we add 1 byte for the canary, the size would become 40 bytes, and aligned size would be 48, which is the next multiple of 16. The m61_malloc function then attempts to allocate this 48-byte block from the default_buffer or a previously freed block. This allocation guarantees that each memory block starts at an address that aligns with the strictest alignment requirement (16 bytes).

Memory management with freed_allocations and active_allocations maps:

The maps store metadata about the allocated and freed memory blocks, including their sizes. Given the alignment and padding requirements, the sizes recorded in these maps will always be multiples of 16. When m61_free is called, the function verifies the canary value to ensure no memory overflow has occurred. It then updates the freed_allocations map, potentially coalescing this newly freed block with adjacent blocks, respecting the 16-byte alignment rule.

Coalescing in the coalesce(void* ptr, size_t sz) Function:

Coalescing checks whether the end address of the previous block or the start address of the next block are aligned with the current block. If two adjacent blocks have addresses that are 16-byte aligned and contiguous, they are merged to form a larger block. This operation helps minimize fragmentation while ensuring that the overall alignment constraints are maintained.

Overall, everytime m61_find_free_space is called on an align_sized piece of memory, and it is successful - for everytime m61_malloc is called there will be that aligned size (multiple of 16 bytes) of memory taken in memory, and with m61_free, the aligned size memory blocks (multiple of 16 bytes) will successfully free that amount of memory or coalesced for efficient memory allocation.

===================

Additional Data Structures and Functions Information:
===================

Two primary data structures are used to manage the metadata for memory allocations: `freed_data` and `active_data`. The `freed_data` struct is designed to store information about memory blocks that have been freed and are available for reuse. It contains two fields: `initial_size`, which holds the size of the freed memory block, ensuring it is properly aligned for future allocations, and `alr_coalesced`, a vector that tracks pointers to memory regions that have already been merged or coalesced with this block. This vector helps to prevent double frees and manage adjacent memory blocks efficiently.

The `active_data` struct, is used to track metadata for active (allocated but not yet freed) memory blocks. It includes fields such as `initial_size` (and ultimately the aligned size of the allocation), `allocated_size` (the user-requested size), and `file` and `line`, which store the source code location where the allocation was requested. This information is important for debugging and reporting errors, such as when a pointer is freed that was not allocated or when there is an out-of-bounds write.

To manage these metadata structures, two maps are utilized: `freed_allocations` and `active_allocations`. The `freed_allocations` map associates pointers to `freed_data` structures, tracking all available memory blocks that can be reused. Similarly, the `active_allocations` map associates pointers to `active_data` structures, representing all currently allocated memory blocks.

The `align_size` function ensures that all memory allocations are properly aligned to the system’s maximum alignment requirement (16 bytes on this system), preventing misaligned memory access errors and ensuring efficient memory usage.

Additionally, a `canary` value (a special value placed at the end of an allocated block) and the `align_size` function are used to enhance memory safety. The `canary` value, stored in `size_canary`, helps detect buffer overflows by checking if the canary value has been altered, indicating an overwrite beyond the allocated memory.

The `coalesce` function plays a crucial role in reducing fragmentation by merging adjacent free blocks into a single larger block whenever a memory block is freed. This function checks for neighboring blocks before and after the current one and combines them if they are contiguous, updating the metadata accordingly. This process optimizes the reuse of freed memory and reduces the need for allocating new memory blocks.


Extra credit attempted (if any)
-------------------------------
Have not attempted yet.
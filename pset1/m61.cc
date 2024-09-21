#include "m61.hh"
#include <cstdlib>
#include <cstddef>
#include <cstring>
#include <cstdio>
#include <cinttypes>
#include <cassert>
#include <sys/mman.h>
#include <memory>
#include <map>
#include <vector>
#include <iostream>  //for std::cerr
#include <algorithm>  //for find


///// SEE README.md FOR METADATA AND ADDITIONAL DATA STRUCTURES/FUNCTION INFORMATION/EXPLANATIONS

//this structure manages a large block of memory (default 8 megabytes) that serves 
//as the basis for all dynamic memory allocations.
struct m61_memory_buffer {
    char* buffer;
    size_t pos = 0;
    size_t size = 8 << 20; /* 8 MiB */

    m61_memory_buffer();
    ~m61_memory_buffer();
};

static m61_memory_buffer default_buffer;


m61_memory_buffer::m61_memory_buffer() {
    void* buf = mmap(nullptr,    // Place the buffer at a random address
        this->size,              // Buffer should be 8 MiB big
        PROT_WRITE,              // We want to read and write the buffer
        MAP_ANON | MAP_PRIVATE, -1, 0);
                                 // We want memory freshly allocated by the OS
    assert(buf != MAP_FAILED);
    this->buffer = (char*) buf;
}

m61_memory_buffer::~m61_memory_buffer() {
    munmap(this->buffer, this->size);
}

//global statistics struct to update statistics
static m61_statistics global_statistics = {
    .nactive = 0,
    .active_size = 0,
    .ntotal = 0,
    .total_size = 0,
    .nfail = 0,
    .fail_size = 0,
    .heap_min = 0,
    .heap_max = 0
};

//create freed_data and active_data struct to handle data necessary for memory allocation  

//struct to store metadata for freed memory blocks

struct freed_data {
    size_t initial_size;
    std::vector<void*> alr_coalesced;
};

//struct to store metadata for active memory blocks

struct active_data {
    size_t initial_size;
    size_t allocated_size;
    const char* file;
    int line;
};

//maps created for pointer, and data info for freed and active sites

std::map<void*, freed_data>freed_allocations;
std::map<void*, active_data>active_allocations;

//necessary as a check for if data is overwritten in space which is not allowed to be overwritten
const char canary = 0x01;
const size_t size_canary = sizeof(canary);

//function to find free space of size sz (checks buffer and then freed_allocation map)
//also checks free space extension possibilities
void* m61_find_free_space(size_t sz) {
    //initially checks the buffer if enough space
    if (default_buffer.pos + sz < default_buffer.size) {
        void* ptr = &default_buffer.buffer[default_buffer.pos];
        default_buffer.pos += sz;
        return ptr;
}
    //loops through freed map to find space which can fit of that size
    for (auto free_it = freed_allocations.begin(); free_it!=freed_allocations.end(); ++free_it) {
        if (free_it->second.initial_size >= sz) {
                void* ptr = free_it->first;
                size_t free_block_size = free_it->second.initial_size;
                freed_allocations.erase(free_it);
                if (free_block_size > sz) {
                    freed_allocations[(void*)((uintptr_t)ptr + sz)].initial_size = free_block_size - sz;
                }
            return ptr;
        }
        //if not enough space in one of the map values, check if an adjacent block can be extended to then fit size sz of memory
        else if (free_it->second.initial_size + (uintptr_t)free_it->first == (uintptr_t)&default_buffer.buffer[default_buffer.pos]) {
            if (free_it->second.initial_size + default_buffer.size - default_buffer.pos >= sz) {
                    default_buffer.pos += sz - free_it->second.initial_size;
                    void* ptr = free_it->first;
                    freed_allocations.erase(free_it);
                    return ptr;
            }
        }
    }
    return nullptr;
}

//aligns size to make sure that it is always allocated to the size which this operating system supports
//(in this case a multiple of 16)
size_t align_size(size_t sz) {
    size_t alignment_var = alignof(std::max_align_t);
    if (sz == 0){
            return alignment_var;
        }
        size_t padding = (alignment_var- (sz % alignment_var)) % alignment_var;
        size_t aligned_sz = padding + sz;
        return aligned_sz;
};


/// m61_malloc(sz, file, line)
///    Returns a pointer to `sz` bytes of freshly-allocated dynamic memory.
///    The memory is not initialized. If `sz == 0`, then m61_malloc may
///    return either `nullptr` or a pointer to a unique allocation.
///    The allocation request was made at source code location `file`:`line`.

//also makes sure that sized called for is size plus canary to check for overwriting
void* m61_malloc(size_t sz, const char* file, int line) {
    size_t size_with_canary = align_size(sz + size_canary);
    assert(size_with_canary % alignof(std::max_align_t) == 0);
    if (size_with_canary > default_buffer.size || size_with_canary < sz) {
        global_statistics.nfail += 1;
        global_statistics.fail_size += sz;
        return nullptr;  //Return nullptr    
    }

    void* ptr = m61_find_free_space(size_with_canary);

    if (sz >= SIZE_MAX - alignof(std::max_align_t)) {
            global_statistics.nfail += 1;
            global_statistics.fail_size += sz;
            return nullptr;  //return null pointer on overflow
     }

    
    if (ptr) {
        char* canary_start = (char*)((char*)ptr + sz);
        *canary_start = canary; 
        active_allocations[ptr] = {size_with_canary, sz, file, line};
        global_statistics.ntotal += 1;
        global_statistics.total_size += sz;
        global_statistics.nactive += 1;
        global_statistics.active_size += sz;
        
        //updates heap_min value to be the smallest address (iteratively updates to minimum pointer)
        if (global_statistics.heap_min > uintptr_t(ptr) || global_statistics.heap_min == 0) {
            global_statistics.heap_min = uintptr_t(ptr) ;
        }
        
        //updates heap_max value to be the largest address (iteratively updates to maximum pointer)
        if (global_statistics.heap_max < uintptr_t(ptr)+ size_with_canary || global_statistics.heap_max == 0){
            global_statistics.heap_max = uintptr_t(ptr) + size_with_canary; 
        } 
    }
    else {
        global_statistics.nfail += 1;
        global_statistics.fail_size += sz;
        return nullptr;  //return nullptr     
    }

    assert(global_statistics.heap_min <= global_statistics.heap_max);

    return ptr;
} 


/// coalesce(ptr, sz)
///    Merges a newly-freed block of memory at `ptr` with adjacent freed blocks
///    Reduces fragmentation by merging the given block with both the previous
///    and next blocks, if they exist and are adjacent.

void coalesce(void* ptr, size_t sz) {
    //Find the iterator for the current block in the freed allocations map.
    auto coalesce_it = freed_allocations.find(ptr);
    //check if there is a previous block and if it's adjacent to current block.
    if (coalesce_it != freed_allocations.begin()) {
        auto before_this = std::prev(coalesce_it);
        if ((uintptr_t)ptr == align_size(before_this->second.initial_size) + (uintptr_t)before_this->first) {
            before_this->second.alr_coalesced.push_back(ptr);
            //increase the size of the previous block to include the current block.
            before_this->second.initial_size += align_size(sz);
            //remove current block entry from map because it's part of the previous block.
            freed_allocations.erase(coalesce_it);
            coalesce_it = before_this;
        }
    }
    auto coalesce_after = std::next(coalesce_it);
    //if the start of the next block matches the end of the current block, they are adjacent.
    if ((uintptr_t)ptr + align_size(sz) == (uintptr_t)coalesce_after->first && coalesce_after != freed_allocations.end()) {
        coalesce_it->second.alr_coalesced.insert(coalesce_it->second.alr_coalesced.end(),coalesce_after->second.alr_coalesced.begin(), 
        coalesce_after->second.alr_coalesced.end());
        coalesce_it->second.initial_size += align_size(coalesce_after->second.initial_size);
        //record the next block pointer in the current block's `alr_coalesced` list so that there aren't double frees later on
        coalesce_it->second.alr_coalesced.push_back(coalesce_after->first);
        freed_allocations.erase(coalesce_after);
    }
};
    

/// m61_free(ptr, file, line)
///    Frees the memory allocation pointed to by `ptr`. If `ptr == nullptr`,
///    does nothing. Otherwise, `ptr` must point to a currently active
///    allocation returned by `m61_malloc`. The free was called at location
///    `file`:`line`.

void m61_free(void* ptr, const char* file, int line) {
    //If ptr is null, there's nothing to free.
    if (ptr == nullptr) {
        return;
    }

    //the following are error checks
    //check if pointer is outside range of heap
    
    if((uintptr_t)ptr > global_statistics.heap_max || (uintptr_t)ptr < global_statistics.heap_min) {
        std::cerr << "MEMORY BUG: " << file << ":" << line << ": invalid free of pointer " << ptr << ", not in heap\n";
        abort();
    }

    //check for double free by looking up the pointer in the map of freed allocations.
    auto it_double = freed_allocations.upper_bound(ptr);
    if (it_double != freed_allocations.begin()){
        it_double--;
        if (std::find(it_double->second.alr_coalesced.begin(), it_double->second.alr_coalesced.end(), ptr)
        != it_double->second.alr_coalesced.end()) {
            std::cerr << "MEMORY BUG: " << file << ":" << line << ": invalid free of pointer " << ptr << ", double free\n";
            abort();
        }
    }

    //iterate through active allocations to check if pointer being freed is valid.
    for (auto active_it_2 = active_allocations.begin(); active_it_2 != active_allocations.end(); ++active_it_2) {
        const void* active_ptr = active_it_2->first;
        const active_data& active_sz = active_it_2->second; 
        //check pointer to be freed is within the allocated block bounds but not at the start
        if ((uintptr_t)ptr < (uintptr_t)active_ptr + active_sz.allocated_size && (uintptr_t)ptr > (uintptr_t)active_ptr) {
            size_t diff = (uintptr_t)ptr - (uintptr_t)active_ptr;
            std::cerr << "MEMORY BUG: " << file << ":" << line << ": invalid free of pointer " << static_cast<void*>(ptr)
            << ", not allocated\n";
            //error message showing where the pointer is within the allocated block
            std::cerr << "  " << active_sz.file << ":" << active_sz.line << ": " << static_cast<void*>(ptr) << " is " 
            << diff << " bytes inside a " << active_sz.allocated_size << " byte region allocated here\n";
            abort();
        }
    }

    // Look for the pointer in the active allocations map.
    auto active_it = active_allocations.find(ptr);
    if (active_it == active_allocations.end()) {
        //If the pointer is not found in active allocations, we can't free it.
        std::cerr << "MEMORY BUG: " << file << ":" << line << ": invalid free of pointer " << ptr << ", not allocated\n";
        abort();
    };

    size_t alloc_sz = active_allocations[ptr].allocated_size;

    //crucial canary check to see if memory is overwritten after allocated memory
    char* size_w_canary = (char*)((char*)ptr + alloc_sz);
    if (*size_w_canary != canary) {
        std::cerr << "MEMORY BUG: " << file << ":" << line << ": detected wild write during free of pointer "
        << static_cast<void*>(ptr) << "\n";
        abort();
    }

    //update global statistics.
    global_statistics.nactive -= 1;
    global_statistics.active_size -= alloc_sz;
    freed_allocations[ptr] = {align_size(alloc_sz + canary), {ptr}};
    active_allocations.erase(ptr);
    coalesce(ptr, canary + alloc_sz);
}

/// m61_calloc(count, sz, file, line)
///    Returns a pointer a fresh dynamic memory allocation big enough to
///    hold an array of `count` elements of `sz` bytes each. Returned
///    memory is initialized to zero. The allocation request was at
///    location `file`:`line`. Returns `nullptr` if out of memory; may
///    also return `nullptr` if `count == 0` or `size == 0`.

void* m61_calloc(size_t count, size_t sz, const char* file, int line) {
    //checks if sz is bigger than the maximum size, creating overflow, leading to nullptr
    if (count != 0 && (sz > SIZE_MAX/count) && sz!=0) {
        global_statistics.nfail +=1;
        global_statistics.fail_size += count*sz;
        return nullptr;
    }
    
    //when count and size are nonzero, memory is allocated and calloc will return a non-null pointer
    void* ptr = m61_malloc(count * sz, file, line);
    if (ptr) {
        memset(ptr, 0, count * sz);
    }
    return ptr;
}


m61_statistics m61_get_statistics() {
    return global_statistics;
}


void m61_print_statistics() {
    m61_statistics stats = m61_get_statistics();
    printf("alloc count: active %10llu   total %10llu   fail %10llu\n",
           stats.nactive, stats.ntotal, stats.nfail);
    printf("alloc size:  active %10llu   total %10llu   fail %10llu\n",
           stats.active_size, stats.total_size, stats.fail_size);
}


void m61_print_leak_report() {
    //Loop over all active_allocations
    for (auto it = active_allocations.begin(); it != active_allocations.end(); ++it) {
        //accesses pointer and data for this iteration
        void* ptr = it->first;
        const active_data& info = it->second;
        std::cerr << "LEAK CHECK: " << info.file << ":" << info.line << ": allocated object " << ptr 
        << " with size " << info.allocated_size << "\n";
    }
}
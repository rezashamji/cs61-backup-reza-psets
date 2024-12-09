#include "io61.hh"
#include <climits>
#include <cerrno>
#include <mutex>
#include <shared_mutex>
#include <condition_variable>
#include <sys/types.h>
#include <sys/stat.h>
#include <thread>



// io61_file
//    Data structure for io61 file wrappers.

struct io61_file {
    int fd = -1;     // file descriptor
    int mode;        // O_RDONLY, O_WRONLY, or O_RDWR
    bool seekable;   // is this file seekable?
    off_t filesize = -1; 
    // Single-slot cache
    static constexpr off_t cbufsz = 8192;
    unsigned char cbuf[cbufsz];
    off_t tag;       // offset of first character in `cbuf`
    off_t pos_tag;   // next offset to read or write (non-positioned mode)
    off_t end_tag;   // offset one past last valid character in `cbuf`

    // Positioned mode
    //atomic bool be modified and read by multiple threads without additional sychronization tactics
    std::atomic<bool> dirty = false;  // has cache been written? - is the cache dirty (written but not flushed)
    bool positioned = false;  // is cache in positioned mode?
    std::mutex m_fo; //file operations mutex
    std::mutex m_fr; //mutex for file regions
    std::condition_variable_any cv; //cv for wait/notify locks
    
    //fixed-size array of region locks
    static constexpr int num_regions = 128; // number of regions for locks
    //struct for a region 
    struct RegionLock {
        unsigned locked = 0; 
        std::thread::id owner; 
    };
    RegionLock region_locks[num_regions];  //array of locks for region
};

//helper function to find region index for a given offset, divides file into fixed regions for fine-grained locking
static int file_region(off_t off, io61_file* f){
    return off/((f->filesize + f->num_regions-1)/f->num_regions);
    //divides the offset by the region size  
}

//check if region overlaps with locks held by other threads
//returns true if any lock in the range is owned by a different thread
bool may_overlap_with_other_lock(io61_file* f, off_t off, off_t len) {
    int rstart = file_region(off, f), rend = file_region(off + len - 1, f);
    for (int ri = rstart; ri <= rend; ++ri) {
        if (ri >= io61_file::num_regions){
            break; //out of bounds region
        }
        if (f->region_locks[ri].locked > 0 && f->region_locks[ri].owner != std::this_thread::get_id()) {
            return true;
        }
    }
    return false;
}

// io61_fdopen(fd, mode)
//    Returns a new io61_file for file descriptor `fd`. `mode` is either
//    O_RDONLY for a read-only file, O_WRONLY for a write-only file,
//    or O_RDWR for a read/write file.

io61_file* io61_fdopen(int fd, int mode) {
    assert(fd >= 0);
    assert((mode & O_APPEND) == 0);
    io61_file* f = new io61_file;
    f->fd = fd;
    f->mode = mode & O_ACCMODE;
    off_t off = lseek(fd, 0, SEEK_CUR);
    if (off != -1) {
        f->seekable = true;
        f->tag = f->pos_tag = f->end_tag = off;
        f->filesize = io61_filesize(f);
    } else {
        f->seekable = false;
        f->tag = f->pos_tag = f->end_tag = 0;
    }
    f->dirty = f->positioned = false;
    return f;
}


// io61_close(f)
//    Closes the io61_file `f` and releases all its resources.

int io61_close(io61_file* f) {
    io61_flush(f);
    int r = close(f->fd);
    delete f;
    return r;
}


// NORMAL READING AND WRITING FUNCTIONS

// io61_readc(f)
//    Reads a single (unsigned) byte from `f` and returns it. Returns EOF,
//    which equals -1, on end of file or error.

static int io61_fill(io61_file* f);

int io61_readc(io61_file* f) {
    std::unique_lock guard(f->m_fo); //lock to ensure thread-safe access to file
    assert(!f->positioned);
    if (f->pos_tag == f->end_tag) {
        //refill cache if empty
        io61_fill(f);
        if (f->pos_tag == f->end_tag) {
            return -1; //EOF
        }
    }
    unsigned char ch = f->cbuf[f->pos_tag - f->tag]; //gets byte from cache
    ++f->pos_tag;
    return ch;
}


// io61_read(f, buf, sz)
//    Reads up to `sz` bytes from `f` into `buf`. Returns the number of
//    bytes read on success. Returns 0 if end-of-file is encountered before
//    any bytes are read, and -1 if an error is encountered before any
//    bytes are read.
//
//    Note that the return value might be positive, but less than `sz`,
//    if end-of-file or error is encountered before all `sz` bytes are read.
//    This is called a “short read.”

ssize_t io61_read(io61_file* f, unsigned char* buf, size_t sz) {
    std::unique_lock<std::mutex> guard(f->m_fo); //ensure thread-safe read
    assert(!f->positioned);
    size_t nread = 0; //number of bytes successfully read
    while (nread != sz) {
        if (f->pos_tag == f->end_tag) {
            int r = io61_fill(f); //fill cache if empty
            if (r == -1 && nread == 0) {
                return -1; //error if no data read
            } else if (f->pos_tag == f->end_tag) {
                break;
            }
        }
        //determines amount of data to copy from cache
        size_t nleft = f->end_tag - f->pos_tag;
        size_t ncopy = std::min(sz - nread, nleft);
        memcpy(&buf[nread], &f->cbuf[f->pos_tag - f->tag], ncopy);
        nread += ncopy;
        f->pos_tag += ncopy;
    }
    return nread;
}


// io61_writec(f)
//    Write a single character `c` to `f` (converted to unsigned char).
//    Returns 0 on success and -1 on error.

int io61_writec(io61_file* f, int c) {
    std::unique_lock guard(f->m_fo); 
    assert(!f->positioned);
    if (f->pos_tag == f->tag + f->cbufsz) {
        int r = io61_flush(f); //flush cache to disk if cache full
        if (r == -1) {
            return -1;
        }
    }
    f->cbuf[f->pos_tag - f->tag] = c; //write byte to cache
    ++f->pos_tag;
    ++f->end_tag;
    f->dirty = true;
    return 0;
}


// io61_write(f, buf, sz)
//    Writes `sz` characters from `buf` to `f`. Returns `sz` on success.
//    Can write fewer than `sz` characters when there is an error, such as
//    a drive running out of space. In this case io61_write returns the
//    number of characters written, or -1 if no characters were written
//    before the error occurred.

ssize_t io61_write(io61_file* f, const unsigned char* buf, size_t sz) {
    std::unique_lock<std::mutex> guard(f->m_fo); 
    assert(!f->positioned);
    
    size_t nwritten = 0;
    while (nwritten != sz) {
        if (f->end_tag == f->tag + f->cbufsz) {
            int r = io61_flush(f);
            if (r == -1 && nwritten == 0) {
                return -1;
            } else if (r == -1) { //partial write due to error
                break;
            }
        }
        size_t nleft = f->tag + f->cbufsz - f->pos_tag;
        size_t ncopy = std::min(sz - nwritten, nleft);
        memcpy(&f->cbuf[f->pos_tag - f->tag], &buf[nwritten], ncopy);
        f->pos_tag += ncopy;
        f->end_tag += ncopy;
        f->dirty = true;
        nwritten += ncopy;
    }
    return nwritten;
}


// io61_flush(f)
//    If `f` was opened for writes, `io61_flush(f)` forces a write of any
//    cached data written to `f`. Returns 0 on success; returns -1 if an error
//    is encountered before all cached data was written.
//
//    If `f` was opened read-only and is seekable, `io61_flush(f)` drops any
//    data cached for reading and seeks to the logical file position.

static int io61_flush_dirty(io61_file* f);
static int io61_flush_dirty_positioned(io61_file* f);
static int io61_flush_clean(io61_file* f);

int io61_flush(io61_file* f) {
    if (f->dirty && f->positioned) {
        //flush dirty data for positioned files using pwrite
        return io61_flush_dirty_positioned(f);
    } else if (f->dirty) {
        //flush dirty data for non-positioned files using write
        return io61_flush_dirty(f);
    } else {
        //clean or read-only, sychronize file positions if needed
        return io61_flush_clean(f);
    }
}


// io61_seek(f, off)
//    Changes the file pointer for file `f` to `off` bytes into the file.
//    Returns 0 on success and -1 on failure.

int io61_seek(io61_file* f, off_t off) {
    std::unique_lock<std::mutex> guard(f->m_fo);
    int r = io61_flush(f); //flush cache before seeking
    if (r == -1) {
        return -1;
    }
    off_t roff = lseek(f->fd, off, SEEK_SET);
    if (roff == -1) {
        return -1;
    }
    f->tag = f->pos_tag = f->end_tag = off;
    f->positioned = false;
    return 0;
}


// Helper functions

// io61_fill(f)
//    Fill the cache by reading from the file. Returns 0 on success,
//    -1 on error. Used only for non-positioned files.

static int io61_fill(io61_file* f) {
    assert(f->tag == f->end_tag && f->pos_tag == f->end_tag);
    ssize_t nr;
    while (true) {
        nr = read(f->fd, f->cbuf, f->cbufsz);
        if (nr >= 0) {
            break;
        } else if (errno != EINTR && errno != EAGAIN) {
            return -1;
        }
    }
    f->end_tag += nr;
    return 0;
}


// io61_flush_*(f)
//    Helper functions for io61_flush.

static int io61_flush_dirty(io61_file* f) {
    // Called when `f`’s cache is dirty and not positioned.
    // Uses `write`; assumes that the initial file position equals `f->tag`.
    //writes cached data to file and clears dirty flag
    off_t flush_tag = f->tag;
    while (flush_tag != f->end_tag) {
        ssize_t nw = write(f->fd, &f->cbuf[flush_tag - f->tag],
                           f->end_tag - flush_tag);
        if (nw >= 0) {
            flush_tag += nw;
        } else if (errno != EINTR && errno != EINVAL) {
            return -1;
        }
    }
    //cache is clean
    f->dirty = false;
    f->tag = f->pos_tag = f->end_tag;
    return 0;
}

static int io61_flush_dirty_positioned(io61_file* f) {
    // Called when `f`’s cache is dirty and positioned.
    // Uses `pwrite`; (writes cached data) does not change file position.
    //clears dirty flag after successful writes
    off_t flush_tag = f->tag;
    while (flush_tag != f->end_tag) {
        ssize_t nw = pwrite(f->fd, &f->cbuf[flush_tag - f->tag],
                            f->end_tag - flush_tag, flush_tag);
        if (nw >= 0) {
            flush_tag += nw;
        } else if (errno != EINTR && errno != EINVAL) {
            return -1;
        }
    }
    //no position change
    f->dirty = false;
    return 0;
}

//sychronizes file position for clean, non-positioned files
//seeks file to match logical position (f->pos_tag)

static int io61_flush_clean(io61_file* f) {
    // Called when `f`’s cache is clean.
    if (!f->positioned && f->seekable) {
        if (lseek(f->fd, f->pos_tag, SEEK_SET) == -1) {
            return -1;
        }
        f->tag = f->end_tag = f->pos_tag;
    }
    return 0;
}



// POSITIONED I/O FUNCTIONS

// io61_pread(f, buf, sz, off)
//    Read up to `sz` bytes from `f` into `buf`, starting at offset `off`. (bypasses current file position pointer)
//    Returns the number of characters read or -1 on error.
//
//    This function can only be called when `f` was opened in read/write
//    more (O_RDWR).

//operates independently of current file position
//uses cache data if available, otherwise refills cache for required region

static int io61_pfill(io61_file* f, off_t off);

ssize_t io61_pread(io61_file* f, unsigned char* buf, size_t sz,
                   off_t off) {
    std::unique_lock<std::mutex> guard(f->m_fo); 
    //check if desired range within current cache
    if (!f->positioned || off < f->tag || off >= f->end_tag) {
        //if not refill cache 
        if (io61_pfill(f, off) == -1) {
            return -1;
        }
    }
    size_t nleft = f->end_tag - off; //bytes remaining in cache
    size_t ncopy = std::min(sz, nleft); 
    memcpy(buf, &f->cbuf[off - f->tag], ncopy);
    return ncopy; 
}


// io61_pwrite(f, buf, sz, off)
//    Write up to `sz` bytes from `buf` into `f`, starting at offset `off`.
//    Returns the number of characters written or -1 on error.
//
//    This function can only be called when `f` was opened in read/write
//    more (O_RDWR).

//operates independently of current file position
//uses cache data to minimize system calls

ssize_t io61_pwrite(io61_file* f, const unsigned char* buf, size_t sz,
                    off_t off) {
    //lock so multiple threads cannot write (leading to no race conditions, cache corruption, or lost data)
    //ensures writes are atomic and sequential
    std::unique_lock<std::mutex> guard(f->m_fo);
    if (!f->positioned || off < f->tag || off >= f->end_tag) {
        if (io61_pfill(f, off) == -1) {
            return -1;
        }
    }
    size_t nleft = f->end_tag - off;
    size_t ncopy = std::min(sz, nleft);
    memcpy(&f->cbuf[off - f->tag], buf, ncopy);
    f->dirty = true; //now dirty, for flushing later
    return ncopy;
}


// io61_pfill(f, off)
//    Fill the single-slot cache with data including offset `off`.
//    The handout code rounds `off` down to a multiple of 8192.

//aligns cache to start at nearest block boundary
//if cache dirty, flushes before refilling

static int io61_pfill(io61_file* f, off_t off) {
    //only called within pread or pwrite that already locked file operations 
    
    assert(f->mode == O_RDWR); //positioned i/o needs read/write mode
    if (f->dirty && io61_flush(f) == -1) { 
        return -1;
    }

    //aligns cache to block boundary to nearest 8192 boundary

    off = off - (off % 8192);
    ssize_t nr = pread(f->fd, f->cbuf, f->cbufsz, off);
    if (nr == -1) {
        return -1;
    }
    f->tag = off; //start of cache range
    f->end_tag = off + nr;
    f->positioned = true;
    return 0;
}



// FILE LOCKING FUNCTIONS

// io61_try_lock(f, off, len, locktype)
//    Attempts to acquire a lock on offsets `[off, off + len)` in file `f`.
//    `locktype` must be `LOCK_EX`, which requests an exclusive lock,
//    or `LOCK_SH`, which requests an shared lock. (The applications we
//    provide in pset 6 only ever use `LOCK_EX`; `LOCK_SH` support is extra
//    credit.)
//
//    Returns 0 if the lock was acquired and -1 if it was not. Does not
//    block: if the lock cannot be acquired, it returns -1 right away.

int io61_try_lock(io61_file* f, off_t off, off_t len, int locktype) {
    (void) f;
    assert(off >= 0 && len >= 0);
    assert(locktype == LOCK_EX || locktype == LOCK_SH);
    if (len == 0) {
        return 0;
    }
    //lock mutex for managing file region locks, ensures thread-safe access to region_locks array

    std::unique_lock<std::mutex> guard(f->m_fr);

    //check if range overlaps with locks held by other threads
    if (may_overlap_with_other_lock(f, off, len)){
        return -1; //fail if overlap
    }
    int start_region = file_region(off, f);
    int end_region = file_region(off+len -1, f);

    //acquire lock for each region in the range
    for (int region = start_region; region<= end_region; ++region){
        if (region >= io61_file::num_regions){
            break; //out of bounds region so don't access
        }
        auto& lock = f->region_locks[region];
        ++lock.locked;
        lock.owner = std::this_thread::get_id(); 
    }
    return 0;
}


// io61_lock(f, off, len, locktype)
//    Acquire a lock on offsets `[off, off + len)` in file `f`.
//    `locktype` must be `LOCK_EX`, which requests an exclusive lock,
//    or `LOCK_SH`, which requests an shared lock. (The applications we
//    provide in pset 6 only ever use `LOCK_EX`; `LOCK_SH` support is extra
//    credit.)
//
//    Returns 0 if the lock was acquired and -1 on error. Blocks until
//    the lock can be acquired; the -1 return value is reserved for true
//    error conditions, such as EDEADLK (a deadlock was detected).

int io61_lock(io61_file* f, off_t off, off_t len, int locktype) {
    assert(off >= 0 && len >= 0);
    assert(locktype == LOCK_EX || locktype == LOCK_SH);
    if (len == 0) {
        return 0;
    }
    //ensures only one thread modifies or checks locks at one time
    std::unique_lock<std::mutex> guard(f->m_fr);

    //wait until range is free of overlapping locks
    //cv.wait call releases mutex while waiting and reacquires it before returning
    //this allows other threads to unlock regions

    while(may_overlap_with_other_lock(f, off, len)){
        f->cv.wait(guard); //wait for notification from io61_unlock
    }
    int start_region = file_region(off, f);
    int end_region = file_region(off+len -1, f);
    for (int region = start_region; region<= end_region; ++region){
        if (region >= io61_file::num_regions){
            break; 
        }
        auto& lock = f->region_locks[region];
        ++lock.locked;
        lock.owner = std::this_thread::get_id();
    }
    return 0;
}


// io61_unlock(f, off, len)
//    Release the lock on offsets `[off, off + len)` in file `f`.
//    Returns 0 on success and -1 on error.

//decrements lock count for each affected region
//if region lock count reaches 0, then unlocked and other threads waiting on cv are notified

int io61_unlock(io61_file* f, off_t off, off_t len) {
    (void) f;
    assert(off >= 0 && len >= 0);
    if (len == 0) {
        return 0; 
    }
    std::unique_lock<std::mutex> guard(f->m_fr);
    int start_region = file_region(off, f);
    int end_region = file_region(off+len -1, f);

    //release lock for each region in the range
    for (int region = start_region; region<= end_region; ++region){
        if (region >= io61_file::num_regions){
            break;
        }
        auto& lock = f->region_locks[region];
        --lock.locked;
    }
    f->cv.notify_all(); //notify if region unlocked
    return 0;
}



// HELPER FUNCTIONS
// You shouldn't need to change these functions.

// io61_open_check(filename, mode)
//    Opens the file corresponding to `filename` and returns its io61_file.
//    If `!filename`, returns either the standard input or the
//    standard output, depending on `mode`. Exits with an error message if
//    `filename != nullptr` and the named file cannot be opened.

io61_file* io61_open_check(const char* filename, int mode) {
    int fd;
    if (filename) {
        fd = open(filename, mode, 0666);
    } else if ((mode & O_ACCMODE) == O_RDONLY) {
        fd = STDIN_FILENO;
    } else {
        fd = STDOUT_FILENO;
    }
    if (fd < 0) {
        fprintf(stderr, "%s: %s\n", filename, strerror(errno));
        exit(1);
    }
    return io61_fdopen(fd, mode & O_ACCMODE);
}


// io61_fileno(f)
//    Returns the file descriptor associated with `f`.

int io61_fileno(io61_file* f) {
    return f->fd;
}


// io61_filesize(f)
//    Returns the size of `f` in bytes. Returns -1 if `f` does not have a
//    well-defined size (for instance, if it is a pipe).

off_t io61_filesize(io61_file* f) {
    struct stat s;
    int r = fstat(f->fd, &s);
    if (r >= 0 && S_ISREG(s.st_mode)) {
        return s.st_size;
    } else {
        return -1;
    }
}
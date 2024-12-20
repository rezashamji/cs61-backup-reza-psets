#include "io61.hh"
#include <sys/types.h>
#include <sys/stat.h>
#include <climits>
#include <cerrno>


// io61_file
//    Data structure for io61 file wrappers. Add your own stuff.

struct io61_file {
    int fd = -1;     // file descriptor
    int mode;        // open mode (O_RDONLY or O_WRONLY)
    // `bufsiz` is the cache block size
    static constexpr off_t bufsize = 8192;
    // Cached data is stored in `cbuf`
    unsigned char cbuf[bufsize];
    // The following “tags” are addresses—file offsets—that describe the cache’s contents.
    // `tag`: File offset of first byte of cached data (0 when file is opened).
    off_t tag;
    // `end_tag`: File offset one past the last byte of cached data (0 when file is opened).
    off_t end_tag;
    // `pos_tag`: Cache position: file offset of the cache.
    // In read caches, this is the file offset of the next character to be read.
    off_t pos_tag;
    
};


// io61_fdopen(fd, mode)
//    Returns a new io61_file for file descriptor `fd`. `mode` is either
//    O_RDONLY for a read-only file or O_WRONLY for a write-only file.
//    You need not support read/write files.

io61_file* io61_fdopen(int fd, int mode) {
    assert(fd >= 0);
    io61_file* f = new io61_file;
    f->fd = fd;
    f->mode = mode;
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

void io61_fill(io61_file* f) {
    // Fill the read cache with new data, starting from file offset `end_tag`.
    // Only called for read caches.

    // Check invariants.
    assert(f->tag <= f->pos_tag && f->pos_tag <= f->end_tag);
    assert(f->end_tag - f->pos_tag <= f->bufsize);

    // Reset the cache to empty.
    f->tag = f->pos_tag = f->end_tag;
    // Read data.
    ssize_t n = read(f->fd, f->cbuf, f->bufsize);
    if (n > 0) {
        f->end_tag = f->tag + n;
    }

    // Recheck invariants (good practice!).
    assert(f->tag <= f->pos_tag && f->pos_tag <= f->end_tag);
    assert(f->end_tag - f->pos_tag <= f->bufsize);
}


int io61_readc(io61_file* f) {
    unsigned char ch;
    if (f->pos_tag == f->end_tag) {
        io61_fill(f);
        if(f->pos_tag == f->end_tag) {
            return -1;
        }
    }
    ch = f->cbuf[f->pos_tag - f->tag];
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
    // Check invariants.
    assert(f->tag <= f->pos_tag && f->pos_tag <= f->end_tag);
    assert(f->end_tag - f->pos_tag <= f->bufsize);

    size_t pos = 0;
    while (pos < sz) {
        if (f->pos_tag == f->end_tag) {
            io61_fill(f);
            if (f->pos_tag == f->end_tag) {
                break;
            }
        }

        //faster method using memcopy so can read in blocks rather than byte by byte
        size_t bytes_avail = f->end_tag - f->pos_tag;
        size_t bytes_read = std::min(bytes_avail, sz-pos);
        memcpy(buf+pos, f->cbuf + (f->pos_tag - f->tag), bytes_read);
        f->pos_tag += bytes_read;
        pos += bytes_read;
    }
    //can just return pos given that read allows us to assume this (fill is a void function), handles EAGAIN case
    return pos;
}

//two conditions; number of bytes read from fill greater than sz, take sz, other case take what read from fill

// io61_writec(f)
//    Write a single character `c` to `f` (converted to unsigned char).
//    Returns 0 on success and -1 on error.

int io61_writec(io61_file* f, int c) {
    if (f->end_tag == f->tag + f->bufsize) {
        if (io61_flush(f) == -1) {
            return -1;
        } 
    }
    f->cbuf[f->pos_tag - f->tag] = c;
    ++f->pos_tag; 
    ++f->end_tag;
    return 0; 
}


// io61_write(f, buf, sz)
//    Writes `sz` characters from `buf` to `f`. Returns `sz` on success.
//    Can write fewer than `sz` characters when there is an error, such as
//    a drive running out of space. In this case io61_write returns the
//    number of characters written, or -1 if no characters were written
//    before the error occurred.

ssize_t io61_write(io61_file* f, const unsigned char* buf, size_t sz) {
    // Check invariants.
    assert(f->tag <= f->pos_tag && f->pos_tag <= f->end_tag);
    assert(f->end_tag - f->pos_tag <= f->bufsize);

    // Write cache invariant.
    assert(f->pos_tag == f->end_tag);

    size_t pos = 0;
    while (pos < sz) {
        if (f->end_tag == f->tag + f->bufsize) {
            if (io61_flush(f) == -1) {
                return -1;
            } 
        }

        //faster method using memcopy so can write in blocks rather than byte by byte
        size_t bytes_avail = f->bufsize - (f->end_tag - f->tag);
        size_t bytes_write = std::min(bytes_avail, sz-pos);
        memcpy(f->cbuf + (f->end_tag - f->tag), buf + pos, bytes_write);
        f->pos_tag += bytes_write;
        f->end_tag += bytes_write;
        pos += bytes_write;
    }
    if (pos != 0 || sz == 0) {
        return pos;
    } else {
        return -1;
    }
}


// io61_flush(f)
//    If `f` was opened write-only, `io61_flush(f)` forces a write of any
//    cached data written to `f`. Returns 0 on success; returns -1 if an error
//    is encountered before all cached data was written.
//
//    If `f` was opened read-only, `io61_flush(f)` returns 0. It may also
//    drop any data cached for reading.

int io61_flush(io61_file* f) {
    // Check invariants.
    assert(f->tag <= f->pos_tag && f->pos_tag <= f->end_tag);
    assert(f->end_tag - f->pos_tag <= f->bufsize);
    //if f mode o_erodlnly return 0
    if (f -> mode == O_RDONLY) { 
        return 0;
    }
    // Write cache invariant.
    assert(f->pos_tag == f->end_tag); 
    //checks partial writes to make sure that writes cover all of the size user wants to write
    ssize_t size = f->pos_tag - f->tag;
    ssize_t alr_written = 0;
    while (alr_written < size) {
        ssize_t x = write(f->fd, f->cbuf + alr_written, size-alr_written);
        if (x == -1 && (errno!= EINTR && errno!= EAGAIN)) {
            return -1; 
        } 
        
        else if (x == -1) {
            continue;
        }
        alr_written += x;
    }
    f->tag = f->pos_tag;
    return 0;
}


// io61_seek(f, off)
//    Changes the file pointer for file `f` to `off` bytes into the file.
//    Returns 0 on success and -1 on failure.

//two cases read and write
//read case think about it in terms of inside cache and seeking outside of cache
//if inside cache then then pos_tag = off, if outside cache, does io61 fill of cache size first
// then set tag = pos tag = offset = end tag given fill takes care of setting to buff size
// in write case dont think of inside and outside, rather think of always flushing and then doing the following
// setting tag, end tag, pos all to off, and flush the size of f
//takes care of alignment as well


int io61_seek(io61_file* f, off_t off) {
    //flush for read and write files/write only to make sure data written to drive so it is not lost
    if (f->mode != O_RDONLY) {
        if (io61_flush(f) == -1){
            return -1;
        }
    }
    //check if seek within cache
    if (off >= f->tag  && off< f->end_tag) {
            //move position by offset (seek's goal)
            f->pos_tag = off;
            return 0;
    }
    if (f->mode == O_WRONLY) {
        if (lseek(f->fd, (off_t) off, SEEK_SET) == -1) {
            return -1;
        }
        //set all tags to offset. pos_tag = end_tag in write.
        f->tag = f->pos_tag = f->end_tag = off;
        return 0;
    }
    else if (f->mode == O_RDONLY) {
        off_t aligned_offset = off - (off%f->bufsize); //align offset so that it is multiple of bufsize
         if (lseek(f->fd, aligned_offset, SEEK_SET) == -1) {
            return -1;
        }
        f->tag = f->pos_tag = f->end_tag = aligned_offset;
        //fill takes care of setting up end_tag so it incorporates size of buffer
        io61_fill(f);
        if (f->pos_tag == f->end_tag) {
            return -1; //EOF
        }
        f->pos_tag = off; //match offset to position 
        return 0;
    }
    return -1;
}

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

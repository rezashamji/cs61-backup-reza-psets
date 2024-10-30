#include "io61.hh"
#include <sys/types.h>
#include <sys/stat.h>
#include <climits>
#include <cerrno>

// io61.cc
//    YOUR CODE HERE!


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


// io61_readc(f)
//    Reads a single (unsigned) byte from `f` and returns it. Returns EOF,
//    which equals -1, on end of file or error.

// int io61_readc(io61_file* f) {
//     unsigned char ch;
//     ssize_t nr = io61_read(f, &ch, 1);
//     if (nr == 1) {
//         return ch;
//     } else if (nr == 0) {
//         errno = 0; // clear `errno` to indicate EOF
//         return -1;
//     } else {
//         assert(nr == -1 && errno > 0);
//         return -1;
//     }
// }




// io61_read(f, buf, sz)
//    Reads up to `sz` bytes from `f` into `buf`. Returns the number of
//    bytes read on success. Returns 0 if end-of-file is encountered before
//    any bytes are read, and -1 if an error is encountered before any
//    bytes are read.
//
//    Note that the return value might be positive, but less than `sz`,
//    if end-of-file or error is encountered before all `sz` bytes are read.
//    This is called a “short read.”

// ssize_t io61_read(io61_file* f, unsigned char* buf, size_t sz) {
//     // size_t nread = 0;
//     // while (nread != sz) {
//     //     int ch = io61_readc(f);
//     //     if (ch == EOF) {
//     //         break;
//     //     }
//     //     buf[nread] = ch;
//     //     ++nread;
//     // }
//     // if (nread != 0 || sz == 0 || errno == 0) {
//     //     return nread;
//     // } else {
//     //     return -1;
//     // }
//     return read(f->fd, buf, sz);
// }


// void io61_fill(io61_file* f) {
//     // Fill the read cache with new data, starting from file offset `end_tag`.
//     // Only called for read caches.

//     // Check invariants.
//     assert(f->tag <= f->pos_tag && f->pos_tag <= f->end_tag);
//     assert(f->end_tag - f->pos_tag <= f->bufsize);

//     // Reset the cache to empty.
//     f->tag = f->pos_tag = f->end_tag;
//     // Read data.
//     ssize_t n = read(f->fd, f->cbuf, f->bufsize);
//     if (n >= 0) {
//         f->end_tag = f->tag + n;
//     }

//     // Recheck invariants (good practice!).
//     assert(f->tag <= f->pos_tag && f->pos_tag <= f->end_tag);
//     assert(f->end_tag - f->pos_tag <= f->bufsize);
// }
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

// int io61_readc(io61_file* f) {
//     unsigned char ch;
//     if (f->pos_tag == f->end_tag) {
//         io61_fill(f);
//         if(f->pos_tag == f->end_tag) {
//             return -1;
//         }
//     }
//     ch = f->cbuf[f->pos_tag - f->tag];
//     ++f->pos_tag;
//     return ch;
// }

int io61_readc(io61_file* f) {
    unsigned char ch;
    if (f->pos_tag == f->end_tag) {
        // if (io61_fill(f) == -1) {
        //     return -1;
        // }
        io61_fill(f);
        if(f->pos_tag == f->end_tag) {
            return -1;
        }
    }
    ch = f->cbuf[f->pos_tag - f->tag];
    ++f->pos_tag;
    return ch;
}


ssize_t io61_read(io61_file* f, unsigned char* buf, size_t sz) {
    // Check invariants.
    assert(f->tag <= f->pos_tag && f->pos_tag <= f->end_tag);
    assert(f->end_tag - f->pos_tag <= f->bufsize);

    size_t pos = 0;
    while (pos < sz) {
        if (f->pos_tag == f->end_tag) {
            // if (io61_fill(f) == -1)
            // {
            //     return -1;
            // }
            io61_fill(f);
            if (f->pos_tag == f->end_tag) {
                break;
            }
        }

        // // This would be faster if you used `memcpy`!
        // buf[pos] = f->cbuf[f->pos_tag - f->tag];
        // ++f->pos_tag;
        // ++pos;

        //faster method
        size_t bytes_avail = f->end_tag - f->pos_tag;
        size_t bytes_read = std::min(bytes_avail, sz-pos);
        memcpy(buf+pos, f->cbuf + (f->pos_tag - f->tag), bytes_read);
        f->pos_tag += bytes_read;
        pos += bytes_read;
        //SAY THAT IT TAKES THE BYTES AVAIL, HOW DOES IT THEN READ IN THE LEFTOVER SZ-POS, DOES IT CALLR EAD AGAIN
    }
    // if (pos != 0 || sz == 0 || errno == 0) {
    //     return pos;
    // } 
    //DONT NEED THIS 
    //ifi keep going then in my fill then check if error EAGAIN or any errors handle, then if thats the case can handle then return pos (as this is what i read deal with jut), if any ones dont want handle then -1
    //if just return pos, and assume read does not fail, can assume this
    //read only fials eagain case, return 0 currently void SO CAN JUST CHANGE TO POS
    // else if (pos == 0) {
    //     return 0;
    // }
    // else {
    //     return -1;
    // }
    //return pos;
    return pos;
}

//two conditions; number of bytes read fromf ill greater than sz, thake sz, other case take what read from fill

// io61_writec(f)
//    Write a single character `c` to `f` (converted to unsigned char).
//    Returns 0 on success and -1 on error.

// WHY DOESNT THIS WORK ITS THE SAEM THING AS BELWO
// int io61_writec(io61_file* f, int c) {
//     unsigned char ch = c;
//     ssize_t nw = io61_write(f, &ch, 1);
//     if (nw == 1) {
//         return 0;
//     } else {
//         return -1;
//     }

    
// }
// int io61_writec(io61_file* f, int c) {
//     unsigned char ch = c;
//     ssize_t nw = write(f->fd, &ch, 1);
//     if (nw == 1) {
//         return 0;
//     } else {
//         return -1;
//     }
// }

// int io61_writec(io61_file* f, int c) {
//     unsigned char ch = c;
//     ssize_t nw = io61_write(f, &ch, 1);
//     if (nw == 1) {
//         return 0;
//     } else {
//         return -1;
//     }
// }

int io61_writec(io61_file* f, int c) {
    //unsigned char ch = c;
    if (f->end_tag == f->tag + f->bufsize) {
        if (io61_flush(f) == -1) {
            return -1;
    } 
    }
    f->cbuf[f->pos_tag - f->tag] = c;
    ++f->pos_tag; 
    ++f->end_tag;
    
    return 0; }
    


// io61_write(f, buf, sz)
//    Writes `sz` characters from `buf` to `f`. Returns `sz` on success.
//    Can write fewer than `sz` characters when there is an error, such as
//    a drive running out of space. In this case io61_write returns the
//    number of characters written, or -1 if no characters were written
//    before the error occurred.

// ssize_t io61_write(io61_file* f, const unsigned char* buf, size_t sz) {
//     // size_t nwritten = 0;
//     // while (nwritten != sz) {
//     //     if (io61_writec(f, buf[nwritten]) == -1) {
//     //         break;
//     //     }
//     //     ++nwritten;
//     // }
//     // if (nwritten != 0 || sz == 0) {
//     //     return nwritten;
//     // } else {
//     //     return -1;
//     // }
//     return write(f->fd, buf, sz);
// }
ssize_t io61_write(io61_file* f, const unsigned char* buf, size_t sz) {
    // Check invariants.
    assert(f->tag <= f->pos_tag && f->pos_tag <= f->end_tag);
    assert(f->end_tag - f->pos_tag <= f->bufsize);

    // Write cache invariant.
    assert(f->pos_tag == f->end_tag);

    /* ANSWER */
    size_t pos = 0;
    while (pos < sz) {
        if (f->end_tag == f->tag + f->bufsize) {
            //io61_flush(f);
            // if (io61_flush(f) == -1) {
            //     return (pos == 0) ? -1: pos;
            // }
            if (io61_flush(f) == -1) {
                return -1;
            } 
        }

        // This would be faster if you used `memcpy`!
        // f->cbuf[f->pos_tag - f->tag] = buf[pos];
        // ++f->pos_tag;
        // ++f->end_tag;
        // ++pos;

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
    //return pos;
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

    if (f -> mode == O_RDONLY) { 
        return 0;
    }
    // Write cache invariant.
    assert(f->pos_tag == f->end_tag); 
//if f mode o_erodlnly return 0


    ssize_t size = f->pos_tag - f->tag;
    ssize_t alr_written = 0;
    while (alr_written < size) {
        ssize_t x = write(f->fd, f->cbuf + alr_written, size-alr_written);
        if (x == -1 && (errno!= EINTR && errno!= EAGAIN)) {
            return -1; //return break
        }
        
        else if (x == -1) {
            continue;
        }
        alr_written += x;
    }
    
    
    // for (int i = 0; data_size - nwritten; i++)
    // {
    //     //copy nwritten + i copy into id_tcbuf [nwritten + i] copiedi nto cbuf[i]
    //     //my c11 is failing and been to multiple 4 OH TFs can't
    //     //says 90112 bytes instead of blank
    //     f->cbuf[i] = f->cbuf[nwritten + i];
    // }
    // f->pos_tag -= (data_size - nwritten);
    f->tag = f->pos_tag;
    return 0;
}


//data size is everything in our cache, and get that by postag - tag
//nwritten currently written in file is 0 from data size
//while (n_written < datasize)
//ssize_t n = write(f->fd, f->cbuf + nwritten,datasize-nwritten);
// if n= -1 error and we do watn them to be EINTR and EAGAIN
    // return -1
//if n = -1 and it is EINTR and EGAIN, we continue
//if update something buy n
//f->tag = f->pos_tag;
 //    return 0;
    /* ANSWER */
//     ssize_t n = write(f->fd, f->cbuf, f->pos_tag - f->tag);
//     //assert((off_t) n == f->pos_tag - f->tag);
//     if (n<0 ){
//         return -1;
//     }
//      f->tag = f->pos_tag;
//      return 0;
        
// }




// int io61_flush(io61_file* f) {
//     (void) f;
//     return 0;
// }


// io61_seek(f, off)
//    Changes the file pointer for file `f` to `off` bytes into the file.
//    Returns 0 on success and -1 on failure.

// int io61_seek(io61_file* f, off_t off) {
//     // if (f->mode & O_WRONLY) {
//     //     if (f->pos_tag != f->tag && io61_flush(f) == -1) {
//     //         return -1;
//     //     }
//     // }
//     off_t r = lseek(f->fd, (off_t) off, SEEK_SET);
//     // Ignore the returned offset unless it’s an error.
//     if (r == -1) {
//         return -1; 
//     } else {
//         return 0;
//     }
//     // f->tag = f->pos_tag = f->end_tag = r;
//     // return 0;
// }

// //mne
// int io61_seek(io61_file* f, off_t off) {
//     if (f->mode & O_WRONLY) {
//         if (f->pos_tag != f->tag && io61_flush(f) == -1) {
//             return -1;
//         }
//     }
//     // if (errno == ESPIPE) {
//     //     return -1;
//     // }

//     if ((off <= f->end_tag) && (off >= f->tag)) {
//         f->pos_tag = off;
//         return 0;
//     }
//     off_t r = lseek(f->fd, (off_t) off, SEEK_SET);
//     // Ignore the returned offset unless it’s an error.
//     if (r == -1) {
//         return -1; }
//     // } else {
//     //     return 0;
//     // }
//     f->tag = f->pos_tag = f->end_tag = off;
//     return 0;
// }

//two cases read and write
//read case think about it in terms of inside cache and seeking outside of cache
//if inside cache then if ((off <= f->end_tag) && (off >= f->tag)) then pos tag = tag, if outside cache, do io61 fill first of the cache size then do this stuff: tag and pos tag equal to offset and the end tag = size of buffer
//in write case dont think of inisde and outside, rather thinnk of always flushing and then doing your stuff
// stuff includs setting tag end pos all to off, flush the size of f
// int io61_seek(io61_file* f, off_t off) {
//     if (f->mode == O_WRONLY) {
//         // Flush any cached data for write operations
        
//         if (io61_flush(f) == -1) {
//             return -1;
//         }
//         off_t result = lseek(f->fd, off, SEEK_SET);
//             if (result == -1) {
//                 return -1;
//             }

//             //think about the case if seeking within the cache, already will ahve to change invaraints
//         // After flushing, reset cache indices to the new offset
//         f->tag = f->pos_tag = f->end_tag = off;
//     } else if (f->mode == O_RDONLY) {
//         // For read operations, check if the seek is within the cache
//         if (off >= f->tag && off < f->end_tag) {
//             // Seek within the cache
//             f->pos_tag = off;
//         } else {
//             // Seek outside the current cache
//             // Reset the cache and treat it as empty at the new position
//             f->tag = f->pos_tag = f->end_tag = off;
//             off_t result = lseek(f->fd, off, SEEK_SET);
//             if (result == -1) {
//                 return -1;
//             }
//             // if (io61_fill(f) == -1){
//             //     return -1;
//             // }
//             io61_fill(f);
//             //f -> end_tag = off + f->bufsize;
//         }
//     }
//     return 0;
// }


int io61_seek(io61_file* f, off_t off) {
    if (f->mode == O_WRONLY) {
        //flush cached data to the drive so it is not lost
        if (io61_flush(f) == -1) {
            return -1;
        }
        off_t r = lseek(f->fd, (off_t) off, SEEK_SET);
        if (r == -1) {
            return -1;
        }
        //think about case if seeking within the cache, will ahve to change invariants
        f->tag = f->pos_tag = f->end_tag = off;
    }
    else if (f->mode == O_RDONLY) {
        //check if seek within cache during read operations
        //SHOULDNT THIS BE LESS THAN EQUAL AND GREATER THAN EQUAL AS WHEN DO THAT THEN DOESNT PASS MAKE CHECK-MP,LP MP5 AS SLOWER
        if (off > f->tag  && off< f->end_tag) {
            //move position by offset (seek's goal)
            f->pos_tag = off;
        }
        else {
            //seek outside of the cache
            f->tag = f->pos_tag = f->end_tag = off;
            off_t r = lseek(f->fd, (off_t) off, SEEK_SET);
            if (r == -1){
                return -1;
            }
            //after seek, need to fill data when reading
            //takes care off the updated position of tags 
            io61_fill(f);
        }
    }
    return 0;
}


// int io61_seek(io61_file* f, off_t off) {
//     if (f->mode & O_WRONLY) {
//         // Flush any cached data for write operations
//         if (io61_flush(f) == -1) {
//             return -1;
//         }
//         // After flushing, reset cache indices to the new offset
//         f->tag = f->pos_tag = f->end_tag = off;
//     } else if (f->mode & O_RDONLY) {
//         // For read operations, check if the seek is within the cache
//         if (off >= f->tag && off < f->end_tag) {
//             // Seek within the cache
//             f->pos_tag = off;
//         } else {
//             // Seek outside the current cache
//             // Align the cache around the new seek position
//             off_t new_tag = std::max(off - f->bufsize / 2, (off_t)0);
//             ssize_t n = pread(f->fd, f->cbuf, f->bufsize, new_tag);
//             if (n > 0) {
//                 f->tag = new_tag;
//                 f->end_tag = new_tag + n;
//                 f->pos_tag = off;
//             } else {
//                 // If pread fails to read any data, handle as an error
//                 return -1;
//             }
//         }
//     }

//     // Perform the low-level seek to update the file descriptor's offset
//     off_t result = lseek(f->fd, off, SEEK_SET);
//     if (result == -1) {
//         return -1;
//     }

//     return 0;
// }


//seems right
// int io61_seek(io61_file* f, off_t off) {
//     if (f->mode & O_WRONLY) {
//         // Flush any cached data for write operations
//         if (io61_flush(f) == -1) {
//             return -1;
//         }
//         // After flushing, reset cache indices to the new offset
//         f->tag = f->pos_tag = f->end_tag = off;
//     } else if (f->mode & O_RDONLY) {
//         // For read operations, check if the seek is within the cache
//         if (off >= f->tag && off < f->end_tag) {
//             // Seek within the cache
//             f->pos_tag = off;
//         } else {
//             // Seek outside the current cache
//             // Align the cache around the new seek position
//             off_t new_tag = std::max(off - f->bufsize / 2, (off_t)0);
//             ssize_t n = pread(f->fd, f->cbuf, f->bufsize, new_tag);
//             if (n > 0) {
//                 f->tag = new_tag;
//                 f->end_tag = new_tag + n;
//                 f->pos_tag = off;
//             } else {
//                 // If pread fails to read any data, handle as an error
//                 return -1;
//             }
//         }
//     }

//     // Perform the low-level seek to update the file descriptor's offset
//     off_t result = lseek(f->fd, off, SEEK_SET);
//     if (result == -1) {
//         return -1;
//     }

//     return 0;
// }


// int io61_seek(io61_file* f, off_t off) {
//     if (f->mode & O_WRONLY) {
//         // Flush the write buffer if necessary
//         if (f->pos_tag != f->tag && io61_flush(f) == -1) {
//             return -1;
//         }
//     }

//      if ((off <= f->end_tag) && (off >= f->tag)) {
//         f->pos_tag = off;
//         return 0;
//     }
//     // Check if seeking backwards and adjust the cache accordingly
//     if (off < f->pos_tag && f->mode == O_RDONLY) {
//         // Attempt to center the cache around the seek target within the file bounds
//         off_t new_tag = std::max(off - f->bufsize / 2, (off_t)0);
//         ssize_t n = pread(f->fd, f->cbuf, f->bufsize, new_tag);
//         if (n > 0) {
//             f->tag = new_tag;
//             f->end_tag = new_tag + n;
//             f->pos_tag = off;
//         } else {
//             // Handle read error or reposition if pread reads 0 bytes
//             return -1;
//         }
//     } else {
//         // Normal seek operation
//         off_t r = lseek(f->fd, off, SEEK_SET);
//         if (r == -1) {
//             return -1;
//         }
//         f->tag = f->pos_tag = f->end_tag = r;
//     }
//     return 0;
// }



// int io61_seek(io61_file* f, off_t off) {
//     if (f->mode & O_WRONLY) {
//         if (f->pos_tag != f->tag && io61_flush(f) == -1) {
//             return -1;
//         }
//     }
//     off_t r = lseek(f->fd, (off_t) off, SEEK_SET);
//     // Ignore the returned offset unless it’s an error.
//    if (r == (off_t) -1) {
//         // Detailed error handling
//         switch (errno) {
//             case EBADF:
//                 fprintf(stderr, "Seek error: Invalid file descriptor.\n");
//                 break;
//             case EINVAL:
//                 fprintf(stderr, "Seek error: Invalid offset or whence.\n");
//                 break;
//             case ESPIPE:
//                 fprintf(stderr, "Seek error: File descriptor is not seekable (pipe, socket, etc.).\n");
//                 break;
//             default:
//                 fprintf(stderr, "Seek error: Unknown error.\n");
//                 break;
//         }
//         return -1;
//     }
//     // } else {
//     //     return 0;
//     // }
//     f->tag = f->pos_tag = f->end_tag = r;
//     return 0;
// }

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

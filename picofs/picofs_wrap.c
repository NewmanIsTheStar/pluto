//#define _GNU_SOURCE 

#include <stdbool.h>
#include <errno.h>
#include <stdarg.h>
#include <fcntl.h>
#include <string.h>
#include "FreeRTOS.h"
#include "semphr.h"
#include "picofs.h"

extern SemaphoreHandle_t picofs_mutex;

PICOFS_FD_T custom_fds[FS_MAX_FILE_DESCRIPTORS];

// Declare the real underlying write function provided by the toolchain/SDK
extern int __real__write(int fd, const char *ptr, int len);
extern int __real__read(int fd, char *ptr, int len);


//TODO: Deal with sneaky calls occuring before file system is initialized -- unlikely but has occured with open http shell at boot
//  In public wrappers, checking if (!picofs_mutex || (xSemaphoreTake(picofs_mutex, PICOFS_MUTEX_TIMEOUT) != pdTRUE)) 
//  handles both pre-initialization calls and mutex timeouts in a single condition.  

// // Hook for fopen()
// int __wrap__open(const char *name, int flags, int mode) 
// {
//     int fd = -1;

//     if (xSemaphoreTake(picofs_mutex, pdMS_TO_TICKS(1000)) != pdTRUE)
//     {
//         errno = EAGAIN; // EBUSY / ETIME 
//         return -1;
//     }
    
//     // find a free slot in custom_fds
//     for (int i = 0; i < FS_MAX_FILE_DESCRIPTORS; i++) 
//     {
//         if (!custom_fds[i].in_use) 
//         {
//             fd = i;
//             break;
//         }
//     }
    
//     if (fd == -1) 
//     {
//         errno = ENFILE; // too many open files
//         xSemaphoreGive(picofs_mutex);
//         return -1;
//     }

//     custom_fds[fd].in_use = true;

//     if (picofs_open_by_name(fd, (char *)name, flags))
//     {
//         // File not found
//         errno = ENOENT; 
//         custom_fds[fd].in_use = false;
//         xSemaphoreGive(picofs_mutex);
//         return -1;
//     }

//     xSemaphoreGive(picofs_mutex);
    
//     return fd + 3; 
// }
// Hook for open() / fopen()
int __wrap__open(const char *name, int flags, int mode)
{
    (void)mode;

    if (!name || (name[0] == '\0'))
    {
        errno = EINVAL;
        return -1;
    }

    if (xSemaphoreTake(picofs_mutex, pdMS_TO_TICKS(1000)) != pdTRUE)
    {
        errno = EAGAIN;
        return -1;
    }

    int fd = -1;

    // Find a free slot in custom_fds
    for (int i = 0; i < FS_MAX_FILE_DESCRIPTORS; i++)
    {
        if (!custom_fds[i].in_use)
        {
            fd = i;
            break;
        }
    }

    if (fd == -1)
    {
        errno = ENFILE;
        xSemaphoreGive(picofs_mutex);
        return -1;
    }

    custom_fds[fd].in_use = true;
    errno = 0;

    if (picofs_open_by_name(fd, (char *)name, flags) != 0)
    {
        if (errno == 0)
        {
            errno = ENOENT;
        }
        custom_fds[fd].in_use = false;
        xSemaphoreGive(picofs_mutex);
        return -1;
    }

    xSemaphoreGive(picofs_mutex);

    return fd + 3;
}


// Hook for open()  -- forwards to __wrap__open
int __wrap_open(const char *name, int flags, ...) 
{
    int mode = 0;
    if (flags & O_CREAT) {
        va_list args;
        va_start(args, flags);
        mode = va_arg(args, int);
        va_end(args);
    }
    return __wrap__open(name, flags, mode);
}

// // Hook for fread()
// /*!
//  * \brief direct, unbuffered read from a low-level file descriptor
//  *
//  * \param fd   The file descriptor (e.g. 0 for standard input, or a value returned by open())
//  * \param ptr  A pointer to the buffer memory where data will be stored
//  * \param len  The maximum number of bytes to read
//  * 
//  * \return The number of bytes actually read (can be less than count), 0 on End-Of-File (EOF), or -1 on error
//  */
// int __wrap__read(int fd, char *ptr, int len) 
// {
//     int bytes_read = 0;
//     int target_fd = fd - 3;

//     if (fd < 3) 
//     {
//         if (fd == 0) 
//         {
//             // Forward stdin directly to the original SDK handler (UART/USB CDC)
//             return __real__read(fd, ptr, len);
//         }
//         else
//         {                
//             return 0;
//         }
//     }
    
//     if (target_fd >= FS_MAX_FILE_DESCRIPTORS || !custom_fds[target_fd].in_use) 
//     {
//         errno = EBADF;
//         return -1;
//     }

//     bytes_read = picofs_read(target_fd, ptr, len);

//     //custom_fds[target_fd].data_offset += bytes_read;  THIS IS DONE IS picofs_read()

//     return(bytes_read); 
// }
// Hook for read() / fread()
/*!
 * \brief Direct, unbuffered read from a low-level file descriptor
 *
 * \param fd   The file descriptor (e.g. 0 for stdin, or a value >= 3 returned by open())
 * \param ptr  Pointer to destination buffer
 * \param len  Maximum number of bytes to read
 * 
 * \return Number of bytes read, 0 on EOF, or -1 on error (with errno set)
 */
int __wrap__read(int fd, char *ptr, int len)
{
    if (fd < 0)
    {
        errno = EBADF;
        return -1;
    }

    if (fd < 3)
    {
        if (fd == 0)
        {
            // Forward stdin directly to the original SDK handler without holding picofs_mutex
            return __real__read(fd, ptr, len);
        }

        errno = EBADF;
        return -1;
    }

    int target_fd = fd - 3;
    if (target_fd >= FS_MAX_FILE_DESCRIPTORS)
    {
        errno = EBADF;
        return -1;
    }

    if (xSemaphoreTake(picofs_mutex, pdMS_TO_TICKS(1000)) != pdTRUE)
    {
        errno = EAGAIN;
        return -1;
    }

    int bytes_read = picofs_read(target_fd, ptr, len);

    xSemaphoreGive(picofs_mutex);

    return bytes_read;
}



// // Hook for fwrite()
// /*!
//  * \brief write from a low-level file descriptor
//  *
//  * \param fd   The file descriptor (e.g. 1 for standard output, or a value returned by open())
//  * \param ptr  A pointer to the buffer memory where data will be stored
//  * \param len  The maximum number of bytes to read
//  * 
//  * \return The number of bytes actually written (can be less than count), 0 on End-Of-File (EOF), or -1 on error
//  */
// int __wrap__write(int fd, char *ptr, int len) 
// {
//     int bytes_written = 0;
//     int target_fd = fd - 3;    

//     // retain SDK standard output routing for printf via stdout/stderr (1 and 2)
//     if (fd == 1 || fd == 2) 
//     {
//         // forward directly to the original SDK/Newlib handler
//         return __real__write(fd, ptr, len);
//     }

//     if (target_fd >= FS_MAX_FILE_DESCRIPTORS || !custom_fds[target_fd].in_use) 
//     {
//         errno = EBADF;
//         return -1;
//     }

//     bytes_written = picofs_write(target_fd, ptr, len);

//     return(bytes_written);
// }

// Hook for write() / fwrite()
/*!
 * \brief Write to a low-level file descriptor
 *
 * \param fd   The file descriptor (1/2 for stdout/stderr, or >= 3 returned by open())
 * \param ptr  Pointer to source buffer
 * \param len  Number of bytes to write
 * 
 * \return Number of bytes written, or -1 on error (with errno set)
 */
int __wrap__write(int fd, char *ptr, int len)
{
    // Retain SDK standard output routing for printf via stdout/stderr (1 and 2) without holding picofs_mutex
    if ((fd == 1) || (fd == 2))
    {
        return __real__write(fd, ptr, len);
    }

    if (fd < 3)
    {
        errno = EBADF;
        return -1;
    }

    int target_fd = fd - 3;
    if (target_fd >= FS_MAX_FILE_DESCRIPTORS)
    {
        errno = EBADF;
        return -1;
    }

    if (xSemaphoreTake(picofs_mutex, pdMS_TO_TICKS(1000)) != pdTRUE)
    {
        errno = EAGAIN;
        return -1;
    }

    int bytes_written = picofs_write(target_fd, ptr, len);

    xSemaphoreGive(picofs_mutex);

    return bytes_written;
}


// // Hook for fseek()  
// /*!
//  * \brief repositions the file offset of the open file fd to offset (ptr?) according to the directive whence (dir?)
//  *
//  * \param fd   The file descriptor (e.g., 0 for standard input, or a value returned by open())
//  * \param ptr  called offset in posix api used by applications
//  * \param dir  called whence in posix api used by applicaitons
//  * 
//  * \return The number of bytes actually read (can be less than count), 0 on End-Of-File (EOF), or -1 on error
//  */
// int __wrap__lseek(int fd, int ptr, int dir) 
// {
//     int target_fd = fd - 3;
//     if (fd < 3 || target_fd >= FS_MAX_FILE_DESCRIPTORS || !custom_fds[target_fd].in_use) 
//     {
//         errno = EBADF;
//         return -1;
//     }
    
//     return (picofs_lseek(target_fd, ptr, dir));
// }
// Hook for lseek() / fseek()
/*!
 * \brief Repositions the file offset of the open file descriptor fd
 *
 * \param fd   The file descriptor (>= 3 returned by open())
 * \param ptr  Byte offset relative to directive dir (whence)
 * \param dir  SEEK_SET, SEEK_CUR, or SEEK_END
 * 
 * \return Resulting offset in bytes from the start of the file, or -1 on error (with errno set)
 */
int __wrap__lseek(int fd, int ptr, int dir)
{
    if ((fd >= 0) && (fd < 3))
    {
        errno = ESPIPE;
        return -1;
    }

    int target_fd = fd - 3;
    if ((fd < 3) || (target_fd >= FS_MAX_FILE_DESCRIPTORS))
    {
        errno = EBADF;
        return -1;
    }

    if (xSemaphoreTake(picofs_mutex, pdMS_TO_TICKS(1000)) != pdTRUE)
    {
        errno = EAGAIN;
        return -1;
    }

    int new_offset = picofs_lseek(target_fd, ptr, dir);

    xSemaphoreGive(picofs_mutex);

    return new_offset;
}


// // Hook for fclose()
// int __wrap__close(int fd) 
// {
//     int target_fd = fd - 3;
    
//     if (fd < 3 || target_fd >= FS_MAX_FILE_DESCRIPTORS || !custom_fds[target_fd].in_use) 
//     {
//         errno = EBADF;
//         return -1;
//     }

//     if (xSemaphoreTake(picofs_mutex, pdMS_TO_TICKS(1000)) == pdTRUE)
//     {    
//         picofs_close(target_fd);
    
//         custom_fds[target_fd].in_use = false;

//         xSemaphoreGive(picofs_mutex);
//     }

//     return 0;
// }

// Hook for close() / fclose()
int __wrap__close(int fd)
{
    int target_fd = fd - 3;

    if ((fd < 3) || (target_fd >= FS_MAX_FILE_DESCRIPTORS))
    {
        errno = EBADF;
        return -1;
    }

    if (xSemaphoreTake(picofs_mutex, pdMS_TO_TICKS(1000)) != pdTRUE)
    {
        errno = EAGAIN;
        return -1;
    }

    if (!custom_fds[target_fd].in_use)
    {
        xSemaphoreGive(picofs_mutex);
        errno = EBADF;
        return -1;
    }

    int err = picofs_close(target_fd);

    // Keep slot marked in_use if close was postponed until active mmap() mappings are unmapped
    if (!custom_fds[target_fd].mmap_delayed_close)
    {
        custom_fds[target_fd].in_use = false;
    }

    xSemaphoreGive(picofs_mutex);

    if (err != 0)
    {
        errno = (err == -2) ? ENOSPC : EIO;
        return -1;
    }

    return 0;
}


// Hook for close()
int __wrap_close(int fd) 
{
    return __wrap__close(fd); 
}

// // Hook for fstat()
// int __wrap__fstat(int fd, struct stat *st) 
// {
//     int file_size;
//     int target_fd = fd - 3;

//     if (fd < 3 || target_fd >= FS_MAX_FILE_DESCRIPTORS || !custom_fds[target_fd].in_use) 
//     {
//         errno = EBADF;
//         return -1;
//     }

//     file_size = picofs_get_file_size_from_fd(target_fd);

//     if (file_size >=0)
//     {
//         st->st_size = file_size;
//     }
//     st->st_mode = S_IFREG; // Flag as a regular file


//     return 0;
// }
// Hook for fstat()
int __wrap__fstat(int fd, struct stat *st)
{
    if (!st)
    {
        errno = EFAULT;
        return -1;
    }

    memset(st, 0, sizeof(*st));

    // Handle stdin, stdout, stderr as character devices for newlib stdio buffering
    if ((fd >= 0) && (fd < 3))
    {
        st->st_mode = S_IFCHR;
        st->st_blksize = FS_PAGE_SIZE;
        return 0;
    }

    int target_fd = fd - 3;

    if ((fd < 3) || (target_fd >= FS_MAX_FILE_DESCRIPTORS))
    {
        errno = EBADF;
        return -1;
    }

    int file_size = -1;
    uint32_t status = 0;

    if (xSemaphoreTake(picofs_mutex, pdMS_TO_TICKS(1000)) == pdTRUE)
    {
        if (custom_fds[target_fd].in_use)
        {
            file_size = picofs_get_file_size_from_fd(target_fd);
            status = custom_fds[target_fd].file_status;
        }
        xSemaphoreGive(picofs_mutex);
    }
    else
    {
        errno = EBUSY;
        return -1;
    }

    if (file_size < 0)
    {
        errno = EBADF;
        return -1;
    }

    st->st_size = (off_t)file_size;
    st->st_mode = S_IFREG | S_IRUSR | S_IWUSR | ((status & STS_EXECUTABLE) ? S_IXUSR : 0);
    st->st_nlink = 1;
    st->st_blksize = FS_PAGE_SIZE;
    st->st_blocks = (blkcnt_t)((file_size + 511) / 512);

    return 0;
}


int _isatty(int fd) 
{
    if (fd < 3) return 1; // Stdin, stdout, stderr are tty devices
    return 0;
}

// // Hook for unlink
// int __wrap__unlink(const char *name) 
// {
//     int err = -1;

//     if (xSemaphoreTake(picofs_mutex, pdMS_TO_TICKS(1000)) == pdTRUE)
//     {  
//         err = picofs_unlink_by_name(name);

//         xSemaphoreGive(picofs_mutex);
//     }

//     return(err);
// }
// Hook for unlink() / remove()
int __wrap__unlink(const char *name)
{
    if (!name || (name[0] == '\0'))
    {
        errno = ENOENT;
        return -1;
    }

    if (xSemaphoreTake(picofs_mutex, pdMS_TO_TICKS(1000)) != pdTRUE)
    {
        errno = EAGAIN;
        return -1;
    }

    int err = picofs_unlink_by_name(name);

    xSemaphoreGive(picofs_mutex);

    return err;
}


// Hook for rename
int __wrap_rename(const char *old_path, const char *new_path) 
{

    return(picofs_rename(new_path, old_path));  // NB picofs_rename takes care of locking internally

    return 0;
}

// // Hook for stat
// int _stat(const char *filepath, struct stat *st) 
// {    
//     st->st_size = picofs_get_file_size((char *)filepath);

//     return 0;
// }
// Hook for stat() (rename to __wrap__stat if -Wl,--wrap=_stat is enabled in CMake)
int _stat(const char *filepath, struct stat *st)
{
    if (!filepath || (filepath[0] == '\0'))
    {
        errno = ENOENT;
        return -1;
    }

    if (!st)
    {
        errno = EFAULT;
        return -1;
    }

    memset(st, 0, sizeof(*st));

    if (xSemaphoreTake(picofs_mutex, pdMS_TO_TICKS(1000)) != pdTRUE)
    {
        errno = EAGAIN;
        return -1;
    }

    int file_size = picofs_get_file_size((char *)filepath);

    xSemaphoreGive(picofs_mutex);

    if (file_size < 0)
    {
        errno = ENOENT;
        return -1;
    }

    st->st_size = (off_t)file_size;
    st->st_mode = S_IFREG | S_IRUSR | S_IWUSR;
    st->st_nlink = 1;
    st->st_blksize = FS_PAGE_SIZE;
    st->st_blocks = (blkcnt_t)((file_size + 511) / 512);

    return 0;
}



// Hook for ftruncate
int __wrap_ftruncate(int fd, off_t length) 
{
    int target_fd = fd - 3; 
    int result = 0;

    if (fd < 3 || target_fd >= FS_MAX_FILE_DESCRIPTORS || !custom_fds[target_fd].in_use) 
    {
        errno = EBADF;
        return -1;
    }

    if (length < 0) 
    {
        errno = EINVAL; // Invalid argument
        return -1;
    }

    result = picofs_ftruncate(target_fd, length);
    
    if (result != 0) 
    {
        errno = EIO; // Or map to a more specific error like ENOSPC (No space left)
        return -1;
    }

    return 0; // Success
}

//extern int access(const char *pathname, int mode);

// Hook for access
int __wrap_access(const char *path, int amode) 
{
    // we ignore amode
    return(picofs_access(path)); 
}

// TODO --- support reentrant version too
// #include <unistd.h>
// #include <reent.h>
// #include <errno.h>

// /**
//  * 1. The Internal Newlib Reentrant Wrapper
//  * This gets hit by internal Newlib operations.
//  */
// int __wrap__ftruncate_r(struct _reent *r, int fd, off_t length) {
//     // ⚠️ TODO: Map 'fd' to your specific file system handler (e.g., LittleFS, FatFS)
//     // Example pseudocode:
//     // if (!is_valid_fd(fd)) {
//     //     r->_errno = EBADF;
//     //     return -1;
//     // }
//     //
//     // int result = your_fs_truncate(fd, length);
//     // if (result != 0) {
//     //     r->_errno = EINVAL; // Or appropriate error mapping
//     //     return -1;
//     // }

//     return 0; // Return 0 on success
// }

// /**
//  * 2. The Standard POSIX Wrapper
//  * This gets hit if your application code calls ftruncate(fd, length) directly.
//  */
// int __wrap_ftruncate(int fd, off_t length) {
//     // Forward the call directly to the reentrant wrapper using the current context
//     return __wrap__ftruncate_r(_REENT, fd, length);
// }
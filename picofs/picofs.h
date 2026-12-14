#ifndef PICOFS_H
#define PICOFS_H

// set this to 1 to direct text output to the http shell (TODO: move switch to CMakeLists.txt)
#define USE_HTTP_SHELL (1)

// set this to 1 to use a chunk of RAM to simulate flash for testing/development purposes
#define FS_FAKE_FLASH (0)

// uncached and untranslated file system access to flash
// Explanation: the file system always sees flash at the same location even when the executable code  
// is using address translation to run from a non-standard location (aka "virtual memory")
#define FS_BASE XIP_NOCACHE_NOALLOC_NOTRANSLATE_BASE 

// set this to 1 if FS_BASE is set to use cache when the file system accesses flash (this will slow code execution)
#define FLASH_CACHE_DUPLICATION_POSSIBLE (0)

// file system location and sizing
#if FS_FAKE_FLASH == 1
#define FS_SECTOR_SIZE (1024)
#define FS_EXE_BLOCK_SIZE (1024)
#define FS_TEST_ROWS (128)
#define FS_FLASH_BASE ((char *)(&test_filesystem))
#define FS_START ((char *)(&test_filesystem))
#define FS_END ((char *)(&test_filesystem) + sizeof(test_filesystem))
#define FS_SIZE (sizeof(test_filesystem))
#define FS_NUM_SECTORS (FS_SIZE/FS_SECTOR_SIZE)
#define FS_FILE_CACHE_MAX (16*1024)
#define FS_FILE_CACHE_MIN (4*1024)
#else
#define FS_SECTOR_SIZE (4096)
#define FS_EXE_BLOCK_SIZE (64*1024)
#define FS_FLASH_BASE (FS_BASE)
#define FS_START ((char *)(FS_BASE + (PICO_FLASH_SIZE_BYTES/2)))
#define FS_END ((char *)(FS_BASE + PICO_FLASH_SIZE_BYTES - (2*FLASH_SECTOR_SIZE)))
#define FS_SIZE (FS_END - FS_START)
#define FS_NUM_SECTORS (FS_SIZE/FS_SECTOR_SIZE)
#define FS_FILE_CACHE_MAX (16*1024)
#define FS_FILE_CACHE_MIN (4*1024)
#endif

#ifndef USEFUL_MACROS
#define USEFUL_MACROS
#define STRNCPY(dst, src, size)  {strncpy((dst), (src), (size)); *((dst)+(size)-1)=0;}
#define STRNCAT(dst, src, size)  {if ((size) > 0) {*((dst)+(size)-1)=0; strncat((dst), (src), (size)-strlen((dst))-1);};}
#define STRAPPEND(dst, src)  {*((dst)+(sizeof(dst))-1)=0; strncat((dst), (src), (sizeof(dst))-strlen((dst))-1);}
#define NUM_ROWS(x) (sizeof(x)/sizeof(x[0]))
#define MASKED_WRITE(dest,src,mask) {(dest) = (((dest) & (~(mask))) | ((src) & (mask)));}
#define CLIP(x, low, high)  (x=(((x)>(high))?(high):(((x)<(low))?(low):(x))))
#define SLEEP_MS(x) (vTaskDelay(x));
#define FORCE_STRING_TERMINATION(x) {x[sizeof(x)-1]=0;}
#define SAFEAROUND(x) ((x) >= 0 ? (int)((x) + 0.5f) : (int)((x) - 0.5f))
#endif

// file system definitions
#define FS_VERION (0)
#define FS_PAGE_SIZE (256)
#define FS_ERASED_CELL_VALUE (255)
#define FS_NUM_FID (255)        // 0-254
#define FS_INVALID_FID (255)
#define FS_MAX_SEQ (255)
#define FS_MAX_FILE_DESCRIPTORS (8)
#define FS_INVALID_FILE_DESCRIPTOR (FS_MAX_FILE_DESCRIPTORS+1)
#define FS_MAX_FILE_SIZE (FS_SIZE - 4*FS_SECTOR_SIZE)


// mmap definitions
#define PROT_NONE  (0)
#define PROT_READ  (1)
#define PROT_WRITE (2)
#define PROT_EXEC  (4)
#define MAP_SHARED  (1)
#define MAP_PRIVATE (2)
#define MAP_ANONYMOUS (0x20)
#define MAP_ANON    MAP_ANONYMOUS
#define MAP_FAILED ((void *)-1)
#define MS_ASYNC (1)
#define MS_SYNC (2)
#define MS_INVALIDATE (4)

// bit definitons
#define BIT0 (0x01)
#define BIT1 (0x02)
#define BIT2 (0x04)
#define BIT3 (0x08)
#define BIT4 (0x10)
#define BIT5 (0x20)
#define BIT6 (0x40)
#define BIT7 (0x80)

// file_status bit definitions
#define STS_DELETED    (BIT0)
#define STS_EXECUTABLE (BIT1)
#define STS_DUPLICATE  (BIT2)
#define STS_UNUSED3    (BIT3)
#define STS_UNUSED4    (BIT4)
#define STS_UNUSED5    (BIT5)
#define STS_PADDING0   (BIT6)
#define STS_PADDING1   (BIT7)

// REAL FLASH
// #define FLASH_SCAN_START (0x10000000UL)
// #define FLASH_SCAN_END (0x10000000UL + PICO_FLASH_SIZE_BYTES)

// FAKE FLASH
#define FLASH_SCAN_START FS_START
#define FLASH_SCAN_END FS_END

// print to http shell or sdk default
#if USE_HTTP_SHELL == 1
#include "shell.h"
#define picofs_printf(format, ...) shell_printf(format, ##__VA_ARGS__)
#else
#define picofs_printf(format, ...) printf(format, ##__VA_ARGS__)
#endif

#define STS_TAIL_PAD_SHIFT      6u
#define STS_TAIL_PAD_MASK       (0x03u << STS_TAIL_PAD_SHIFT)

#define PICOFS_SET_TAIL_PAD(status, pad) \
    (((status) & ~STS_TAIL_PAD_MASK) | (((uint8_t)(pad) & 0x03u) << STS_TAIL_PAD_SHIFT))

#define PICOFS_GET_TAIL_PAD(status) \
    (((status) & STS_TAIL_PAD_MASK) >> STS_TAIL_PAD_SHIFT)

// Logical payload byte length (excluding 0..3 tail padding bytes and 32-byte trailer)
#define PICOFS_LOGICAL_DATA_LEN(trailer) \
    ((trailer)->file_size - sizeof(FILE_TRAILER_T) - PICOFS_GET_TAIL_PAD((trailer)->file_status))

#define PICOFS_MUTEX_TIMEOUT (5000)

typedef struct file_trailer
{
    uint8_t magic_number[4];   // "pfs"
    uint8_t picofs_version;
    uint8_t file_id;     
    uint8_t file_sequence;
    uint8_t file_status;
    uint32_t file_size;        
    uint32_t crc;
    char name[16];
} FILE_TRAILER_T;

typedef struct 
{
    bool in_use;                           // reserves file descriptor (open, close, unlink, copy)
    int flags;                             // open: flags passed when opening file
    int mmap_ref_count;                    // mmap: number of active mappings
    bool mmap_delayed_close;               // mmap: close was postponed due to an active mapping   
    uint8_t rollover_fid;                  // sync: previous fid pending deletion when we next write to flash      
    FILE_TRAILER_T *flash_file_trailer;    // flash: file trailer
    char *flash_file;                      // flash: file start
    size_t flash_file_len;                 // flash: length of file including trailer   
    uint8_t file_status;                   // flash: file status  
    uint8_t *flash_reserved_start;         // flash: start of flash reservation for large files that cannot be fully cached in RAM
    uint8_t *flash_reserved_end;           // flash: end of flash reservation for large files that cannot be fully cached in RAM    
    char *cache;                           // RAM: file start
    size_t cache_len;                      // RAM: cache size
    size_t cache_offset;                   // RAM: cache window offset used when cache is too small to hold entire file
    FILE_TRAILER_T cache_trailer;          // RAM: holds trailer while file is being written to cache
    char *data;                            // flash or RAM: data contained in the file 
    size_t data_len;                       // flash or RAM: data length
    size_t data_offset;                    // flash or RAM: offset used by standard C library functions e.g. fread
} PICOFS_FD_T;

typedef struct file_metrics
{
    bool valid; 
    bool pending_deletion;
    FILE_TRAILER_T *trailer;
} FILE_STATUS_T;

typedef struct file_test
{
    uint8_t test_data[FS_PAGE_SIZE-sizeof(FILE_TRAILER_T)];
    FILE_TRAILER_T test_trailer;    
} FILE_TEST_T;

typedef enum
{
    PFS_DISPLAY_QUIET              = 0,
    PFS_DISPLAY_PAGE_NUMBERS       = 1,
    PFS_DISPLAY_PAGE_MAP           = 2,
    PFS_DISPLAY_SHELL_PAGE_NUMBERS = 3,
    PFS_DISPLAY_SHELL_PAGE_MAP     = 4    
} PFS_DISPLAY_TYPE_T;

typedef enum
{
    PFS_ALIGN_BYTE   = 0,
    PFS_ALIGN_PAGE   = 1,
    PFS_ALIGN_SECTOR = 2,
    PFS_ALIGN_BLOCK =  3
} PFS_ALIGNMENT_TYPE_T;

#define picofs_open(fd, name, flags)  (picofs_open_file((fd), (name), (flags), (FS_INVALID_FID), (false), 0))
#define picofs_open_by_name(fd, name, flags)  (picofs_open_file((fd), (name), (flags), (FS_INVALID_FID), (false), 0))
#define picofs_open_for_deletion_by_name(fd, name, flags)  (picofs_open_file((fd), (name), (flags), (FS_INVALID_FID), (true), 0))
#define picofs_open_for_deletion_by_fid(fd, fid, flags)  (picofs_open_file((fd), (NULL), (flags), (fid), (true), 0))
#define picofs_find_by_name(filename, trailer) (picofs_find_file((filename), (FS_INVALID_FID), (trailer)))
#define picofs_find_by_fid(fid, trailer) (picofs_find_file((NULL), (fid), (trailer)))
#define picofs_close(fid) (picofs_close_file((fid), (false)))
#define picofs_close_for_deletion(fid) (picofs_close_file((fid), (true)))
#define picofs_unlink_by_name(name) (picofs_unlink((name), (FS_INVALID_FID)))
#define picofs_unlink_by_fid(fid) (picofs_unlink((NULL), (fid)))

int picofs_access(const char *filename);
int picofs_unlink(const char *name, uint8_t fid);
int picofs_find_file(const char *filename, uint8_t fid, FILE_TRAILER_T **trailer);
int picofs_list_all_files_from_flash(char *filter, bool ignore_crc);
int picofs_list_all_files_from_cache(char *filter);
int picofs_find_page_status(PFS_DISPLAY_TYPE_T display);
int picofs_find_contiguous_free_area(size_t requested_size, uint8_t **start_of_area, size_t *actual_size, PFS_ALIGNMENT_TYPE_T flash_alignment);
bool picofs_file_in_use(FILE_TRAILER_T *file_trailer, int fd);
int picofs_fd_initialize(int fd, int flags, FILE_TRAILER_T *trailer);
int picofs_cache_allocate(int fd, int flags, size_t known_size);
int picofs_deallocate_cache(int fd);
int picofs_open_file(int fd, const char *name, int flags, uint8_t fid, bool disable_fid_rollover, size_t known_size);
int picofs_read(int fd, char *ptr, int len);
int picofs_write(int fd, const char *ptr, int len);
int picofs_lseek(int fd, int ptr, int dir);
int picofs_create_file_trailer(int fd, const char *name);
int picofs_close_file(int fd, bool disable_purge);
int picofs_delete(char *filename);
int picofs_copy(const char *dst, const char *src);
int picofs_is_latest_file_sequence_from_flash(const char *filename, uint8_t file_id, uint8_t sequence);
uint8_t picofs_get_new_file_id(void);
bool picofs_is_file_deleted_from_flash(uint8_t file_id);
bool picofs_is_file_deleted_from_cache(uint8_t file_id);
int picofs_rename(const char *dst, const char *src);
int picofs_list_files_by_size(void);
void *picofs_mmap(void *addr, size_t len, int prot, int flags, int fd, uint32_t offset);
int picofs_munmap(void *addr, size_t len);
int picofs_erase_obsolete_sectors(bool picofs_mutext_held);
int picofs_consolidate_all_files_in_flash(void);
int picofs_flash_erase_sector_range(int start_block, int end_block);
int picofs_consolidate_files_to_buffer(char * buffer, int len, uint8_t exclude_fid);
int picofs_initialize(void);
int picofs_increment_sequence(FILE_TRAILER_T *trailer);
int picofs_purge_duplicates(const char *filename, uint8_t keep_fid);
int picofs_iter_next_file(FILE_TRAILER_T **current_file, bool ignore_crc);
int picofs_load_test_data(void);
int picofs_flash_program(char *dst, char *src, size_t len);
int picofs_flash_erase(char *dst, size_t len);
uint8_t picofs_list_files_within_size_range(int size_lo, int size_hi, uint8_t *file_id_list, int *file_size_list, int list_len);
uint8_t picofs_find_file_at_location(char *search, FILE_TRAILER_T **trailer);
int picofs_refresh_files(void);
int picofs_ascending_size_compare(const void *a, const void *b);
int picofs_descending_size_compare(const void *a, const void *b);
uint32_t picofs_get_start_sector(const FILE_TRAILER_T *trailer);
uint32_t picofs_get_end_sector(const FILE_TRAILER_T *trailer);
int picofs_append_to_flash(char *dst, size_t dst_len, char *src, size_t src_len);
bool picofs_deleted_file_has_remnants_in_other_sectors(FILE_TRAILER_T *deleted_file);
bool picofs_deleted_file_ready_for_erasure(FILE_TRAILER_T *candidate_file);
void init_crc_subsystem(void);
uint32_t picofs_calculate_crc32(const uint8_t *data_ptr, size_t length);
uint32_t picofs_combine_crc32(uint32_t crc1, uint32_t crc2, size_t len2);
int picofs_ftruncate(int fd, off_t length);
int picofs_generate_tab_completion_file_list(char *buffer, int len);
int picofs_get_file_size(const char *filename);
int picofs_sync_file(int fd, bool disable_purge);
int picofs_sync_file_regular(int fd, bool disable_purge);
int picofs_sync_file_large(int fd, bool disable_purge);
int picofs_msync(void *addr, size_t length, int flags);
int picofs_open_download_file(const char *name, size_t known_size);
int picofs_find_available_fd(void);
int picofs_release_fd(int fd);
uint32_t picofs_calculate_crc32_software(const uint8_t *data, size_t length);
int picofs_cache_realloc(int fd, size_t new_size, uint8_t fill);
bool picofs_cache_contains_entire_file(int fd);
int picofs_cache_expand(int fd);
int picofs_stat(char *filename);
int picofs_get_file_size_from_fd(int fd);
bool picofs_wildcard_match(const char *pattern, const char *str);
bool picofs_is_filename_valid(const char *filename);
int picofs_cache_convert_to_large_file(int fd, size_t offset, size_t flash_reservation_size, PFS_ALIGNMENT_TYPE_T flash_alignment);
char *picofs_get_file_data_ptr(char *filename);
int picofs_find_old_file_in_flash(const char *filename, uint8_t file_id, uint8_t sequence, FILE_TRAILER_T **trailer);
int picofs_unlink_multiple(char *filter);
int picofs_purge_obsolete_sectors(bool picofs_mutext_held);
int picofs_purge_obsolete_deleted_files(bool picofs_mutext_held);
int picofs_purge_file_system(bool picofs_mutext_held);

#endif


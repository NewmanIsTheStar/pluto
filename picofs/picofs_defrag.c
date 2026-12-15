/**
 * Copyright (c) 2025 NewmanIsTheStar
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include "FreeRTOS.h"
#include "semphr.h"
#include "picofs.h"

//prototypes
static size_t picofs_collect_consolidation_files(void);

// external variables
extern PICOFS_FD_T custom_fds[FS_MAX_FILE_DESCRIPTORS];
extern SemaphoreHandle_t picofs_mutex;


//static variables
FILE_STATUS_T consoldation_files[FS_NUM_FID]; 


static size_t picofs_collect_consolidation_files(void)
{
    FILE_TRAILER_T *current = NULL;
    size_t total_size = 0;

    memset(consoldation_files, 0, sizeof(consoldation_files));

    // create list of the latest version of each file including deletions
    while (!picofs_iter_next_file(&current, false))
    {
        if (current)
        {
            if ((!(current->file_status & STS_EXECUTABLE)) &&
                (!picofs_file_in_use(current, FS_INVALID_FILE_DESCRIPTOR)))
            {
                consoldation_files[current->file_id].valid = true;

                if (!consoldation_files[current->file_id].trailer ||
                    (current->file_sequence >= consoldation_files[current->file_id].trailer->file_sequence))
                {
                    consoldation_files[current->file_id].trailer = current;
                }
            }
        }
        else
        {
            picofs_printf("picofs: error: next iter unexpectedly returned a NULL pointer without an error return value\n");
            break;
        }
    }

    // purge deleted files at risk of rollover and compute exact space required
    for (int i = 0; i < FS_NUM_FID; i++)
    {
        if (consoldation_files[i].valid && consoldation_files[i].trailer)
        {
            if ((consoldation_files[i].trailer->file_status & STS_DELETED) &&
                (consoldation_files[i].trailer->file_sequence > (FS_MAX_SEQ - 2)))
            {
                consoldation_files[i].valid = false;
            }
            else
            {
                // already 4-byte aligned for tail-padded files; rounds up any unaligned legacy file
                total_size += (consoldation_files[i].trailer->file_size + 3u) & ~3u;
            }
        }
    }

    return total_size;
}

int picofs_consolidate_all_files_in_flash(void)
{
    int err = -1;
    uint8_t *consolidation_area = NULL;
    size_t consolidation_area_size = 0;
    size_t size_files = 0;
    size_t total_written = 0;
    FILE_TRAILER_T modified_trailer;
    const uint8_t pad_bytes[4] = {0xFF, 0xFF, 0xFF, 0xFF};

    if (xSemaphoreTake(picofs_mutex, pdMS_TO_TICKS(1000)) == pdTRUE)
    {
        size_files = picofs_collect_consolidation_files();

        if (size_files == 0)
        {
            picofs_printf("picofs: no eligible files to consolidate\n");
            picofs_refresh_files();
            xSemaphoreGive(picofs_mutex);
            return 0;
        }

        // find free flash to store the consolidated files
        picofs_find_contiguous_free_area(size_files, &consolidation_area, &consolidation_area_size, PFS_ALIGN_SECTOR);

        if (!consolidation_area)
        {
            picofs_printf("picofs: attempt to free up space by erasing obsolete blocks\n");
            picofs_purge_file_system(true);

            // re-scan flash because purging may have moved or erased existing trailer addresses
            size_files = picofs_collect_consolidation_files();

            if (size_files == 0)
            {
                picofs_refresh_files();
                xSemaphoreGive(picofs_mutex);
                return 0;
            }

            if (picofs_find_contiguous_free_area(size_files, &consolidation_area, &consolidation_area_size, PFS_ALIGN_SECTOR))
            {
                picofs_printf("After erasure, we still have insufficient space to consolidate.  --DEFRAG ABORTED--\n");
                consolidation_area = NULL;
            }
        }

        // sort list by size
        qsort(consoldation_files, NUM_ROWS(consoldation_files), sizeof(FILE_STATUS_T), picofs_descending_size_compare);

        total_written = 0;

        if (consolidation_area)
        {
            bool write_failed = false;

            for (int i = 0; i < FS_NUM_FID; i++)
            {
                if (!consoldation_files[i].valid || !consoldation_files[i].trailer)
                {
                    continue;
                }

                FILE_TRAILER_T *src_trailer = consoldation_files[i].trailer;
                size_t src_data_len = src_trailer->file_size - sizeof(FILE_TRAILER_T);
                uint32_t extra_tail_pad = (4u - (src_trailer->file_size & 3u)) & 3u;
                size_t aligned_file_size = src_trailer->file_size + extra_tail_pad;

                // append file data (which already includes any existing tail-padding)
                if (src_data_len > 0)
                {
                    if (picofs_append_to_flash(
                            (char *)consolidation_area,
                            consolidation_area_size,
                            (char *)src_trailer + sizeof(FILE_TRAILER_T) - src_trailer->file_size,
                            src_data_len) != 0)
                    {
                        write_failed = true;
                        break;
                    }
                }

                // make local copy of trailer and increment sequence
                memcpy(&modified_trailer, src_trailer, sizeof(FILE_TRAILER_T));
                picofs_increment_sequence(&modified_trailer);

                // normalize any unaligned legacy file to 4-byte tail-padded
                if (extra_tail_pad != 0)
                {
                    if (picofs_append_to_flash((char *)consolidation_area, consolidation_area_size, (char *)pad_bytes, extra_tail_pad) != 0)
                    {
                        write_failed = true;
                        break;
                    }
                    modified_trailer.file_size += extra_tail_pad;
                    modified_trailer.file_status = PICOFS_SET_TAIL_PAD(modified_trailer.file_status, extra_tail_pad);
                }

                // append modified trailer (guaranteed 4-byte aligned)
                if (picofs_append_to_flash((char *)consolidation_area, consolidation_area_size, (char *)&modified_trailer, sizeof(FILE_TRAILER_T)) != 0)
                {
                    write_failed = true;
                    break;
                }

                total_written += aligned_file_size;
                picofs_printf("picofs: consolidated file: %lu bytes\t\t%s\n", (unsigned long)aligned_file_size, src_trailer->name);

                // check for FID rollover
                if (modified_trailer.file_id != src_trailer->file_id)
                {
                    // total_written and sizeof(FILE_TRAILER_T) (32B) are both 4-byte aligned
                    if (consolidation_area_size >= (size_files + sizeof(FILE_TRAILER_T)))
                    {
                        size_files += sizeof(FILE_TRAILER_T);

                        modified_trailer.file_id = src_trailer->file_id;
                        modified_trailer.file_sequence = FS_MAX_SEQ;
                        modified_trailer.file_status |= STS_DELETED;
                        modified_trailer.file_size = sizeof(FILE_TRAILER_T);
                        modified_trailer.crc = 0;

                        if (picofs_append_to_flash((char *)consolidation_area, consolidation_area_size, (char *)&modified_trailer, sizeof(FILE_TRAILER_T)) != 0)
                        {
                            write_failed = true;
                            break;
                        }
                        total_written += sizeof(FILE_TRAILER_T);

                        picofs_printf("Rollover: deleted inline name = %s FID = %d\n", modified_trailer.name, modified_trailer.file_id);
                    }
                    else
                    {
                        consoldation_files[i].pending_deletion = true;
                    }
                }

                if (total_written >= size_files)
                {
                    picofs_printf("picofs: consolidate: reached total consolidated size of %zu bytes @ FID %d\n", size_files, src_trailer->file_id);

                    for (int j = i + 1; j < FS_NUM_FID; j++)
                    {
                        if (consoldation_files[j].valid && consoldation_files[j].trailer)
                        {
                            picofs_printf("picofs: NOT consolidating: %s\n", consoldation_files[j].trailer->name);
                        }
                    }
                    break;
                }
            }

            // flush the last page to flash
            if (picofs_append_to_flash(NULL, 0, NULL, 0) != 0)
            {
                write_failed = true;
            }

            if (!write_failed)
            {
                for (int i = 0; i < FS_NUM_FID; i++)
                {
                    if (consoldation_files[i].valid && consoldation_files[i].trailer && consoldation_files[i].pending_deletion)
                    {
                        picofs_unlink(consoldation_files[i].trailer->name, consoldation_files[i].trailer->file_id);
                        consoldation_files[i].pending_deletion = false;
                        picofs_printf("picofs: cleanup after FID rollover of %s\n", consoldation_files[i].trailer->name);
                    }
                }
            }

            picofs_printf("picofs: consolidation completed consolidated size is %zu bytes (out of %zu bytes)\n", total_written, size_files);

            if (!write_failed && (total_written == size_files))
            {
                err = 0;
            }
        }

        picofs_refresh_files();
        xSemaphoreGive(picofs_mutex);
    }

    return err;
}


int picofs_append_to_flash(char *dst, size_t dst_len, char *src, size_t src_len)
{
    static char *current_destination = NULL;
    static char page_buffer[256] __attribute__((aligned(4)));
    static size_t page_index = 0;
    static size_t total_bytes = 0;

    if (dst)
    {
        if (((uintptr_t)(dst - (char *)FS_START)) % 256u != 0)
        {
            picofs_printf("MASSIVE ERROR! Consolidation area is not page aligned %p\n", dst);
            return -1;
        }

        if (dst != current_destination)
        {
            // start new consolidation
            page_index = 0;
            total_bytes = 0;
            current_destination = dst;
        }

        // enforce destination bounds (including bytes currently buffered in page_buffer)
        if ((total_bytes + page_index + src_len) > dst_len)
        {
            picofs_printf("picofs: error: append exceeds consolidation area (%zu > %zu)\n",
                          total_bytes + page_index + src_len, dst_len);
            current_destination = NULL;
            page_index = 0;
            total_bytes = 0;
            return -1;
        }

        // accumulate and write flash once a 256-byte page is ready
        for (size_t src_index = 0; src_index < src_len; src_index++)
        {
            page_buffer[page_index++] = src[src_index];

            if (page_index == 256)
            {
                if (picofs_flash_program(dst + total_bytes, page_buffer, 256) != 0)
                {
                    current_destination = NULL;
                    page_index = 0;
                    total_bytes = 0;
                    return -1;
                }
                page_index = 0;
                total_bytes += 256;
            }
        }
    }
    else
    {
        if (current_destination)
        {
            // only program a final page if there are buffered bytes waiting to be flushed
            if (page_index > 0)
            {
                picofs_printf("flushing partially filled page with %zu bytes of data\n", page_index);
                for (; page_index < 256; page_index++)
                {
                    page_buffer[page_index] = FS_ERASED_CELL_VALUE;
                }

                if (picofs_flash_program(current_destination + total_bytes, page_buffer, 256) != 0)
                {
                    current_destination = NULL;
                    page_index = 0;
                    total_bytes = 0;
                    return -1;
                }
                total_bytes += 256;
            }

            page_index = 0;
            current_destination = NULL;
        }
    }

    return 0;
}


int picofs_consolidate_files_to_buffer(char *buffer, int len, uint8_t exclude_fid)
{
    if (!buffer || (len <= 0))
    {
        return -1;
    }

    uint8_t *consolidation_area = (uint8_t *)buffer;
    size_t max_len = (size_t)len;
    size_t total_written = 0;
    FILE_TRAILER_T modified_trailer;
    FILE_TRAILER_T del_trailer;

    memset(consolidation_area, FS_ERASED_CELL_VALUE, max_len);

    // collect latest versions of eligible files (reuses helper from flash consolidation)
    if (picofs_collect_consolidation_files() == 0)
    {
        return 0;
    }

    // sort list by descending size (or ascending if you prefer packing more small files into the tail page)
    qsort(consoldation_files, NUM_ROWS(consoldation_files), sizeof(FILE_STATUS_T), picofs_descending_size_compare);

    // guarantee starting write offset lands on a 4-byte boundary in flash/RAM
    // (0 when caller's preceding file was already 4-byte tail-padded)
    size_t start_align_pad = (4u - ((uintptr_t)consolidation_area & 3u)) & 3u;
    if (start_align_pad >= max_len)
    {
        return 0;
    }
    total_written = start_align_pad;

    for (int i = 0; i < FS_NUM_FID; i++)
    {
        if (!consoldation_files[i].valid || !consoldation_files[i].trailer ||
            (consoldation_files[i].trailer->file_id == exclude_fid))
        {
            continue;
        }

        FILE_TRAILER_T *src_trailer = consoldation_files[i].trailer;
        size_t fsize = src_trailer->file_size;
        size_t data_len = fsize - sizeof(FILE_TRAILER_T);
        size_t extra_tail_pad = (4u - (fsize & 3u)) & 3u;
        size_t aligned_fsize = fsize + extra_tail_pad;
        size_t remaining = max_len - total_written;

        if ((aligned_fsize <= remaining) &&
            (src_trailer->file_sequence < (FS_MAX_SEQ - 1)))
        {
            // normal consolidation: copy payload (including existing tail-pad) + 4-byte-aligned trailer
            if (data_len > 0)
            {
                memcpy(consolidation_area + total_written,
                       (const uint8_t *)src_trailer + sizeof(FILE_TRAILER_T) - fsize,
                       data_len);
            }

            // stage trailer in an aligned stack struct to prevent unaligned struct access
            memcpy(&modified_trailer, src_trailer, sizeof(FILE_TRAILER_T));
            picofs_increment_sequence(&modified_trailer);

            if (extra_tail_pad != 0)
            {
                // buffer is already 0xFF-filled; record extra tail padding for legacy unaligned file
                modified_trailer.file_size += extra_tail_pad;
                modified_trailer.file_status = PICOFS_SET_TAIL_PAD(modified_trailer.file_status, extra_tail_pad);
            }

            memcpy(consolidation_area + total_written + data_len + extra_tail_pad,
                   &modified_trailer,
                   sizeof(FILE_TRAILER_T));

            total_written += aligned_fsize;
        }
        else if (((aligned_fsize + sizeof(FILE_TRAILER_T)) <= remaining) &&
                 (src_trailer->file_sequence == (FS_MAX_SEQ - 1)))
        {
            // special case: consolidation with FID rollover, requires extra 32B deletion tombstone
            memcpy(&modified_trailer, src_trailer, sizeof(FILE_TRAILER_T));

            if (!picofs_increment_sequence(&modified_trailer))
            {
                if (data_len > 0)
                {
                    memcpy(consolidation_area + total_written,
                           (const uint8_t *)src_trailer + sizeof(FILE_TRAILER_T) - fsize,
                           data_len);
                }

                if (extra_tail_pad != 0)
                {
                    modified_trailer.file_size += extra_tail_pad;
                    modified_trailer.file_status = PICOFS_SET_TAIL_PAD(modified_trailer.file_status, extra_tail_pad);
                }

                memcpy(consolidation_area + total_written + data_len + extra_tail_pad,
                       &modified_trailer,
                       sizeof(FILE_TRAILER_T));

                total_written += aligned_fsize;

                // append empty tombstone marking deletion of the old FID (already 4-byte aligned)
                memcpy(&del_trailer, src_trailer, sizeof(FILE_TRAILER_T));
                del_trailer.file_status |= STS_DELETED;
                del_trailer.file_size = sizeof(FILE_TRAILER_T);
                del_trailer.file_sequence = FS_MAX_SEQ;
                del_trailer.crc = 0;

                memcpy(consolidation_area + total_written, &del_trailer, sizeof(FILE_TRAILER_T));
                total_written += sizeof(FILE_TRAILER_T);
            }
        }

        if (total_written >= max_len)
        {
            break;
        }
    }

    return 0;
}

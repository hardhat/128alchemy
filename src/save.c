#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#include <zos_vfs.h>
#include <zos_errors.h>

#include "main.h"
#include "save.h"

//
// Save file format (version 1):
//
//   Offset  Size  Field
//   0       4     magic "128A"
//   4       1     format version (element ids are positional: a version
//                 mismatch means the inventory cannot be interpreted)
//   5       1     element count (0..SAVE_MAX_COUNT)
//   6       N     element ids, N = count
//   6+N     2     16-bit checksum (little-endian) of all preceding bytes
//
// One autosave slot: save_save() runs after every discovery, so a crash
// loses at most the one discovery in progress.  Before every save the
// existing file is copied to "<name>.bak" (read-old -> write-bak ->
// write-new; the VFS has no rename), and at load time a corrupt or
// wrong-version primary falls back to the .bak copy.
//
// Page rule: the kernel rejects VFS buffers that cross a 16KB virtual
// page boundary (zos_check_buffer_size, kernel/vfs.asm), so every data
// transfer goes through safe_read()/safe_write(), which split at page
// boundaries.  Name pointers are page-safe too - check the link map for
// save_name/save_path/probe_path/staging after every rebuild.
//

#define SAVE_MAGIC      "128A"
#define SAVE_VERSION    1
// Must match the element table size in game.c (elements[]).
#define SAVE_MAX_COUNT  102
// 4 magic + 1 version + 1 count + 102 ids + 2 checksum = 110 bytes max.
#define SAVE_FILE_SIZE  (4 + 1 + 1 + SAVE_MAX_COUNT + 2)
// Largest user-chosen save name: the ".bak" suffix (4 chars incl. dot)
// must fit the 15-char filename limit (FILENAME_LEN_MAX - 1).  The
// default "128alch.sav" is 11 chars, so its backup is exactly 15.
#define SAVE_NAME_MAX   11

#define VIRT_PAGE_MASK  0x3FFF  // KERN_MMU_VIRT_PAGES_SIZE = 0x4000

static uint8_t staging[SAVE_FILE_SIZE];       // Assembled save file (build + parse)
static char save_name[FILENAME_LEN_MAX];      // Base filename, e.g. "128alch.sav"
static char save_path[FILENAME_LEN_MAX + 4];  // Resolved location, e.g. "H:/128alch.sav"
static char probe_path[FILENAME_LEN_MAX + 4]; // Candidate path under construction
static bool save_ready;                    // A writable location won at boot

// Write `size` bytes from `buf` to `dev`, splitting at 16KB page boundaries.
static zos_err_t safe_write(zos_dev_t dev, const uint8_t *buf, uint16_t size)
{
    while (size != 0) {
        uint16_t to_edge = (uint16_t)(VIRT_PAGE_MASK + 1 - ((uint16_t)buf & VIRT_PAGE_MASK));
        uint16_t chunk = (size < to_edge) ? size : to_edge;
        uint16_t n = chunk;
        zos_err_t err = write(dev, buf, &n);
        if (err != ERR_SUCCESS) {
            return err;
        }
        if (n != chunk) {
            return ERR_FAILURE; // Short write: treat as failure.
        }
        buf += chunk;
        size -= chunk;
    }
    return ERR_SUCCESS;
}

// Read up to `size` bytes from `dev` into `buf`, splitting at page
// boundaries.  Sets *got to the bytes read (0 at end of file).
static zos_err_t safe_read(zos_dev_t dev, uint8_t *buf, uint16_t size, uint16_t *got)
{
    uint16_t total = 0;
    while (size != 0) {
        uint16_t to_edge = (uint16_t)(VIRT_PAGE_MASK + 1 - ((uint16_t)buf & VIRT_PAGE_MASK));
        uint16_t chunk = (size < to_edge) ? size : to_edge;
        uint16_t n = chunk;
        zos_err_t err = read(dev, buf, &n);
        if (err != ERR_SUCCESS) {
            *got = total;
            return err;
        }
        if (n == 0) {
            break; // End of file.
        }
        if (n > chunk) {
            return ERR_FAILURE; // Device overran the buffer: never trust it.
        }
        buf += n;
        size -= n;
        total += n;
    }
    *got = total;
    return ERR_SUCCESS;
}

static uint16_t sum16(const uint8_t *data, uint16_t len)
{
    uint16_t sum = 0;
    for (uint16_t i = 0; i < len; i++) {
        sum = (uint16_t)(sum + data[i]);
    }
    return sum;
}

// Build the save file for `count` element ids in `inventory` in staging.
// Returns the total file size.
static uint16_t build_save(const uint8_t *inventory, uint8_t count)
{
    memcpy(staging, SAVE_MAGIC, 4);
    staging[4] = SAVE_VERSION;
    staging[5] = count;
    memcpy(&staging[6], inventory, count);
    uint16_t len = (uint16_t)(6 + count);
    uint16_t sum = sum16(staging, len);
    staging[len] = (uint8_t)(sum & 0xFF);
    staging[len + 1] = (uint8_t)(sum >> 8);
    return (uint16_t)(len + 2);
}

// Validate the staged save file: magic, version, plausible count, in-range
// ids and checksum.  A valid checksum does not guarantee sane ids, so
// every id is checked against SAVE_MAX_COUNT (the element table size).
static bool save_valid(uint16_t len)
{
    if (len < 8 || len > SAVE_FILE_SIZE) {
        return false;
    }
    if (memcmp(staging, SAVE_MAGIC, 4) != 0) {
        return false;
    }
    if (staging[4] != SAVE_VERSION) {
        return false;
    }
    uint8_t count = staging[5];
    if ((uint16_t)count > SAVE_MAX_COUNT || len != (uint16_t)(6 + count + 2)) {
        return false;
    }
    for (uint8_t i = 0; i < count; i++) {
        if (staging[6 + i] >= SAVE_MAX_COUNT) {
            return false;
        }
    }
    uint16_t sum = sum16(staging, (uint16_t)(len - 2));
    uint16_t stored = (uint16_t)staging[len - 2] | ((uint16_t)staging[len - 1] << 8);
    return sum == stored;
}

// Read and validate the save at `path` into staging.  Returns true when
// the file is a valid save; staging then holds it for the caller.
static bool load_candidate(const char *path)
{
    zos_dev_t dev = open(path, O_RDONLY);
    if (dev < 0) {
        return false; // No such file (or no such drive).
    }
    bool ok = false;
    zos_stat_t st;
    if (dstat(dev, &st) == ERR_SUCCESS &&
        st.s_size >= 8 && st.s_size <= SAVE_FILE_SIZE) {
        uint16_t got = 0;
        if (safe_read(dev, staging, (uint16_t)st.s_size, &got) == ERR_SUCCESS &&
            got == (uint16_t)st.s_size &&
            save_valid(got)) {
            ok = true;
        }
    }
    close(dev);
    return ok;
}

bool save_possible(void)
{
    return save_ready;
}

bool save_load(uint8_t *inventory, uint8_t *count)
{
    if (!save_ready) {
        return false;
    }
    // Primary first, then the backup copy.  The caller's buffers are only
    // touched after the file is fully validated.
    if (load_candidate(save_path)) {
        uint8_t n = staging[5];
        memcpy(inventory, &staging[6], n);
        *count = n;
        debug_logf("Save: loaded %d elements", n);
        return true;
    }
    strcpy(probe_path, save_path);
    strcat(probe_path, ".bak");
    if (load_candidate(probe_path)) {
        uint8_t n = staging[5];
        memcpy(inventory, &staging[6], n);
        *count = n;
        debug_logf("Save: loaded %d elements (from .bak)", n);
        return true;
    }
    debug_log("Save: no valid save - starting fresh");
    debug_logf("(looked in %s)", save_path);
    return false;
}

bool save_save(const uint8_t *inventory, uint8_t count)
{
    if (!save_ready) {
        return false; // The on-screen warning covers this case.
    }

    // 1. Back up the current save: read the old file, write it to .bak.
    //    Read-old -> write-bak -> write-new: the VFS has no rename, and
    //    the primary is only truncated after the backup is safely written.
    //    A failed backup does not abort the save - worst case the .bak is
    //    stale or missing.
    strcpy(probe_path, save_path);
    strcat(probe_path, ".bak");
    zos_dev_t old = open(save_path, O_RDONLY);
    if (old >= 0) {
        zos_stat_t st;
        if (dstat(old, &st) == ERR_SUCCESS &&
            st.s_size >= 8 && st.s_size <= SAVE_FILE_SIZE) {
            uint16_t got = 0;
            if (safe_read(old, staging, (uint16_t)st.s_size, &got) == ERR_SUCCESS &&
                got == (uint16_t)st.s_size) {
                zos_dev_t bak = open(probe_path, O_WRONLY | O_CREAT | O_TRUNC);
                if (bak >= 0) {
                    zos_err_t werr = safe_write(bak, staging, (uint16_t)st.s_size);
                    close(bak);
                    if (werr != ERR_SUCCESS) {
                        debug_logf("Save: backup write failed (%d)", werr);
                    }
                } else {
                    debug_logf("Save: backup open failed (%d)", bak);
                }
            }
        }
        close(old);
    }

    // 2. Write the new primary (O_TRUNC only now that the backup is safe).
    uint16_t len = build_save(inventory, count);
    zos_dev_t dev = open(save_path, O_WRONLY | O_CREAT | O_TRUNC);
    if (dev < 0) {
        debug_logf("Save: open %s failed (%d)", save_path, -dev);
        return false;
    }
    zos_err_t err = safe_write(dev, staging, len);
    close(dev);
    if (err != ERR_SUCCESS) {
        debug_logf("Save: write failed (%d)", err);
        return false;
    }
    debug_logf("Save: wrote %s (%d elements)", save_path, count);
    return true;
}

// Try a save-location candidate: open for writing (creating if absent).
// Success means the location exists AND is writable; a failed probe is
// harmless (an empty save file fails validation at load time).
static bool try_candidate(const char *path)
{
    zos_dev_t dev = open(path, O_WRONLY | O_CREAT);
    if (dev >= 0) {
        close(dev);
        return true;
    }
    return false;
}

void save_init(const char *param)
{
    // Filename: the launch parameter when it is a usable name (1..11 chars
    // so the ".bak" suffix fits the 15-char filename limit), else the
    // default.  Resolved once at boot; used for the load and every save.
    strcpy(save_name, "128alch.sav");
    if (param != NULL) {
        size_t len = strlen(param);
        if (len != 0 && len <= SAVE_NAME_MAX) {
            strcpy(save_name, param);
        } else {
            // Do not echo the raw parameter: debug_logf's vsprintf buffer
            // is only 256 bytes and the command-line tail is unbounded.
            debug_log("Save: name rejected (1-11 chars), using default");
        }
    }

    // Location: current directory first, then H:/, then B:/ - the first
    // candidate that opens for writing wins.  No drive-enumeration API
    // exists, so each candidate is probed by attempting an open.
    strcpy(probe_path, save_name);
    if (try_candidate(probe_path)) {
        strcpy(save_path, probe_path);
        save_ready = true;
        debug_logf("Save: location %s (current directory)", save_path);
        return;
    }
    strcpy(probe_path, "H:/");
    strcat(probe_path, save_name);
    if (try_candidate(probe_path)) {
        strcpy(save_path, probe_path);
        save_ready = true;
        debug_logf("Save: location %s (H: fallback)", save_path);
        return;
    }
    strcpy(probe_path, "B:/");
    strcat(probe_path, save_name);
    if (try_candidate(probe_path)) {
        strcpy(save_path, probe_path);
        save_ready = true;
        debug_logf("Save: location %s (B: fallback)", save_path);
        return;
    }
    // Nothing writable: the game shows an on-screen warning instead.
    save_ready = false;
    debug_log("Save: no writable location - saving disabled");
}
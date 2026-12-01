/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * physfs_platform_hirav.c -- PhysicsFS's platform layer for Hira-V and for
 * the host reference alike (Hira-V; not part of PhysicsFS, but written
 * against its platform contract in physfs_internal.h, after
 * physfs_platform_posix.c). Files and directories are hirav/hv_sys.h's;
 * only the game's thread uses PhysicsFS (the audio thread plays from memory),
 * so a mutex is a no-op; there are no CD-ROMs.
 *
 * A handle is the descriptor plus one (so descriptor 0 is not NULL).
 */
#define __PHYSICSFS_INTERNAL__
#include "physfs_platforms.h"

#ifdef PHYSFS_PLATFORM_HIRAV

#include <string.h>
#include <stdlib.h>
#include "physfs_internal.h"
#include "hv_sys.h"

static void *to_handle(int fd) { return (void *) (intptr_t) (fd + 1); }
static int to_fd(void *h) { return (int) (intptr_t) h - 1; }

int __PHYSFS_platformInit(void) { return 1; }
void __PHYSFS_platformDeinit(void) { }
void __PHYSFS_platformDetectAvailableCDs(PHYSFS_StringCallback cb, void *data) { (void) cb; (void) data; }

static void *open_with(const char *filename, unsigned flags)
{
    const int fd = hv_open(filename, flags);
    BAIL_IF(fd < 0, PHYSFS_ERR_NOT_FOUND, NULL);
    if (flags & HV_O_APPEND)
    {
        if (hv_seek(fd, 0, HV_SEEK_END) < 0)
        {
            hv_close(fd);
            BAIL(PHYSFS_ERR_IO, NULL);
        }
    }
    return to_handle(fd);
}

void *__PHYSFS_platformOpenRead(const char *filename)
{
    return open_with(filename, HV_O_RDONLY);
}

void *__PHYSFS_platformOpenWrite(const char *filename)
{
    return open_with(filename, HV_O_WRONLY | HV_O_CREAT | HV_O_TRUNC);
}

void *__PHYSFS_platformOpenAppend(const char *filename)
{
    return open_with(filename, HV_O_WRONLY | HV_O_CREAT | HV_O_APPEND);
}

PHYSFS_sint64 __PHYSFS_platformRead(void *opaque, void *buffer, PHYSFS_uint64 len)
{
    PHYSFS_uint64 done = 0;
    while (done < len)
    {
        const PHYSFS_uint64 left = len - done;
        const unsigned chunk = left > 0x40000000u ? 0x40000000u : (unsigned) left;
        const int r = hv_read(to_fd(opaque), (char *) buffer + done, chunk);
        if (r < 0)
            BAIL_IF(done == 0, PHYSFS_ERR_IO, -1);
        if (r <= 0)
            break;
        done += (PHYSFS_uint64) r;
        if ((unsigned) r < chunk)
            break;
    }
    return (PHYSFS_sint64) done;
}

PHYSFS_sint64 __PHYSFS_platformWrite(void *opaque, const void *buffer, PHYSFS_uint64 len)
{
    BAIL_IF(len > 0x7fffffffu, PHYSFS_ERR_INVALID_ARGUMENT, -1);
    const int r = hv_write(to_fd(opaque), buffer, (unsigned) len);
    BAIL_IF(r < 0, PHYSFS_ERR_IO, -1);
    return r;
}

int __PHYSFS_platformSeek(void *opaque, PHYSFS_uint64 pos)
{
    BAIL_IF(hv_seek(to_fd(opaque), (int64_t) pos, HV_SEEK_SET) < 0, PHYSFS_ERR_IO, 0);
    return 1;
}

PHYSFS_sint64 __PHYSFS_platformTell(void *opaque)
{
    const int64_t r = hv_seek(to_fd(opaque), 0, HV_SEEK_CUR);
    BAIL_IF(r < 0, PHYSFS_ERR_IO, -1);
    return r;
}

PHYSFS_sint64 __PHYSFS_platformFileLength(void *opaque)
{
    const int fd = to_fd(opaque);
    const int64_t here = hv_seek(fd, 0, HV_SEEK_CUR);
    BAIL_IF(here < 0, PHYSFS_ERR_IO, -1);
    const int64_t end = hv_seek(fd, 0, HV_SEEK_END);
    hv_seek(fd, here, HV_SEEK_SET);
    BAIL_IF(end < 0, PHYSFS_ERR_IO, -1);
    return end;
}

int __PHYSFS_platformFlush(void *opaque) { (void) opaque; return 1; }

void __PHYSFS_platformClose(void *opaque) { hv_close(to_fd(opaque)); }

int __PHYSFS_platformStat(const char *fn, PHYSFS_Stat *st, const int follow)
{
    (void) follow;
    hv_stat s;
    BAIL_IF(hv_stat_path(fn, &s) < 0, PHYSFS_ERR_NOT_FOUND, 0);
    st->filetype = s.is_dir ? PHYSFS_FILETYPE_DIRECTORY : PHYSFS_FILETYPE_REGULAR;
    st->filesize = s.is_dir ? 0 : (PHYSFS_sint64) s.size;
    st->modtime = s.mtime;
    st->createtime = s.mtime;
    st->accesstime = s.mtime;
    st->readonly = s.read_only;
    return 1;
}

PHYSFS_EnumerateCallbackResult __PHYSFS_platformEnumerate(const char *dirname,
                               PHYSFS_EnumerateCallback callback,
                               const char *origdir, void *callbackdata)
{
    const int fd = hv_open(dirname, HV_O_RDONLY | HV_O_DIRECTORY);
    BAIL_IF(fd < 0, PHYSFS_ERR_NOT_FOUND, PHYSFS_ENUM_ERROR);
    PHYSFS_EnumerateCallbackResult retval = PHYSFS_ENUM_OK;
    char name[256];
    int is_dir;
    while (retval == PHYSFS_ENUM_OK && hv_readdir(fd, name, sizeof name, &is_dir) > 0)
    {
        retval = callback(callbackdata, origdir, name);
        if (retval == PHYSFS_ENUM_ERROR)
            PHYSFS_setErrorCode(PHYSFS_ERR_APP_CALLBACK);
    }
    hv_close(fd);
    return retval;
}

int __PHYSFS_platformMkDir(const char *path)
{
    BAIL_IF(hv_mkdir(path) < 0, PHYSFS_ERR_IO, 0);
    return 1;
}

int __PHYSFS_platformDelete(const char *path)
{
    BAIL_IF(hv_unlink(path) < 0, PHYSFS_ERR_IO, 0);
    return 1;
}

static char *dup_string(const char *s)
{
    const size_t n = strlen(s) + 1;
    char *r = (char *) allocator.Malloc(n);
    BAIL_IF(!r, PHYSFS_ERR_OUT_OF_MEMORY, NULL);
    memcpy(r, s, n);
    return r;
}

/* The base directory is argv[0]'s, as on POSIX: the frontend names the
 * program as if it were in the folder the game is to write to (DXX-Rebirth
 * writes where its program is, with no home directory). */
char *__PHYSFS_platformCalcBaseDir(const char *argv0)
{
    const char *slash = argv0 ? strrchr(argv0, '/') : NULL;
    if (!slash)
        return dup_string("/");
    const size_t n = (size_t) (slash - argv0) + 1;
    char *r = (char *) allocator.Malloc(n + 1);
    BAIL_IF(!r, PHYSFS_ERR_OUT_OF_MEMORY, NULL);
    memcpy(r, argv0, n);
    r[n] = 0;
    return r;
}
char *__PHYSFS_platformCalcUserDir(void) { return dup_string("/"); }
char *__PHYSFS_platformCalcPrefDir(const char *org, const char *app) { (void) org; (void) app; return dup_string("/"); }

void *__PHYSFS_platformGetThreadID(void) { return (void *) (intptr_t) 1; }
void *__PHYSFS_platformCreateMutex(void) { return (void *) (intptr_t) 1; }
void __PHYSFS_platformDestroyMutex(void *mutex) { (void) mutex; }
int __PHYSFS_platformGrabMutex(void *mutex) { (void) mutex; return 1; }
void __PHYSFS_platformReleaseMutex(void *mutex) { (void) mutex; }

#endif  /* PHYSFS_PLATFORM_HIRAV */

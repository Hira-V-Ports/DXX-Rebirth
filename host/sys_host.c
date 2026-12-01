// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.
//
// sys_host.c -- hirav/hv_sys.h over POSIX, for the host reference (Hira-V;
// not part of DXX-Rebirth). DXX-Rebirth.app has the same calls over Hira-V's
// (hirav/sys.cpp).
#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "hv_sys.h"

// A directory "descriptor": the DIR, kept in a small table past the files'.
enum { kDirs = 16, kDirBase = 100000 };
static DIR *s_dirs[kDirs];

int hv_open(const char *path, unsigned flags)
{
	if (flags & HV_O_DIRECTORY)
	{
		for (int i = 0; i < kDirs; ++i)
			if (!s_dirs[i])
			{
				s_dirs[i] = opendir(path);
				return s_dirs[i] ? kDirBase + i : -1;
			}
		return -1;
	}
	int f = (flags & 3) == HV_O_WRONLY ? O_WRONLY : (flags & 3) == HV_O_RDWR ? O_RDWR : O_RDONLY;
	if (flags & HV_O_CREAT) f |= O_CREAT;
	if (flags & HV_O_TRUNC) f |= O_TRUNC;
	if (flags & HV_O_APPEND) f |= O_APPEND;
	const int fd = open(path, f, 0644);
	if (fd >= 0)
	{
		struct stat st;
		if (fstat(fd, &st) == 0 && S_ISDIR(st.st_mode))
		{
			close(fd);
			return -1;
		}
	}
	return fd;
}

int hv_read(int fd, void *buf, unsigned n) { return (int) read(fd, buf, n); }
int hv_write(int fd, const void *buf, unsigned n) { return (int) write(fd, buf, n); }
int64_t hv_seek(int fd, int64_t off, int whence)
{
	return lseek(fd, off, whence == HV_SEEK_SET ? SEEK_SET : whence == HV_SEEK_CUR ? SEEK_CUR : SEEK_END);
}

int hv_close(int fd)
{
	if (fd >= kDirBase && fd < kDirBase + kDirs)
	{
		closedir(s_dirs[fd - kDirBase]);
		s_dirs[fd - kDirBase] = NULL;
		return 0;
	}
	return close(fd);
}

int hv_stat_path(const char *path, hv_stat *out)
{
	struct stat st;
	if (stat(path, &st) != 0)
		return -1;
	out->is_dir = S_ISDIR(st.st_mode);
	out->size = out->is_dir ? 0 : (uint32_t) st.st_size;
	out->read_only = access(path, W_OK) != 0;
	out->mtime = st.st_mtime;
	return 0;
}

int hv_readdir(int fd, char *name, unsigned cap, int *is_dir)
{
	if (fd < kDirBase || fd >= kDirBase + kDirs || !s_dirs[fd - kDirBase])
		return -1;
	for (;;)
	{
		const struct dirent *e = readdir(s_dirs[fd - kDirBase]);
		if (!e)
			return 0;
		if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
			continue;
		snprintf(name, cap, "%s", e->d_name);
		*is_dir = e->d_type == DT_DIR;
		return 1;
	}
}

int hv_mkdir(const char *path) { return mkdir(path, 0755); }
int hv_unlink(const char *path) { return remove(path); }
int hv_rename(const char *from, const char *to) { return rename(from, to); }

uint64_t hv_time_us(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (uint64_t) t.tv_sec * 1000000u + (uint64_t) t.tv_nsec / 1000u;
}

int64_t hv_time_local(void) { return 0; }
void hv_log(const char *line) { fprintf(stderr, "%s\n", line); }
void hv_exit(int code) { exit(code); }

#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include "test.h"

#define TEST(c, ...) ((c) ? 1 : (t_error(#c" failed: " __VA_ARGS__), 0))

static int write_file(const char *dir, const char *name)
{
char path[512];
snprintf(path, sizeof path, "%s/%s", dir, name);
int fd = open(path, O_WRONLY|O_CREAT|O_TRUNC, 0600);
if (fd < 0) return -1;
write(fd, "x", 1);
return close(fd);
}

static int count_entries(DIR *d)
{
int n = 0;
while (readdir(d)) n++;
return n;
}

static int filter_all(const struct dirent *de) { (void)de; return 1; }

int main(void)
{
char tmpl[] = "/tmp/libctest-dirent-XXXXXX";
char *dir = mkdtemp(tmpl);
if (!TEST(dir != NULL, "mkdtemp: %s\n", strerror(errno)))
return t_status;

/* Populate directory with 3 regular files */
const char *names[] = {"alpha", "bravo", "charlie"};
for (size_t i = 0; i < sizeof names / sizeof *names; i++)
TEST(write_file(dir, names[i]) == 0,
"create %s: %s\n", names[i], strerror(errno));

/* opendir / readdir -- expect ., .., and 3 files */
DIR *d = opendir(dir);
if (TEST(d != NULL, "opendir(%s): %s\n", dir, strerror(errno))) {
int n = count_entries(d);
TEST(n == 5, "entry count = %d, want 5\n", n);

/* rewinddir -> iterate again, same count */
rewinddir(d);
int n2 = count_entries(d);
TEST(n2 == n, "rewinddir count = %d, first = %d\n", n2, n);

/* dirfd returns a valid fd pointing at a directory */
int fd = dirfd(d);
if (TEST(fd >= 0, "dirfd = %d\n", fd)) {
struct stat st;
if (TEST(fstat(fd, &st) == 0,
"fstat(dirfd): %s\n", strerror(errno)))
TEST(S_ISDIR(st.st_mode), "dirfd not a directory\n");
}

/* telldir / seekdir: seeking back to the start position
 * should yield all entries again. */
rewinddir(d);
long pos0 = telldir(d);
(void)readdir(d);
seekdir(d, pos0);
int n3 = count_entries(d);
TEST(n3 == n, "after seekdir(start) count = %d, first = %d\n",
n3, n);

closedir(d);
}

/* scandir with alphasort: entries sorted ascending */
struct dirent **list;
int nlist = scandir(dir, &list, filter_all, alphasort);
if (TEST(nlist == 5, "scandir nlist = %d\n", nlist)) {
for (int i = 1; i < nlist; i++)
TEST(strcmp(list[i-1]->d_name, list[i]->d_name) <= 0,
"scandir/alphasort not sorted: %s then %s\n",
list[i-1]->d_name, list[i]->d_name);
}
for (int i = 0; i < nlist; i++) free(list[i]);
free(list);

/* fdopendir on a manually-opened directory fd (fdopendir takes
 * ownership; closedir closes the fd). */
int dfd = open(dir, O_RDONLY|O_DIRECTORY);
if (TEST(dfd >= 0, "open dir: %s\n", strerror(errno))) {
DIR *d2 = fdopendir(dfd);
if (TEST(d2 != NULL, "fdopendir: %s\n", strerror(errno))) {
TEST(count_entries(d2) == 5, "fdopendir count wrong\n");
closedir(d2);
} else {
close(dfd);
}
}

/* Error path: opendir on a clearly absent path. */
errno = 0;
DIR *bad = opendir("/does-not-exist-libctest-dirent-nonexistent-XYZ");
TEST(bad == NULL, "opendir nonexistent returned non-NULL\n");
TEST(errno == ENOENT,
"opendir nonexistent errno = %d (%s), want ENOENT\n",
errno, strerror(errno));

/* Cleanup */
for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
char path[512];
snprintf(path, sizeof path, "%s/%s", dir, names[i]);
unlink(path);
}
rmdir(dir);

return t_status;
}
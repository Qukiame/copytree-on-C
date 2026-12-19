#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <limits.h>

static void die(const char *msg) {
    fprintf(stderr, "err: %s: %s\n", msg, strerror(errno));
    exit(1);
}

static int is_inside(const char *root, const char *path) {
    char rr[PATH_MAX], rp[PATH_MAX];

    if (!realpath(root, rr)) return 0;
    if (!realpath(path, rp)) {
        char parent[PATH_MAX];
        strncpy(parent, path, PATH_MAX - 1);
        parent[PATH_MAX - 1] = 0;
        char *s = strrchr(parent, '/');
        if (!s) return 0;
        *s = 0;
        if (!realpath(parent[0] ? parent : "/", rp)) return 0;
    }

    size_t rl = strlen(rr);
    if (strncmp(rr, rp, rl) != 0) return 0;
    return rp[rl] == 0 || rp[rl] == '/';
}

static int copy_file(const char *src, const char *dst, mode_t mode) {
    int in = open(src, O_RDONLY);
    if (in < 0) {
        fprintf(stderr, "не открыть %s: %s\n", src, strerror(errno));
        return -1;
    }

    int out = open(dst, O_WRONLY | O_CREAT | O_TRUNC, mode);
    if (out < 0) {
        fprintf(stderr, "не создать %s: %s\n", dst, strerror(errno));
        close(in);
        return -1;
    }

    char buf[64 * 1024];
    ssize_t n;
    int rc = 0;

    while ((n = read(in, buf, sizeof(buf))) > 0) {
        ssize_t off = 0;
        while (off < n) {
            ssize_t w = write(out, buf + off, n - off);
            if (w < 0) {
                if (errno == EINTR) continue;
                fprintf(stderr, "не записать %s: %s\n", dst, strerror(errno));
                rc = -1;
                goto done;
            }
            off += w;
        }
    }
    if (n < 0) {
        fprintf(stderr, "не прочитать %s: %s\n", src, strerror(errno));
        rc = -1;
    }

done:
    close(in);
    close(out);
    return rc;
}

static int copy_tree(const char *src, const char *dst) {
    struct stat st;
    if (lstat(src, &st) != 0) {
        fprintf(stderr, "lstat %s: %s\n", src, strerror(errno));
        return -1;
    }

    if (S_ISDIR(st.st_mode)) {
        if (mkdir(dst, st.st_mode & 07777) != 0 && errno != EEXIST) {
            fprintf(stderr, "mkdir %s: %s\n", dst, strerror(errno));
            return -1;
        }

        DIR *d = opendir(src);
        if (!d) {
            fprintf(stderr, "opendir %s: %s\n", src, strerror(errno));
            return -1;
        }

        struct dirent *ent;
        int rc = 0;

        while ((ent = readdir(d))) {
            if (!strcmp(ent->d_name, ".") || !strcmp(ent->d_name, ".."))
                continue;

            char sp[PATH_MAX], dp[PATH_MAX];
            snprintf(sp, sizeof(sp), "%s/%s", src, ent->d_name);
            snprintf(dp, sizeof(dp), "%s/%s", dst, ent->d_name);

            if (copy_tree(sp, dp) != 0) rc = -1;
        }
        closedir(d);
        return rc;
    }
    else if (S_ISREG(st.st_mode)) {
        return copy_file(src, dst, st.st_mode & 07777);
    }
    else if (S_ISLNK(st.st_mode)) {
        char tgt[PATH_MAX];
        ssize_t len = readlink(src, tgt, sizeof(tgt) - 1);
        if (len < 0) {
            fprintf(stderr, "readlink %s: %s\n", src, strerror(errno));
            return -1;
        }
        tgt[len] = 0;
        if (symlink(tgt, dst) != 0) {
            fprintf(stderr, "symlink %s -> %s: %s\n", dst, tgt, strerror(errno));
            return -1;
        }
        return 0;
    }
    else {
        fprintf(stderr, "skip special file: %s\n", src);
        return 0;
    }
}

int main(void) {
    char src[PATH_MAX], dst[PATH_MAX];

    printf("src: ");
    fflush(stdout);
    if (!fgets(src, sizeof(src), stdin)) return 1;
    src[strcspn(src, "\n")] = 0;

    printf("dst: ");
    fflush(stdout);
    if (!fgets(dst, sizeof(dst), stdin)) return 1;
    dst[strcspn(dst, "\n")] = 0;

    struct stat st;
    if (stat(src, &st) != 0) {
        fprintf(stderr, "нету такого: %s (%s)\n", src, strerror(errno));
        return 1;
    }
    if (!S_ISDIR(st.st_mode)) {
        fprintf(stderr, "%s не каталог\n", src);
        return 1;
    }

    if (is_inside(src, dst)) {
        fprintf(stderr, "нельзя копировать в себя\n");
        return 1;
    }

    if (stat(dst, &st) == 0) {
        fprintf(stderr, "уже есть такой путь: %s\n", dst);
        return 1;
    }

    if (copy_tree(src, dst) != 0) {
        fprintf(stderr, "скопировалось с ошибками\n");
        return 1;
    }

    printf("ok %s -> %s\n", src, dst);
    return 0;
}
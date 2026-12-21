#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

/* Device setup before the unmodified Android first-stage init. Android init
 * retains responsibility for logical partitions, AVB, and the SELinux setup. */
static int serial_fd = -1;
static int kmsg_fd = -1;
static int misc_fd = -1;
static int proc_fd = -1;
static char usb_udc[128];
static void recovery(void);
static void note(const char *format, ...);
static int directory(const char *name);

/* Mainline exposes the UFS disks as /dev/sda and /dev/sde, while Android's
 * first-stage fs_mgr expects the board's by-name aliases.  ueventd is not
 * guaranteed to create those aliases before fs_mgr runs, so keep the small
 * board map available from the bootstrap logger. */
static void ensure_block_links(void) {
    static const struct { const char *name, *target; } links[] = {
        {"super", "/dev/sda6"}, {"metadata", "/dev/sda11"},
        {"userdata", "/dev/sda14"}, {"misc", "/dev/sda3"},
        {"cache", "/dev/sda7"}, {"persist", "/dev/sda2"},
        {"vbmeta_system", "/dev/sda9"}, {"recovery", "/dev/sda8"},
        {"keystore", "/dev/sda4"}, {"frp", "/dev/sda5"},
        {"boot", "/dev/sde11"}, {"vbmeta", "/dev/sde16"},
        {"dtbo", "/dev/sde17"}, {"modem", "/dev/sde4"},
        {"dsp", "/dev/sde9"}, {"bluetooth", "/dev/sde5"},
        {"rawdump", "/dev/sde48"}
    };
    /* /dev is remounted by Android init after the handoff.  The directories
     * themselves normally already exist in the new devtmpfs, so their
     * existence cannot be used as a reason to skip the aliases.  Retry the
     * complete map on every logger tick until the first-stage mount sees it.
     */
    if (access("/dev/sda6", F_OK) || access("/dev/sda14", F_OK)) return;
    if (directory("/dev/block")) return;
    if (directory("/dev/block/by-name")) return;
    if (directory("/dev/block/bootdevice")) return;
    if (directory("/dev/block/bootdevice/by-name")) return;
    for (unsigned i = 0; i < sizeof(links) / sizeof(links[0]); i++) {
        if (access(links[i].target, F_OK)) continue;
        char path[256];
        snprintf(path, sizeof(path), "/dev/block/by-name/%s", links[i].name);
        unlink(path);
        int result = symlink(links[i].target, path);
        (void)result;
        snprintf(path, sizeof(path), "/dev/block/bootdevice/by-name/%s", links[i].name);
        unlink(path);
        result = symlink(links[i].target, path);
        (void)result;
    }
    static int announced;
    if (!announced && access("/dev/block/by-name/super", F_OK) == 0) {
        announced = 1;
        note("S6_BLOCK_LINKS_READY super=/dev/sda6 userdata=/dev/sda14\n");
    }
}

static void write_all(int fd, const void *data, size_t length) {
    const char *p = data;
    while (length) {
        ssize_t count = write(fd, p, length);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) break;
        p += count;
        length -= (size_t)count;
    }
}

static void note(const char *format, ...) {
    char buffer[768];
    va_list args;
    va_start(args, format);
    int length = vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    if (length <= 0) return;
    size_t size = (size_t)length < sizeof(buffer) ? (size_t)length : sizeof(buffer) - 1;
    if (serial_fd >= 0) write_all(serial_fd, buffer, size);
    if (kmsg_fd >= 0) write_all(kmsg_fd, buffer, size);
}

static int directory(const char *name) {
    return mkdir(name, 0755) == 0 || errno == EEXIST ? 0 : -1;
}

static int value(const char *name, const char *text) {
    int fd = open(name, O_WRONLY | O_CLOEXEC);
    if (fd < 0) return -1;
    size_t length = strlen(text);
    ssize_t count = write(fd, text, length);
    int saved_errno = errno;
    close(fd);
    errno = saved_errno;
    return count == (ssize_t)length ? 0 : -1;
}

static void fatal(const char *operation) {
    int saved_errno = errno;
    note("S6_ANDROID_BOOTSTRAP_FAILED %s: %s\n", operation, strerror(saved_errno));
    /* Let the host enumerate USB and capture the exact failure before
     * requesting recovery. An immediate reboot can erase this evidence. */
    if (serial_fd >= 0) {
        for (int i = 0; i < 60; i++) {
            note("S6_PROTOCOL_READY v2\nS6_ANDROID_BOOTSTRAP_FAILED %s: %s\n", operation, strerror(saved_errno));
            usleep(500000);
        }
    }
    /* A bootstrap failure must leave the backed-up TWRP reachable. */
    recovery();
    for (;;) sleep(60);
}

static void mount_base(void) {
    if (getpid() != 1) { fprintf(stderr, "This program must be PID 1\n"); exit(2); }
    umask(022);
    const char *directories[] = {"/dev", "/proc", "/sys", "/config", "/odm"};
    for (unsigned i = 0; i < sizeof(directories) / sizeof(directories[0]); i++)
        if (directory(directories[i])) fatal(directories[i]);
    if (mount("devtmpfs", "/dev", "devtmpfs", MS_NOSUID, "mode=0755")) fatal("mount devtmpfs");
    if (mount("proc", "/proc", "proc", MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL)) fatal("mount proc");
    if (mount("sysfs", "/sys", "sysfs", MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL)) fatal("mount sysfs");
    kmsg_fd = open("/dev/kmsg", O_WRONLY | O_CLOEXEC);
    if (kmsg_fd < 0) fatal("open kmsg");
    if (mount("configfs", "/config", "configfs", MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL)) fatal("mount configfs");
}

static void setup_serial(void) {
    const char *base = "/config/usb_gadget/g1";
    char name[256];
    const struct { const char *name, *text; } values[] = {
        {"idVendor", "0x1d6b"}, {"idProduct", "0x0104"},
        {"bcdUSB", "0x0200"}, {"bcdDevice", "0x0100"},
        {"strings/0x409/manufacturer", "EEBBK"},
        {"strings/0x409/product", "S6 Android mainline"},
        {"strings/0x409/serialnumber", "acef70da"},
        {"configs/b.1/strings/0x409/configuration", "serial,adb"}
    };
    const char *directories[] = {"", "strings/0x409", "configs/b.1",
        "configs/b.1/strings/0x409", "functions/acm.usb0"};
    for (unsigned i = 0; i < sizeof(directories) / sizeof(directories[0]); i++) {
        snprintf(name, sizeof(name), "%s/%s", base, directories[i]);
        if (directory(name)) fatal(name);
    }
    for (unsigned i = 0; i < sizeof(values) / sizeof(values[0]); i++) {
        snprintf(name, sizeof(name), "%s/%s", base, values[i].name);
        if (value(name, values[i].text)) fatal(name);
    }
    snprintf(name, sizeof(name), "%s/configs/b.1/serial", base);
    if (symlink("/config/usb_gadget/g1/functions/acm.usb0", name)) fatal("link serial");
    for (int attempt = 0; attempt < 400 && !usb_udc[0]; attempt++) {
        DIR *dir = opendir("/sys/class/udc");
        if (dir) {
            struct dirent *entry;
            while ((entry = readdir(dir))) if (entry->d_name[0] != '.') {
                snprintf(usb_udc, sizeof(usb_udc), "%.120s", entry->d_name);
                break;
            }
            closedir(dir);
        }
        if (!usb_udc[0]) usleep(100000);
    }
    if (!usb_udc[0]) { errno = ENODEV; fatal("find UDC"); }
    if (strspn(usb_udc, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._:-") != strlen(usb_udc)) {
        errno = EINVAL;
        fatal("unexpected UDC name");
    }
    if (value("/config/usb_gadget/g1/UDC", usb_udc)) fatal("bind UDC");
    for (int attempt = 0; attempt < 100; attempt++) {
        serial_fd = open("/dev/ttyGS0", O_RDWR | O_NONBLOCK | O_NOCTTY | O_CLOEXEC);
        if (serial_fd >= 0) break;
        usleep(100000);
    }
    if (serial_fd < 0) fatal("open ttyGS0");
    struct termios options;
    if (tcgetattr(serial_fd, &options) == 0) {
        cfmakeraw(&options);
        tcsetattr(serial_fd, TCSANOW, &options);
    }
    note("S6_ANDROID_BOOTSTRAP USB_UDC=%s\n", usb_udc);
}

static void recovery(void) {
    const char *paths[] = {"/dev/block/by-name/misc", "/dev/block/sda3", "/dev/sda3"};
    int fd = misc_fd >= 0 ? dup(misc_fd) : -1;
    for (unsigned i = 0; fd < 0 && i < sizeof(paths) / sizeof(paths[0]); i++) {
        fd = open(paths[i], O_RDWR | O_CLOEXEC);
        if (fd >= 0) break;
    }
    if (fd < 0) { note("S6_ANDROID_RECOVERY_ERROR open misc: %s\n", strerror(errno)); return; }
    struct stat st;
    if (fstat(fd, &st) || !S_ISBLK(st.st_mode) || major(st.st_rdev) != 8 || minor(st.st_rdev) != 3) {
        close(fd);
        note("S6_ANDROID_RECOVERY_ERROR unexpected misc device\n");
        return;
    }
    char data[2048];
    if (pread(fd, data, sizeof(data), 0) != sizeof(data)) {
        close(fd);
        note("S6_ANDROID_RECOVERY_ERROR read BCB\n");
        return;
    }
    /* Set only command/status/recovery; retain stage and reserved fields. */
    memset(data, 0, 32 + 32 + 768);
    memcpy(data, "boot-recovery", 13);
    ssize_t written = pwrite(fd, data, sizeof(data), 0);
    int synced = fsync(fd);
    close(fd);
    if (written != sizeof(data) || synced) { note("S6_ANDROID_RECOVERY_ERROR write BCB\n"); return; }
    note("S6_ANDROID_RECOVERY BCB saved; rebooting\n");
    sync();
    reboot(RB_AUTOBOOT);
}

static void process_status(void) {
    note("S6_ANDROID_STATUS_BEGIN\n");
    int duplicate = openat(proc_fd, ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    DIR *processes = duplicate >= 0 ? fdopendir(duplicate) : NULL;
    if (processes) {
        struct dirent *entry;
        while ((entry = readdir(processes))) {
            if (strspn(entry->d_name, "0123456789") != strlen(entry->d_name)) continue;
            char path[288], command[256];
            snprintf(path, sizeof(path), "%s/cmdline", entry->d_name);
            int fd = openat(proc_fd, path, O_RDONLY | O_CLOEXEC);
            if (fd < 0) continue;
            ssize_t length = read(fd, command, sizeof(command) - 1);
            close(fd);
            if (length <= 0) continue;
            for (ssize_t i = 0; i < length; i++) if (!command[i]) command[i] = ' ';
            command[length] = 0;
            note("S6_PROCESS %s %s\n", entry->d_name, command);
        }
        closedir(processes);
    }
    note("S6_ANDROID_STATUS_END\n");
}

static void replay_kernel_log(int input) {
    char buffer[8192];
    note("S6_ANDROID_KMSG_REPLAY_BEGIN\n");
    if (lseek(input, 0, SEEK_SET) >= 0) {
        /* Bounded replay includes first-stage failures that happened before
         * the host finished enumerating the USB serial interface. */
        for (unsigned count = 0; count < 4096; count++) {
            ssize_t length = read(input, buffer, sizeof(buffer));
            if (length < 0 && errno == EPIPE) continue;
            if (length <= 0) break;
            struct pollfd available = {.fd = serial_fd, .events = POLLOUT};
            if (poll(&available, 1, 200) > 0) write_all(serial_fd, buffer, (size_t)length);
        }
    }
    note("S6_ANDROID_KMSG_REPLAY_END\n");
}

static void collect_log(int input, int saved) {
    char message[8192], frame[64];
    size_t used = 0, total = 0;
    int overflow = 0;
    note("S6_ANDROID_LOGGER_READY\nS6_PROTOCOL_READY v2\n");
    for (;;) {
        ensure_block_links();
        struct pollfd fds[] = {{.fd = input, .events = POLLIN}, {.fd = serial_fd, .events = POLLIN}};
        int result = poll(fds, 2, 250);
        if (result < 0 && errno != EINTR) _exit(4);
        if (fds[0].revents & POLLIN) {
            ssize_t count = read(input, message, sizeof(message));
            if (count > 0) {
                if (total < 8 * 1024 * 1024) { write_all(saved, message, (size_t)count); total += (size_t)count; }
                write_all(serial_fd, message, (size_t)count);
            }
        }
        if (fds[1].revents & POLLIN) {
            ssize_t count = read(serial_fd, message, sizeof(message));
            for (ssize_t i = 0; i < count; i++) {
                if (message[i] == '\r') continue;
                if (message[i] == '\n') {
                    frame[used] = 0;
                    if (!overflow && !strcmp(frame, "@S6:?")) note("S6_PROTOCOL_READY v2\n");
                    if (!overflow && !strcmp(frame, "@S6:r")) recovery();
                    if (!overflow && !strcmp(frame, "@S6:d")) process_status();
                    if (!overflow && !strcmp(frame, "@S6:k")) replay_kernel_log(input);
                    used = 0;
                    overflow = 0;
                } else if (used + 1 < sizeof(frame)) frame[used++] = message[i];
                else overflow = 1;
            }
        }
        if (fds[1].revents & (POLLHUP | POLLERR | POLLNVAL)) usleep(20000);
    }
}

static void prepare_odm(void) {
    if (mount("tmpfs", "/odm", "tmpfs", MS_NOSUID | MS_NODEV, "mode=0755,size=256m")) fatal("mount ODM payload");
    pid_t child = fork();
    if (child < 0) fatal("fork payload copy");
    if (child == 0) {
        if (serial_fd >= 0) dup2(serial_fd, STDERR_FILENO);
        char *args[] = {"busybox", "cp", "-a", "/s6-odm/.", "/odm/", NULL};
        execv("/s6-busybox", args);
        _exit(127);
    }
    int status = 0;
    if (waitpid(child, &status, 0) != child || !WIFEXITED(status) || WEXITSTATUS(status)) {
        errno = EIO;
        fatal("copy ODM payload");
    }
    FILE *rc = fopen("/odm/etc/init/s6-usb-controller.rc", "w");
    if (!rc) fatal("open UDC init configuration");
    int result = fprintf(rc, "on init\n    setprop sys.usb.controller %s\n", usb_udc);
    int closed = fclose(rc);
    if (result < 0 || closed) fatal("save UDC init configuration");
}

int main(void) {
    mount_base();
    setup_serial();
    ensure_block_links();
    /* Keep these handles before Android moves mounts and frees the old root.
     * The logger's original /dev paths stop resolving after SwitchRoot. */
    proc_fd = open("/proc", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    misc_fd = open("/dev/sda3", O_RDWR | O_CLOEXEC);
    struct stat misc_info;
    if (proc_fd < 0 || misc_fd < 0 || fstat(misc_fd, &misc_info) ||
        !S_ISBLK(misc_info.st_mode) || major(misc_info.st_rdev) != 8 || minor(misc_info.st_rdev) != 3) {
        errno = ENODEV;
        fatal("open protected recovery handles");
    }
    prepare_odm();
    directory("/odm/var");
    directory("/odm/var/log");
    int log_input = open("/dev/kmsg", O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    int log_saved = open("/odm/var/log/boot-kmsg.log", O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (log_input < 0 || log_saved < 0) fatal("open persistent logger descriptors");
    pid_t logger = fork();
    if (logger < 0) fatal("fork log collector");
    if (logger == 0) collect_log(log_input, log_saved);
    close(log_input);
    close(log_saved);
    note("S6_ANDROID_HANDOFF init=/init.android logger=%ld\n", (long)logger);
    /* Allow USB enumeration before Android configures its own gadget. */
    sleep(3);
    /* The Android first stage mounts these three filesystems itself. Open
     * logger descriptors survive detaching this initial device mount. */
    if (umount2("/dev", MNT_DETACH)) fatal("detach bootstrap devtmpfs");
    if (umount2("/proc", MNT_DETACH)) fatal("detach bootstrap proc");
    if (umount("/sys")) fatal("unmount bootstrap sysfs");
    char *args[] = {"/init", NULL};
    char *env[] = {"PATH=/system/bin:/sbin:/vendor/bin", NULL};
    execve("/init.android", args, env);
    fatal("exec Android first-stage init");
    return 1;
}

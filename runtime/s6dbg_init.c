#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <dirent.h>
#include <poll.h>
#include <termios.h>
#include <sys/stat.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <sys/types.h>
#include <linux/fb.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <linux/loop.h>

static int tty = -1;
static int screen_tty = -1;
static pid_t screen_pid = -1;

static int screen_log_enabled(void) {
    FILE *f = fopen("/proc/cmdline", "r");
    if (!f) return 0;
    char *line = NULL, *state = NULL;
    size_t len = 0;
    int enabled = 0;
    if (getline(&line, &len, f) >= 0) {
        char *token = strtok_r(line, " \t\r\n", &state);
        while (token) {
            if (!strcmp(token, "s6.screenlog=1")) enabled = 1;
            if (!strcmp(token, "s6.screenlog=0")) enabled = 0;
            token = strtok_r(NULL, " \t\r\n", &state);
        }
    }
    free(line);
    fclose(f);
    return enabled;
}

static void wr(int fd, const char *s, int n) {
    int off = 0;
    while (off < n) {
        int r = write(fd, s + off, n - off);
        if (r <= 0) { if (r < 0 && errno == EINTR) continue; break; }
        off += r;
    }
}

static void say(const char *fmt, ...) {
    char buf[1024];
    va_list ap; va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n > 0) {
        int len = n > (int)sizeof(buf) ? (int)sizeof(buf) : n;
        wr(1, buf, len);
        if (tty >= 0) wr(tty, buf, len);
        if (screen_tty >= 0) wr(screen_tty, buf, len);
    }
}

static void mk(const char *p) { if (mkdir(p, 0755) != 0 && errno != EEXIST) say("mkdir %s: %s\n", p, strerror(errno)); }
static void wf(const char *p, const char *s) {
    int fd = open(p, O_WRONLY);
    if (fd < 0) { say("openW %s: %s\n", p, strerror(errno)); return; }
    wr(fd, s, strlen(s)); close(fd);
}

static void dump_file(const char *path) {
    char hdr[512];
    int fd = open(path, O_RDONLY | O_NONBLOCK);
    if (fd < 0) { say("=== %s (open failed: %s) ===\n", path, strerror(errno)); return; }
    int n = snprintf(hdr, sizeof(hdr), "\n===== BEGIN %s =====\n", path);
    if (tty >= 0) wr(tty, hdr, n);
    char buf[16384];
    int total = 0, r;
    while ((r = read(fd, buf, sizeof(buf))) > 0) {
        if (tty >= 0) wr(tty, buf, r);
        total += r; if (total > 4*1024*1024) break;
    }
    close(fd);
    n = snprintf(hdr, sizeof(hdr), "\n===== END %s (%d bytes) =====\n", path, total);
    if (tty >= 0) wr(tty, hdr, n);
}

static void dump_pstore(void) {
    DIR *d = opendir("/sys/fs/pstore");
    if (!d) { say("opendir pstore: %s\n", strerror(errno)); return; }
    struct dirent *de;
    while ((de = readdir(d))) {
        if (de->d_name[0] == '.') continue;
        char p[512]; snprintf(p, sizeof(p), "/sys/fs/pstore/%s", de->d_name);
        struct stat st;
        if (stat(p, &st) == 0 && S_ISREG(st.st_mode)) dump_file(p);
    }
    closedir(d);
}

static void dump_kmsg(void) {
    int fd = open("/dev/kmsg", O_RDONLY | O_NONBLOCK);
    if (fd < 0) { say("open kmsg: %s\n", strerror(errno)); return; }
    char hdr[] = "\n===== BEGIN /dev/kmsg =====\n";
    if (tty >= 0) wr(tty, hdr, sizeof(hdr)-1);
    char buf[8192]; int total = 0, r;
    while ((r = read(fd, buf, sizeof(buf)-1)) > 0) {
        if (tty >= 0) wr(tty, buf, r);
        total += r; if (total > 4*1024*1024) break;
    }
    char ftr[] = "\n===== END /dev/kmsg =====\n";
    if (tty >= 0) wr(tty, ftr, sizeof(ftr)-1);
    close(fd);
}

static void listdir(const char *path) {
    DIR *d = opendir(path);
    if (!d) { say("listdir %s: %s\n", path, strerror(errno)); return; }
    struct dirent *de;
    say("\n===== LIST %s =====\n", path);
    while ((de = readdir(d))) if (de->d_name[0] != '.') say("%s\n", de->d_name);
    closedir(d);
}

static void dump_if_exists(const char *path) {
    if (access(path, R_OK) == 0) dump_file(path);
}

static void dump_dir_entries(const char *dir, const char *file) {
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d))) {
        if (de->d_name[0] == '.') continue;
        char p[512];
        snprintf(p, sizeof(p), "%s/%s/%s", dir, de->d_name, file);
        if (access(p, R_OK) == 0) dump_file(p);
    }
    closedir(d);
}

static void dump_all_files_in_dir(const char *dir) {
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d))) {
        if (de->d_name[0] == '.') continue;
        char p[512]; struct stat st;
        snprintf(p, sizeof(p), "%s/%s", dir, de->d_name);
        if (stat(p, &st) == 0 && S_ISREG(st.st_mode)) dump_file(p);
    }
    closedir(d);
}
static void dump_tree(const char *dir, int depth);

static void dump_status(void) {
    mk("/sys/kernel/debug");
    mount("debugfs", "/sys/kernel/debug", "debugfs", 0, NULL);
    listdir("/dev");
    listdir("/dev/dri");
    listdir("/sys/class/drm");
    listdir("/sys/class/backlight");
    listdir("/sys/class/pwm");
    listdir("/sys/class/leds");
    listdir("/sys/kernel/debug/dri");
    dump_tree("/sys/kernel/debug/dri/0", 3);
    listdir("/sys/class/devcoredump");
    dump_tree("/sys/class/devcoredump", 3);
    dump_if_exists("/sys/kernel/debug/devices_deferred");
    dump_if_exists("/sys/kernel/debug/pwm");
    dump_if_exists("/sys/kernel/debug/gpio");
    dump_dir_entries("/sys/class/drm", "status");
    dump_dir_entries("/sys/class/drm", "enabled");
    dump_dir_entries("/sys/class/drm", "modes");
    dump_dir_entries("/sys/class/backlight", "brightness");
    dump_dir_entries("/sys/class/backlight", "max_brightness");
    dump_dir_entries("/sys/class/backlight", "actual_brightness");
    dump_dir_entries("/sys/class/backlight", "bl_power");
    dump_if_exists("/sys/class/pwm/pwmchip0/npwm");
    dump_if_exists("/sys/kernel/debug/dri/0/name");
    dump_if_exists("/sys/kernel/debug/dri/0/clients");
    dump_if_exists("/sys/kernel/debug/clk/clk_summary");
    dump_if_exists("/sys/kernel/debug/regulator/regulator_summary");
    dump_if_exists("/sys/kernel/debug/pm_genpd/pm_genpd_summary");
    dump_if_exists("/proc/interrupts");
    listdir("/sys/kernel/debug/device_component");
    dump_all_files_in_dir("/sys/kernel/debug/device_component");
    listdir("/sys/bus/platform/drivers/msm_dpu");
    listdir("/sys/bus/platform/drivers/msm_dsi");
    listdir("/sys/bus/platform/drivers/msm-mdss");
    listdir("/sys/bus/platform/drivers/msm");
    listdir("/sys/module/msm/parameters");
    listdir("/sys/bus/platform/drivers/qcom_llcc");
}
static void dump_tree(const char *dir, int depth) {
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d))) {
        if (de->d_name[0] == '.') continue;
        if (strcmp(de->d_name, "perf") == 0) continue; /* endless stream: would hang the dump */
        if (strcmp(de->d_name, "hangrd") == 0 || strcmp(de->d_name, "rd") == 0) continue; /* streaming replay buffers: block forever */
        char p[512];
        snprintf(p, sizeof(p), "%s/%s", dir, de->d_name);
        struct stat st;
        if (stat(p, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            if (depth > 0) dump_tree(p, depth - 1);
        } else if (S_ISREG(st.st_mode)) {
            dump_file(p);
        }
    }
    closedir(d);
}

static void fb_fill(unsigned int value) {
    int fd = open("/dev/fb0", O_WRONLY);
    if (fd < 0) { say("open /dev/fb0: %s\n", strerror(errno)); return; }
    unsigned long total = 1600UL * 2176UL * 4UL;
    struct fb_fix_screeninfo fix;
    if (ioctl(fd, FBIOGET_FSCREENINFO, &fix) == 0 && fix.smem_len)
        total = fix.smem_len;
    unsigned int buf[4096];
    for (int i = 0; i < 4096; i++) buf[i] = value;
    unsigned long off = 0;
    while (off < total) {
        size_t n = sizeof(buf); if ((unsigned long)n > total - off) n = total - off;
        ssize_t w = write(fd, buf, n);
        if (w <= 0) { say("write fb0: %s\n", strerror(errno)); break; }
        off += w;
    }
    close(fd);
    say("fb_fill 0x%x: %lu bytes\n", value, off);
}
static void display_off(void) {
    wf("/sys/class/backlight/backlight/brightness", "0");
    fb_fill(0);
    int fd = open("/dev/fb0", O_RDWR);
    if (fd >= 0) {
        int rc = ioctl(fd, FBIOBLANK, FB_BLANK_POWERDOWN);
        say("display: powerdown rc=%d (%s)\n", rc, rc ? strerror(errno) : "ok");
        close(fd);
    }
}

static void display_off_status(void) {
    dump_file("/sys/class/backlight/backlight/brightness");
    dump_file("/sys/class/backlight/backlight/actual_brightness");
    dump_file("/sys/class/graphics/fb0/blank");
}

static int find_partition_dev(const char *partname, char *out, size_t outsz) {
    DIR *d = opendir("/sys/class/block");
    if (!d) return 0;
    struct dirent *de;
    int found = 0;
    while ((de = readdir(d))) {
        char ue[300], buf[1024];
        if (de->d_name[0] == '.') continue;
        snprintf(ue, sizeof(ue), "/sys/class/block/%s/uevent", de->d_name);
        int fd = open(ue, O_RDONLY);
        if (fd < 0) continue;
        int n = read(fd, buf, sizeof(buf) - 1);
        close(fd);
        if (n <= 0) continue;
        buf[n] = 0;
        char *part = strstr(buf, "PARTNAME=");
        if (!part) continue;
        part += 9;
        size_t partlen = strcspn(part, "\r\n");
        if (strlen(partname) != partlen || strncmp(part, partname, partlen)) continue;
        char *p = strstr(buf, "DEVNAME=");
        if (!p) continue;
        p += 8;
        char *e = p; while (*e && *e != '\n' && *e != '\r') e++;
        *e = 0;
        snprintf(out, outsz, "/dev/%s", p);
        found = 1;
        break;
    }
    closedir(d);
    return found;
}



static pid_t wifi_rmtfs_pid = -1;

static void start_wifi_remote_storage(void) {
    if (wifi_rmtfs_pid > 0) {
        int status;
        if (waitpid(wifi_rmtfs_pid, &status, WNOHANG) == 0) {
            say("wifi: rmtfs already running pid=%d\n", (int)wifi_rmtfs_pid);
            return;
        }
        wifi_rmtfs_pid = -1;
    }
    mk("/tmp/rmtfs-parts");
    const char *parts[] = { "modemst1", "modemst2", "fsc", "fsg" };
    for (unsigned int i = 0; i < sizeof(parts) / sizeof(parts[0]); i++) {
        char dev[128], link[256];
        if (!find_partition_dev(parts[i], dev, sizeof(dev))) {
            say("wifi: RMTFS partition %s not found\n", parts[i]);
            return;
        }
        snprintf(link, sizeof(link), "/tmp/rmtfs-parts/%s", parts[i]);
        if (symlink(dev, link) < 0 && errno != EEXIST) {
            say("wifi: RMTFS symlink %s: %s\n", parts[i], strerror(errno));
            return;
        }
    }
    wifi_rmtfs_pid = fork();
    if (wifi_rmtfs_pid == 0) {
        if (tty >= 0) close(tty);
        int logfd = open("/tmp/rmtfs.log", O_WRONLY | O_CREAT | O_APPEND, 0600);
        if (logfd < 0) _exit(126);
        if (dup2(logfd, 1) < 0 || dup2(logfd, 2) < 0) _exit(126);
        if (logfd > 2) close(logfd);
        char *args[] = { "/rmtfs", "-v", "-r", "-P", "-o", "/tmp/rmtfs-parts", NULL };
        char *env[] = { NULL };
        execve(args[0], args, env);
        perror("exec rmtfs");
        _exit(127);
    }
    say("wifi: read-only RMTFS pid=%d (%s), log=/tmp/rmtfs.log\n",
        (int)wifi_rmtfs_pid, wifi_rmtfs_pid < 0 ? strerror(errno) : "started");
}

static void stop_wifi_remote_processor(void) {
    DIR *d = opendir("/sys/class/remoteproc");
    struct dirent *de;
    if (!d) return;
    while ((de = readdir(d))) {
        if (de->d_name[0] == '.') continue;
        char path[512], name[80];
        snprintf(path, sizeof(path), "/sys/class/remoteproc/%s/name", de->d_name);
        FILE *f = fopen(path, "r");
        if (!f) continue;
        char *ok = fgets(name, sizeof(name), f);
        fclose(f);
        if (!ok || strcmp(name, "modem\n")) continue;
        snprintf(path, sizeof(path), "/sys/class/remoteproc/%s/state", de->d_name);
        wf(path, "stop");
        dump_file(path);
        break;
    }
    closedir(d);
}

static pid_t wifi_tftp_pid = -1;

static void start_wifi_file_server(void) {
    if (wifi_tftp_pid > 0) {
        int status;
        pid_t done = waitpid(wifi_tftp_pid, &status, WNOHANG);
        if (done == 0) {
            say("wifi: tqftpserv already running pid=%d\n", (int)wifi_tftp_pid);
            return;
        }
        if (done > 0) say("wifi: tqftpserv exited status=0x%x\n", status);
        wifi_tftp_pid = -1;
    }
    mk("/var");
    mk("/var/lib");
    mk("/var/lib/tqftpserv");
    wifi_tftp_pid = fork();
    if (wifi_tftp_pid == 0) {
        if (tty >= 0) close(tty);
        int logfd = open("/tmp/tqftpserv.log", O_WRONLY | O_CREAT | O_APPEND, 0600);
        if (logfd < 0) _exit(126);
        if (dup2(logfd, 1) < 0 || dup2(logfd, 2) < 0) _exit(126);
        if (logfd > 2) close(logfd);
        char *args[] = { "/tqftpserv", "-d", NULL };
        char *env[] = { NULL };
        execve(args[0], args, env);
        perror("exec tqftpserv");
        _exit(127);
    }
    if (wifi_tftp_pid < 0) {
        say("wifi: tqftpserv fork failed: %s\n", strerror(errno));
        return;
    }
    say("wifi: tqftpserv started pid=%d, log=/tmp/tqftpserv.log\n", (int)wifi_tftp_pid);
}

static void wifi_lookup_services(void) {
    pid_t child = fork();
    if (child < 0) {
        say("wifi: lookup fork failed: %s\n", strerror(errno));
        return;
    }
    if (child == 0) {
        if (tty >= 0) {
            if (dup2(tty, 1) < 0 || dup2(tty, 2) < 0) _exit(126);
            if (tty > 2) close(tty);
        }
        char *args[] = { "/qrtr-lookup", NULL };
        char *env[] = { NULL };
        execve(args[0], args, env);
        _exit(127);
    }
    int status = 0;
    pid_t done;
    do { done = waitpid(child, &status, 0); } while (done < 0 && errno == EINTR);
    say("wifi: qrtr-lookup wait=%d status=0x%x\n", (int)done, status);
}

static void wifi_status(void) {
    listdir("/sys/class/net");
    dump_if_exists("/proc/net/wireless");
    dump_if_exists("/proc/net/qrtr");
    dump_dir_entries("/sys/class/remoteproc", "name");
    dump_dir_entries("/sys/class/remoteproc", "firmware");
    dump_dir_entries("/sys/class/remoteproc", "state");
    listdir("/sys/bus/rpmsg/devices");
    dump_if_exists("/sys/kernel/debug/devices_deferred");
}

/* Keep factory firmware on its original partition, mounted read-only.
 * Loading uses the normal remoteproc/PAS authentication path.
 */
static void start_modem_for_wifi(void) {
    char dev[128];
    if (access("/firmware/image/modem.mdt", R_OK) != 0) {
        if (!find_partition_dev("modem", dev, sizeof(dev))) {
            say("wifi: modem partition not found\n");
            return;
        }
        mk("/firmware");
        if (mount(dev, "/firmware", "vfat", MS_RDONLY | MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL) != 0) {
            say("wifi: read-only firmware mount failed: %s\n", strerror(errno));
            return;
        }
        say("wifi: mounted %s read-only at /firmware\n", dev);
    }
    DIR *firmware = opendir("/firmware/image");
    if (!firmware) {
        say("wifi: firmware/image unavailable: %s\n", strerror(errno));
        return;
    }
    mk("/lib/firmware/qcom");
    mk("/lib/firmware/qcom/sm7150");
    struct dirent *de;
    int links = 0;
    while ((de = readdir(firmware))) {
        if (strncmp(de->d_name, "modem.", 6) &&
            strcmp(de->d_name, "wlanmdsp.mbn") &&
            strncmp(de->d_name, "bdwlan.", 7) &&
            strcmp(de->d_name, "regdb.bin")) continue;
        char src[512], dst[512];
        snprintf(src, sizeof(src), "/firmware/image/%s", de->d_name);
        snprintf(dst, sizeof(dst), "/lib/firmware/qcom/sm7150/%s", de->d_name);
        if (symlink(src, dst) == 0 || errno == EEXIST) links++;
        else say("wifi: symlink %s: %s\n", dst, strerror(errno));
    }
    closedir(firmware);
    if (access("/lib/firmware/qcom/sm7150/modem.mdt", R_OK) != 0) {
        say("wifi: modem.mdt is unavailable\n");
        return;
    }
    say("wifi: %d factory firmware links ready\n", links);
    DIR *remoteprocs = opendir("/sys/class/remoteproc");
    if (!remoteprocs) return;
    while ((de = readdir(remoteprocs))) {
        if (de->d_name[0] == '.') continue;
        char path[512], name[128];
        snprintf(path, sizeof(path), "/sys/class/remoteproc/%s/name", de->d_name);
        FILE *f = fopen(path, "r");
        if (!f) continue;
        char *line = fgets(name, sizeof(name), f);
        fclose(f);
        if (!line) continue;
        name[strcspn(name, "\r\n")] = 0;
        if (strcmp(name, "modem")) continue;
        snprintf(path, sizeof(path), "/sys/class/remoteproc/%s/state", de->d_name);
        int fd = open(path, O_WRONLY);
        if (fd < 0) say("wifi: modem state open failed: %s\n", strerror(errno));
        else {
            ssize_t written = write(fd, "start", 5);
            say("wifi: modem start -> %zd (%s)\n", written, written == 5 ? "ok" : strerror(errno));
            close(fd);
        }
        dump_file(path);
        closedir(remoteprocs);
        return;
    }
    closedir(remoteprocs);
    say("wifi: modem remoteproc not registered\n");
}



static void wifi_boot_start(void) {
    start_wifi_file_server();
    start_wifi_remote_storage();
    int ready = 0;
    for (int attempt = 0; attempt < 50; attempt++) {
        FILE *f = fopen("/tmp/rmtfs.log", "r");
        if (f) {
            char line[256];
            while (fgets(line, sizeof(line), f))
                if (strstr(line, "RMTFS_SERVICE_READY")) ready = 1;
            fclose(f);
        }
        if (ready) break;
        if (wifi_rmtfs_pid <= 0) break;
        int status;
        if (waitpid(wifi_rmtfs_pid, &status, WNOHANG) == wifi_rmtfs_pid) {
            say("wifi: RMTFS exited before ready, status=0x%x\n", status);
            wifi_rmtfs_pid = -1;
            break;
        }
        usleep(100000);
    }
    if (!ready) {
        say("wifi: automatic start skipped because RMTFS is not ready\n");
        return;
    }
    if (wifi_tftp_pid <= 0) return;
    int status;
    if (waitpid(wifi_tftp_pid, &status, WNOHANG) == wifi_tftp_pid) {
        say("wifi: automatic start skipped because TFTP exited, status=0x%x\n", status);
        wifi_tftp_pid = -1;
        return;
    }
    say("wifi: services ready; starting factory wireless firmware\n");
    start_modem_for_wifi();
}

static void list_partition_names(void) {
    DIR *blocks = opendir("/sys/block");
    if (!blocks) {
        say("partition scan: /sys/block: %s\n", strerror(errno));
        return;
    }
    struct dirent *disk;
    while ((disk = readdir(blocks))) {
        if (disk->d_name[0] == '.') continue;
        char disk_path[384];
        snprintf(disk_path, sizeof(disk_path), "/sys/block/%s", disk->d_name);
        DIR *parts = opendir(disk_path);
        if (!parts) continue;
        struct dirent *part;
        while ((part = readdir(parts))) {
            if (part->d_name[0] == '.') continue;
            char path[512], line[256], devname[96] = "?", partname[128] = "";
            snprintf(path, sizeof(path), "%s/%s/uevent", disk_path, part->d_name);
            FILE *f = fopen(path, "r");
            if (!f) continue;
            while (fgets(line, sizeof(line), f)) {
                if (!strncmp(line, "DEVNAME=", 8)) {
                    snprintf(devname, sizeof(devname), "%s", line + 8);
                    devname[strcspn(devname, "\r\n")] = 0;
                } else if (!strncmp(line, "PARTNAME=", 9)) {
                    snprintf(partname, sizeof(partname), "%s", line + 9);
                    partname[strcspn(partname, "\r\n")] = 0;
                }
            }
            fclose(f);
            if (devname[0] != '?')
                say("partition %s label=%s\n", devname,
                    partname[0] ? partname : "(none)");
        }
        closedir(parts);
    }
    closedir(blocks);
}

static int wifi_scan_budget = 700;
static void scan_wifi_tree(const char *dir, int depth) {
    if (depth < 0 || wifi_scan_budget <= 0) return;
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d)) && wifi_scan_budget > 0) {
        if (de->d_name[0] == '.') continue;
        wifi_scan_budget--;
        char path[768];
        struct stat st;
        int n = snprintf(path, sizeof(path), "%s/%s", dir, de->d_name);
        if (n <= 0 || n >= (int)sizeof(path) || lstat(path, &st)) continue;
        if (S_ISDIR(st.st_mode)) {
            scan_wifi_tree(path, depth - 1);
            continue;
        }
        if (!S_ISREG(st.st_mode)) continue;
        const char *name = de->d_name;
        if (strstr(name, "wlan") || strstr(name, "WLAN") ||
            strstr(name, "wifi") || strstr(name, "bdwlan") ||
            strstr(name, "otp") || strstr(name, "board") ||
            strstr(name, "firmware") || strstr(name, "cal") ||
            strstr(name, "nv"))
            say("wifi-file %s size=%lld\n", path, (long long)st.st_size);
    }
    closedir(d);
}

static void wifi_firmware_probe(void) {
    char dev[128];
    list_partition_names();
    if (find_partition_dev("vendor", dev, sizeof(dev))) {
        say("wifi: vendor partition %s\n", dev);
        mk("/factory-vendor");
        if (mount(dev, "/factory-vendor", "ext4",
                  MS_RDONLY | MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL) == 0) {
            say("wifi: vendor mounted read-only\n");
            wifi_scan_budget = 700;
            scan_wifi_tree("/factory-vendor/firmware", 5);
            scan_wifi_tree("/factory-vendor/firmware_mnt", 5);
            scan_wifi_tree("/factory-vendor/etc/firmware", 5);
            scan_wifi_tree("/factory-vendor/etc/wifi", 4);
            scan_wifi_tree("/factory-vendor/etc", 3);
            say("wifi: vendor scan budget remaining=%d\n", wifi_scan_budget);
        } else {
            say("wifi: vendor read-only mount failed: %s\n", strerror(errno));
        }
    } else {
        say("wifi: vendor partition not found\n");
    }
    if (find_partition_dev("firmware", dev, sizeof(dev))) {
        say("wifi: firmware partition %s\n", dev);
        mk("/factory-firmware");
        if (mount(dev, "/factory-firmware", "vfat",
                  MS_RDONLY | MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL) == 0) {
            say("wifi: firmware partition mounted read-only\n");
            wifi_scan_budget = 400;
            scan_wifi_tree("/factory-firmware", 3);
            say("wifi: firmware scan budget remaining=%d\n", wifi_scan_budget);
        } else {
            say("wifi: firmware read-only mount failed: %s\n", strerror(errno));
        }
    } else {
        say("wifi: firmware partition not found\n");
    }
}

static void bcb_recovery(void) {
    char dev[128] = "";
    if (!find_partition_dev("misc", dev, sizeof(dev))) {
        say("misc partition not found (no UFS?)\n");
        return;
    }
    int fd = open(dev, O_WRONLY);
    if (fd < 0) { say("open %s: %s\n", dev, strerror(errno)); return; }
    char buf[2048];
    memset(buf, 0, sizeof(buf));
    memcpy(buf, "boot-recovery", 13);
    ssize_t w = write(fd, buf, sizeof(buf));
    fsync(fd);
    close(fd);
    if (w != (ssize_t)sizeof(buf)) { say("write BCB failed: %zd %s\n", w, strerror(errno)); return; }
    say("wrote boot-recovery BCB to %s; rebooting to recovery...\n", dev);
    sync();
    reboot(RB_AUTOBOOT);
}

static void ntfs_test(void) {
    int cfd = open("/dev/loop-control", O_RDWR);
    int n = -1;
    if (cfd >= 0) { n = ioctl(cfd, LOOP_CTL_GET_FREE); close(cfd); }
    if (n < 0) n = 0;
    char dev[64];
    snprintf(dev, sizeof(dev), "/dev/loop%d", n);
    int img = open("/ntfs.img", O_RDWR);
    if (img < 0) { say("ntfs: open /ntfs.img: %s\n", strerror(errno)); return; }
    int lf = open(dev, O_RDWR);
    if (lf < 0) { say("ntfs: open %s: %s\n", dev, strerror(errno)); close(img); return; }
    if (ioctl(lf, LOOP_SET_FD, img) < 0) { say("ntfs: LOOP_SET_FD: %s\n", strerror(errno)); close(lf); close(img); return; }
    mk("/mnt");
    int rc = mount(dev, "/mnt", "ntfs3", 0, NULL);
    say("ntfs: mount %s rc=%d (%s)\n", dev, rc, rc ? strerror(errno) : "ok");
    if (rc == 0) {
        dump_file("/mnt/hello.txt");
        umount("/mnt");
    }
    ioctl(lf, LOOP_CLR_FD, 0);
    close(lf);
    close(img);
}

static void dump_all(void) {
    dump_file("/proc/cmdline");
    dump_file("/sys/firmware/devicetree/base/model");
    dump_pstore();
    dump_kmsg();
}

static void setup_usb(void) {
    const char *g = "/sys/kernel/config/usb_gadget/s6dbg";
    char p[512];
    mk("/sys/kernel/config");
    if (mount("configfs", "/sys/kernel/config", "configfs", 0, NULL) != 0 && errno != EBUSY) say("mount configfs: %s\n", strerror(errno));
    mk(g);
    snprintf(p, sizeof(p), "%s/idVendor", g); wf(p, "0x1d6b");
    snprintf(p, sizeof(p), "%s/idProduct", g); wf(p, "0x0104");
    snprintf(p, sizeof(p), "%s/bcdUSB", g); wf(p, "0x0200");
    snprintf(p, sizeof(p), "%s/bcdDevice", g); wf(p, "0x0100");
    snprintf(p, sizeof(p), "%s/strings/0x409", g); mk(p);
    snprintf(p, sizeof(p), "%s/strings/0x409/manufacturer", g); wf(p, "EEBBK");
    snprintf(p, sizeof(p), "%s/strings/0x409/product", g); wf(p, "S6 debug serial");
    snprintf(p, sizeof(p), "%s/strings/0x409/serialnumber", g); wf(p, "acef70da");
    snprintf(p, sizeof(p), "%s/configs/c.1", g); mk(p);
    snprintf(p, sizeof(p), "%s/configs/c.1/strings/0x409", g); mk(p);
    snprintf(p, sizeof(p), "%s/configs/c.1/strings/0x409/configuration", g); wf(p, "acm");
    snprintf(p, sizeof(p), "%s/functions/acm.usb0", g); mk(p);
    snprintf(p, sizeof(p), "%s/configs/c.1/acm.usb0", g);
    if (symlink("/sys/kernel/config/usb_gadget/s6dbg/functions/acm.usb0", p) != 0 && errno != EEXIST) say("symlink acm: %s\n", strerror(errno));
    char udc[128] = "";
    for (int attempt = 0; attempt < 400 && !udc[0]; attempt++) {
        DIR *d = opendir("/sys/class/udc");
        if (d) {
            struct dirent *de;
            while ((de = readdir(d))) { if (de->d_name[0] != '.') { snprintf(udc, sizeof(udc), "%.120s", de->d_name); break; } }
            closedir(d);
        }
        if (!udc[0]) usleep(200000);
    }
    if (!udc[0]) { say("no UDC available after retry\n"); return; }
    say("binding UDC %s\n", udc);
    snprintf(p, sizeof(p), "%s/UDC", g); wf(p, udc);
}

static void pmsg_note(const char *s) {
    int fd = open("/dev/pmsg0", O_WRONLY);
    if (fd >= 0) { wr(fd, s, strlen(s)); close(fd); }
}

int main(void) {
    mk("/dev"); mk("/proc"); mk("/sys"); mk("/tmp");
    mount("devtmpfs", "/dev", "devtmpfs", 0, NULL);
    mount("proc", "/proc", "proc", 0, NULL);
    mount("sysfs", "/sys", "sysfs", 0, NULL);
    if (screen_log_enabled()) {
        screen_tty = open("/dev/tty1", O_WRONLY | O_NOCTTY | O_CLOEXEC | O_NONBLOCK);
        screen_pid = fork();
        if (screen_pid == 0) {
            char *args[] = { "/bin/sh", "/usr/sbin/s6-screenlog", "300", NULL };
            char *env[] = { "PATH=/bin:/usr/bin:/usr/sbin", NULL };
            execve(args[0], args, env);
            _exit(127);
        }
        say("S6 SCREEN LOG ENABLED for 300 seconds (console=tty0)\n");
    } else {
        display_off();
    }
    pmsg_note("S6DBG: init reached (after mounts)\n");
    setup_usb();
    pmsg_note("S6DBG: setup_usb returned\n");
    int waited = 0;
    while ((tty = open("/dev/ttyGS0", O_RDWR | O_NOCTTY)) < 0 && waited < 300) { usleep(100000); waited++; }
    if (tty < 0) { pmsg_note("S6DBG: ttyGS0 not found after wait\n"); for (;;) sleep(3600); }
    pmsg_note("S6DBG: ttyGS0 opened\n");
    struct termios tio;
    if (tcgetattr(tty, &tio) == 0) { cfmakeraw(&tio); tcsetattr(tty, TCSANOW, &tio); }
    say("S6DBG init ready (pid=%d)\n", getpid());
    wifi_boot_start();
    /* Dedicated SSH startup child; serial protocol remains independent. */
    pid_t network_pid = fork();
    if (network_pid == 0) {
        if (setsid() < 0) _exit(126);
        int nullfd = open("/dev/null", O_RDWR);
        if (nullfd < 0) _exit(126);
        for (int fd = 0; fd < 3; fd++)
            if (dup2(nullfd, fd) < 0) _exit(126);
        if (nullfd > 2) close(nullfd);
        if (tty > 2) close(tty);
        char *args[] = { "/bin/sh", "/usr/sbin/s6-network-start", NULL };
        char *env[] = { "PATH=/bin:/sbin:/usr/bin:/usr/sbin", "HOME=/root", NULL };
        execve(args[0], args, env);
        _exit(127);
    }
    if (network_pid < 0) say("network startup fork failed: %s\n", strerror(errno));
    /* Persist diagnostics and previous pstore records in Android Download. */
    pid_t logger_pid = fork();
    if (logger_pid == 0) {
        if (setsid() < 0) _exit(126);
        int nullfd = open("/dev/null", O_RDWR);
        if (nullfd < 0) _exit(126);
        for (int fd = 0; fd < 3; fd++)
            if (dup2(nullfd, fd) < 0) _exit(126);
        if (nullfd > 2) close(nullfd);
        if (tty > 2) close(tty);
        char *args[] = { "/bin/sh", "/usr/sbin/s6-download-logs", NULL };
        char *env[] = { "PATH=/bin:/sbin:/usr/bin:/usr/sbin", NULL };
        execve(args[0], args, env);
        _exit(127);
    }
    if (logger_pid < 0) say("download logger fork failed: %s\n", strerror(errno));
    say("S6_PROTOCOL_READY v2\n");
    char frame[16];
    size_t frame_used = 0;
    int frame_overflow = 0;
    int did_initial = 1; /* Explicit diagnostics only. */
    for (unsigned long i = 0; ; i++) {
        /* One reaper handles tracked services and adopted diagnostics. */
        int child_status;
        pid_t child;
        while ((child = waitpid(-1, &child_status, WNOHANG)) > 0) {
            if (child == network_pid) {
                say("network startup/service exited status=0x%x\n", child_status);
                network_pid = -1;
            } else if (child == screen_pid) {
                screen_pid = -1;
                if (screen_tty >= 0) close(screen_tty);
                screen_tty = -1;
            } else if (child == logger_pid) {
                say("download logger exited status=0x%x; inspect /run/s6-download-logs.log\n", child_status);
                logger_pid = -1;
            }
        }
        /* USB ACM descriptors remain hung up after a cable reconnect.
         * Reopen instead of spinning forever on POLLHUP/POLLERR. */
        if (tty < 0) {
            tty = open("/dev/ttyGS0", O_RDWR | O_NOCTTY);
            if (tty < 0) { usleep(200000); continue; }
            struct termios retry_tio;
            if (tcgetattr(tty, &retry_tio) == 0) {
                cfmakeraw(&retry_tio);
                tcsetattr(tty, TCSANOW, &retry_tio);
            }
        }
        struct pollfd pfd = { .fd = tty, .events = POLLIN };
        int pr = poll(&pfd, 1, 200);
        if ((pr < 0 && errno != EINTR) ||
            (pr > 0 && (pfd.revents & (POLLERR | POLLHUP | POLLNVAL)))) {
            close(tty);
            tty = -1;
            frame_used = 0;
            frame_overflow = 0;
            usleep(200000);
            continue;
        }
        if (pr > 0 && (pfd.revents & POLLIN)) {
            /* Only exact frames can invoke legacy diagnostics. */
            char byte;
            if (read(tty, &byte, 1) != 1) continue;
            if (byte == '\r') continue;
            if (byte != '\n') {
                if (frame_used < sizeof(frame) - 1) frame[frame_used++] = byte;
                else frame_overflow = 1;
                continue;
            }
            frame[frame_used] = 0;
            int valid = !frame_overflow && frame_used == 5 && memcmp(frame, "@S6:", 4) == 0;
            char cmd[1] = { valid ? frame[4] : 0 };
            frame_used = 0;
            frame_overflow = 0;
            if (!valid) { say("S6_PROTOCOL_REJECT\n"); continue; }
            if (cmd[0] == '?') { say("S6_PROTOCOL_READY v2\n"); continue; }
            for (int j = 0; j < 1; j++) {
                if (cmd[j] == 'd') { dump_all(); did_initial = 1; }
                else if (cmd[j] == 'p') dump_pstore();
                else if (cmd[j] == 'k') dump_kmsg();
                else if (cmd[j] == 'I') {
                    dump_file("/sys/bus/i2c/devices/9-0034/status");
                    dump_file("/sys/bus/i2c/devices/9-0036/status");
                }
                else if (cmd[j] == 'h') {
                    dump_file("/proc/uptime");
                    dump_file("/proc/asound/cards");
                    dump_file("/proc/asound/pcm");
                    dump_file("/sys/class/graphics/fb0/virtual_size");
                    dump_file("/sys/kernel/debug/devices_deferred");
                    dump_file("/sys/bus/i2c/devices/9-0034/modalias");
                    dump_file("/sys/bus/i2c/devices/9-0036/modalias");
                }
                else if (cmd[j] == 'b') reboot(RB_AUTOBOOT);
                else if (cmd[j] == 'q') reboot(RB_POWER_OFF);
                else if (cmd[j] == 'x') reboot(RB_SW_SUSPEND);
                else if (cmd[j] == 's') dump_status();
                else if (cmd[j] == 'r') bcb_recovery();
                else if (cmd[j] == 'D') wf("/sys/module/drm/parameters/debug", "0x1ff");
                else if (cmd[j] == 'N') ntfs_test();
                else if (cmd[j] == 'u') wifi_status();
                else if (cmd[j] == 'a') {
                    pid_t shell_pid = fork();
                    if (shell_pid == 0) {
                        if (dup2(tty, 0) < 0 || dup2(tty, 1) < 0 || dup2(tty, 2) < 0) _exit(126);
                        if (tty > 2) close(tty);
                        char *args[] = { "/bin/sh", "-c",
                            "printf 'S6_SHELL_READY_V2\\n'; . /proc/self/fd/0", NULL };
                        char *env[] = { "PATH=/bin:/sbin:/usr/bin:/usr/sbin", "HOME=/", "TERM=dumb", "PS1=S6# ", NULL };
                        execve(args[0], args, env);
                        _exit(127);
                    }
                    if (shell_pid < 0) say("shell: fork failed: %s\n", strerror(errno));
                    else {
                        int shell_status = 0;
                        pid_t done;
                        do { done = waitpid(shell_pid, &shell_status, 0); } while (done < 0 && errno == EINTR);
                        say("shell exited status=0x%x\n", shell_status);
                        tcflush(tty, TCIFLUSH);
                        say("S6_PROTOCOL_READY v2\n");
                    }
                }
                else if (cmd[j] == 'M') {
                    wf("/sys/module/ath10k_core/parameters/debug_mask", "0x00300000");
                    start_modem_for_wifi();
                }
                else if (cmd[j] == 'v') start_wifi_file_server();
                else if (cmd[j] == 'e') start_wifi_remote_storage();
                else if (cmd[j] == 'i') {
                    dump_file("/tmp/rmtfs.log");
                    dump_file("/sys/class/rmtfs/qcom_rmtfs_mem1/phys_addr");
                    dump_file("/sys/class/rmtfs/qcom_rmtfs_mem1/size");
                }
                else if (cmd[j] == 'j') stop_wifi_remote_processor();
                else if (cmd[j] == 'l') wifi_lookup_services();
                else if (cmd[j] == 'o') dump_file("/tmp/tqftpserv.log");
                else if (cmd[j] == 'f') wifi_firmware_probe();
                else if (cmd[j] == '1') wf("/sys/kernel/debug/dri/0/crtc-0/crc/control", "lm");
                else if (cmd[j] == '2') wf("/sys/kernel/debug/dri/0/crtc-0/crc/control", "encoder");
                else if (cmd[j] == '3') dump_file("/sys/kernel/debug/dri/0/crtc-0/crc/data");
                else if (cmd[j] == '0') wf("/sys/kernel/debug/dri/0/crtc-0/crc/control", "none");
                else if (cmd[j] == 'w') fb_fill(0xffffffffu);
                else if (cmd[j] == 'm') wf("/sys/class/backlight/backlight/brightness", "255");
                else if (cmd[j] == 'n') display_off();
                else if (cmd[j] == 'c') display_off_status();
                else if (cmd[j] == 'z') fb_fill(0);
                else if (cmd[j] == 'A') { listdir("/dev/snd"); dump_if_exists("/proc/asound/cards"); dump_if_exists("/proc/asound/pcm"); dump_if_exists("/proc/asound/devices"); dump_if_exists("/proc/asound/timers"); listdir("/sys/class/sound"); listdir("/sys/bus/soundwire/devices"); dump_dir_entries("/sys/bus/soundwire/devices", "status"); }
                else if (cmd[j] == 't') fb_fill(0x0000ff00u);
                else if (cmd[j] == 'g') { listdir("/dev/dri"); int f1=open("/dev/dri/renderD128", O_RDWR); say("open renderD128 -> %d (%s)\n", f1, f1<0?strerror(errno):"ok"); if (f1>=0) close(f1); int f2=open("/dev/dri/card0", O_RDWR); say("open card0 -> %d (%s)\n", f2, f2<0?strerror(errno):"ok"); if (f2>=0) close(f2); }
                else if (cmd[j] == 'G') { /* runtime resume trigger */
                    const char *pc[2] = { "/sys/devices/platform/soc@0/5000000.gpu/power/control", "/sys/devices/platform/5000000.gpu/power/control" };
                    for (int k=0; k<2; k++) { say("write on -> %s\n", pc[k]); wf(pc[k], "on"); }
                    listdir("/sys/devices/platform");
                    listdir("/sys/devices/platform/soc@0");
                }
                else if (cmd[j] == 'C') { /* CRC diagnostic: blocking read of crc/data with source lm */
                    mk("/sys/kernel/debug");
                    mount("debugfs", "/sys/kernel/debug", "debugfs", 0, NULL);
                    wf("/sys/kernel/debug/dri/0/crtc-0/crc/control", "lm");
                    int cfd = open("/sys/kernel/debug/dri/0/crtc-0/crc/data", O_RDONLY);
                    say("crc data open -> %d (%s)\n", cfd, cfd<0?strerror(errno):"ok");
                    if (cfd >= 0) {
                        char cbuf[2048]; int cn = read(cfd, cbuf, sizeof(cbuf)-1);
                        say("crc read -> %d (%s)\n", cn, cn<0?strerror(errno):"ok");
                        if (cn > 0) { cbuf[cn]=0; say("CRC DATA: %s\n", cbuf); }
                        close(cfd);
                    }
                    wf("/sys/kernel/debug/dri/0/crtc-0/crc/control", "none");
                }
                else if (cmd[j] == 'S') { /* run /drmtest */
                    pid_t sp = fork();
                    if (sp == 0) { char *av[] = { "/drmtest", NULL }; char *ev[] = { NULL }; execve("/drmtest", av, ev); _exit(127); }
                    int sst = 0; waitpid(sp, &sst, 0); say("drmtest wait status=0x%x\n", sst);
                }
                else if (cmd[j] == 'V') { /* bigger bw votes for DPU */
                    mk("/sys/kernel/debug");
                    mount("debugfs", "/sys/kernel/debug", "debugfs", 0, NULL);
                    wf("/sys/kernel/debug/dri/0/debug/core_perf/fix_core_ab_vote", "2500000000");
                    wf("/sys/kernel/debug/dri/0/debug/core_perf/fix_core_ib_vote", "2000000");
                    dump_file("/sys/kernel/debug/dri/0/debug/core_perf/fix_core_ab_vote");
                    dump_file("/sys/kernel/debug/dri/0/debug/core_perf/fix_core_ib_vote");
                    dump_file("/sys/kernel/debug/dri/0/encoder-0/status");
                }
                else if (cmd[j] == 'F') { /* force DPU core clk to max via fix_core_clk_rate */
                    mk("/sys/kernel/debug");
                    mount("debugfs", "/sys/kernel/debug", "debugfs", 0, NULL);
                    wf("/sys/kernel/debug/dri/0/debug/core_perf/fix_core_clk_rate", "430000000");
                    wf("/sys/kernel/debug/dri/0/debug/core_perf/fix_core_ab_vote", "1138636800");
                    wf("/sys/kernel/debug/dri/0/debug/core_perf/fix_core_ib_vote", "800000");
                    wf("/sys/kernel/debug/dri/0/debug/core_perf/perf_mode", "2");
                    dump_file("/sys/kernel/debug/dri/0/debug/core_perf/fix_core_clk_rate");
                    dump_file("/sys/kernel/debug/dri/0/debug/core_perf/core_clk_rate");
                    dump_file("/sys/kernel/debug/dri/0/debug/core_perf/perf_mode");
                }
                else if (cmd[j] == 'E') { /* dump soundwire debugfs */
                    mount("debugfs", "/sys/kernel/debug", "debugfs", 0, NULL);
                    listdir("/sys/kernel/debug/soundwire");
                    dump_tree("/sys/kernel/debug/soundwire", 3);
                }
                else if (cmd[j] == 'J') { /* dump pinctrl debugfs */
                    mount("debugfs", "/sys/kernel/debug", "debugfs", 0, NULL);
                    listdir("/sys/kernel/debug/pinctrl");
                    dump_tree("/sys/kernel/debug/pinctrl", 2);
                }
                else if (cmd[j] == 'K') { /* dump dpu core_irq + encoder status */
                    mount("debugfs", "/sys/kernel/debug", "debugfs", 0, NULL);
                    dump_file("/sys/kernel/debug/dri/0/debug/core_irq");
                    dump_file("/sys/kernel/debug/dri/0/encoder-0/status");
                    dump_file("/sys/kernel/debug/dri/0/encoder-1/status");
                    dump_file("/sys/kernel/debug/dri/0/crtc-0/status");
                }
                else if (cmd[j] == 'L') { /* dump dri/0/kms (dpu devcoredump incl dsi regs) */
                    mount("debugfs", "/sys/kernel/debug", "debugfs", 0, NULL);
                    dump_file("/sys/kernel/debug/dri/0/kms");
                }
                else if (cmd[j] == 'Z') { /* retry deferred probes: bind lpi-pinctrl then va_macro */
                    say("Z: bind lpi-pinctrl\n");
                    wf("/sys/bus/platform/drivers/qcom-sm7150-lpass-lpi-pinctrl/bind", "62b52000.pinctrl");
                    say("Z: bind va_macro\n");
                    wf("/sys/bus/platform/drivers/va_macro/bind", "62f20000.codec");
                    say("Z done\n");
                }
                else if (cmd[j] == 'B') { /* dump gpio state */ dump_file("/sys/kernel/debug/gpio"); }
                else if (cmd[j] == 'U') { /* enable soundwire dyndbg + unbind/rebind swr0 */
                    FILE *df = fopen("/sys/kernel/debug/dynamic_debug/control", "w");
                    if (df) { fputs("file drivers/soundwire/* +p\n", df); fclose(df); say("dyndbg set\n"); } else say("dyndbg open fail\n");
                    int u1 = open("/sys/bus/platform/drivers/qcom-soundwire/unbind", O_WRONLY);
                    if (u1 >= 0) { write(u1, "62f10000.soundwire", 18); close(u1); say("unbound\n"); } else say("unbind open fail\n");
                    usleep(200000);
                    int u2 = open("/sys/bus/platform/drivers/qcom-soundwire/bind", O_WRONLY);
                    if (u2 >= 0) { write(u2, "62f10000.soundwire", 18); close(u2); say("rebound\n"); } else say("bind open fail\n");
                    usleep(500000);
                }
                else if (cmd[j] == 'T') { /* grep clk_summary for wsa/mclk */
                    mount("debugfs", "/sys/kernel/debug", "debugfs", 0, NULL);
                    FILE *cf = fopen("/sys/kernel/debug/clk/clk_summary", "r");
                    if (cf) {
                        char cl[512];
                        while (fgets(cl, sizeof cl, cf)) {
                            if (strstr(cl, "wsa") || strstr(cl, "mclk") || strstr(cl, "pclk") || strstr(cl, "byte_clk") || strstr(cl, "dsi")) say("%s", cl);
                        }
                        fclose(cf);
                    }
                    FILE *ifp = fopen("/proc/interrupts", "r");
                    if (ifp) {
                        char il[512];
                        while (fgets(il, sizeof il, ifp)) { if (strstr(il, "soundwire") || strstr(il, "swr")) say("IRQ %s", il); }
                        fclose(ifp);
                    }
                    say("interrupts soundwire done\n");
                    say("T done\n");
                }
                else if (cmd[j] == 'W') { /* dump full widget files matching CODEC_DMA_RX_0 */
                    mount("debugfs", "/sys/kernel/debug", "debugfs", 0, NULL);
                    const char *base = "/sys/kernel/debug/asoc/EEBBK S6";
                    DIR *dc = opendir(base);
                    if (dc) {
                        struct dirent *de;
                        while ((de = readdir(dc))) {
                            if (de->d_name[0] == '.') continue;
                            if (strcmp(de->d_name, "dapm") == 0) continue;
                            char dp[512]; snprintf(dp, sizeof dp, "%s/%s/dapm", base, de->d_name);
                            DIR *dw = opendir(dp);
                            if (!dw) continue;
                            struct dirent *we;
                            while ((we = readdir(dw))) {
                                if (we->d_name[0] == '.') continue;
                                if (!strstr(we->d_name, "CODEC_DMA_RX_0")) continue;
                                char wp[600]; snprintf(wp, sizeof wp, "%s/%s", dp, we->d_name);
                                say("WIDGET %s [%s]\n", de->d_name, we->d_name);
                                dump_file(wp);
                            }
                            closedir(dw);
                        }
                        closedir(dc);
                    }
                    say("W done\n");
                }
                else if (cmd[j] == 'Y') { /* list ON dapm widgets (component dapm) */
                    mount("debugfs", "/sys/kernel/debug", "debugfs", 0, NULL);
                    const char *base = "/sys/kernel/debug/asoc/EEBBK S6";
                    int n_on = 0, n_tot = 0, nc = 0;
                    DIR *dc = opendir(base);
                    if (dc) {
                        struct dirent *de;
                        while ((de = readdir(dc))) {
                            if (de->d_name[0] == '.') continue;
                            if (strcmp(de->d_name, "dapm") == 0) continue;
                            char dp[512]; snprintf(dp, sizeof dp, "%s/%s/dapm", base, de->d_name);
                            DIR *dw = opendir(dp);
                            if (!dw) continue;
                            nc++; int cn=0; char samp[200]="";
                            struct dirent *we;
                            while ((we = readdir(dw))) {
                                if (we->d_name[0] == '.') continue;
                                char wp[600]; snprintf(wp, sizeof wp, "%s/%s", dp, we->d_name);
                                FILE *f = fopen(wp, "r");
                                if (!f) continue;
                                char line[256]; n_tot++; cn++;
                                if (fgets(line, sizeof line, f)) { if (cn==1) { strncpy(samp,line,180); samp[180]=0; } if (strstr(line, ": On")) { n_on++; say("ON %s/%s\n", de->d_name, we->d_name); } }
                                fclose(f);
                            }
                            closedir(dw); say("COMP %s sample=[%s]\n", de->d_name, samp);
                        }
                        closedir(dc);
                    }
                    say("compdapm comps=%d total=%d on=%d\n", nc, n_tot, n_on);
                }
                else if (cmd[j] == 'X') { /* dump asoc debugfs */
                    mount("debugfs", "/sys/kernel/debug", "debugfs", 0, NULL);
                    listdir("/sys/kernel/debug/asoc");
                    dump_tree("/sys/kernel/debug/asoc", 2);
                }
                else if (cmd[j] == 'Q') { /* run /pcmtest in background (no wait) */
                    pid_t qp = fork();
                    if (qp == 0) { int t = open("/dev/ttyGS0", O_WRONLY); if (t >= 0) { dup2(t,1); dup2(t,2); } char *av[] = { "/pcmtest", NULL }; char *ev[] = { NULL }; execve("/pcmtest", av, ev); _exit(127); }
                    say("pcmtest bg pid=%d\n", (int)qp);
                }
                else if (cmd[j] == 'P') { /* run /pcmtest */
                    pid_t pp = fork();
                    if (pp == 0) { int t = open("/dev/ttyGS0", O_WRONLY); if (t >= 0) { dup2(t,1); dup2(t,2); } char *av[] = { "/pcmtest", NULL }; char *ev[] = { NULL }; execve("/pcmtest", av, ev); _exit(127); }
                    int pst = 0; waitpid(pp, &pst, 0); say("pcmtest wait status=0x%x\n", pst);
                }
                else if (cmd[j] == 'H') { /* run /gpusubmit */
                    pid_t hp = fork();
                    if (hp == 0) { char *av[] = { "/gpusubmit", NULL }; char *ev[] = { NULL }; execve("/gpusubmit", av, ev); _exit(127); }
                    int hst = 0; waitpid(hp, &hst, 0); say("gpusubmit wait status=0x%x\n", hst);
                }
                else if (cmd[j] == 'R') { /* gpu runtime status read */
                    dump_file("/sys/devices/platform/soc@0/5000000.gpu/power/runtime_status");
                    dump_file("/sys/devices/platform/soc@0/5000000.gpu/power/control");
                    dump_file("/sys/devices/platform/soc@0/5000000.gpu/power/autosuspend_delay_ms");
                    dump_file("/sys/devices/platform/soc@0/506a000.gmu/power/runtime_status");
                    dump_file("/sys/kernel/debug/dri/0/name");
                    dump_file("/sys/kernel/debug/dri/0/clients");
                }
            }
        }
        if (!did_initial && i == 15) { dump_all(); did_initial = 1; }
    }
    for (;;) sleep(3600);
    return 0;
}

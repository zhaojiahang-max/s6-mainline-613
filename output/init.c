#include <stdio.h>
#include <unistd.h>
#include <sys/mount.h>
int main(void) {
    printf("\n\n[H130-INITRAMFS] minimal init alive! kernel booted OK.\n");
    fflush(stdout);
    mount("sysfs", "/sys", "sysfs", 0, NULL);
    mount("proc", "/proc", "proc", 0, NULL);
    printf("[H130-INITRAMFS] mounted sysfs/proc, sleeping forever.\n");
    fflush(stdout);
    for (;;) sleep(3600);
    return 0;
}

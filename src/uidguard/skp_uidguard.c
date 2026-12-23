// skp_uidguard — keep the kernel time_in_state BPF maps clean.
//
// Background: SKRoot's su cred dance occasionally leaves a task whose
// cred->uid reads back as a random 32-bit value for a few ms.  The BPF
// programs attached to sched_switch call bpf_get_current_uid_gid() and
// store that garbage as a key in uid_time_in_state_map / uid_last_update_map /
// uid_concurrent_times_map.  BatteryStats (KernelCpuUidFreqTimeReader) then
// creates a batterystats uid entry for that value, which makes
// AppBatteryTracker.checkBatteryUsageStats() call
// getPackagesForUid(garbage) -> IllegalArgumentException("Invalid userId …")
// inside system_server.
//
// This daemon polls the three pinned maps and deletes keys whose uid is not a
// sane uid (< 1000000), so the garbage never survives long enough to be read.
//
// Build: see build_uidguard.sh (aarch64-linux-android24, PIE).
#define _GNU_SOURCE
#include <stdio.h>
#include <stdint.h>
#include <stdarg.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <time.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <linux/bpf.h>

#define MAX_BAD 512
#define KEY_MAX 16
#define MAX_UID 1000000u   /* 0..999999 : kernel + 10 users worth of app uids */

static const char *kMaps[] = {
    "/sys/fs/bpf/cputimeinstate/map_timeInState_uid_time_in_state_map",
    "/sys/fs/bpf/cputimeinstate/map_timeInState_uid_concurrent_times_map",
    "/sys/fs/bpf/cputimeinstate/map_timeInState_uid_last_update_map",
};
#define NMAPS (sizeof(kMaps) / sizeof(kMaps[0]))

static int g_fd[NMAPS];
static uint32_t g_ksize[NMAPS];
static int g_logfd = -1;

static int bpf_call(enum bpf_cmd cmd, union bpf_attr *attr)
{
    return (int)syscall(__NR_bpf, cmd, attr, sizeof(*attr));
}

static void logline(const char *fmt, ...)
{
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (g_logfd < 0) return;
    if (n > 0) (void)write(g_logfd, buf, (size_t)n);
}

static void log_rotate(void)
{
    struct stat st;
    if (g_logfd >= 0 && fstat(g_logfd, &st) == 0 && st.st_size > 262144) {
        close(g_logfd);
        g_logfd = open("/data/local/tmp/skp_uidguard.log",
                       O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    }
}

static int open_map(int i)
{
    union bpf_attr attr;
    memset(&attr, 0, sizeof(attr));
    attr.pathname = (uint64_t)(uintptr_t)kMaps[i];
    int fd = bpf_call(BPF_OBJ_GET, &attr);
    if (fd < 0) return -1;

    struct bpf_map_info info;
    memset(&info, 0, sizeof(info));
    union bpf_attr a2;
    memset(&a2, 0, sizeof(a2));
    a2.info.bpf_fd = fd;
    a2.info.info_len = sizeof(info);
    a2.info.info = (uint64_t)(uintptr_t)&info;
    if (bpf_call(BPF_OBJ_GET_INFO_BY_FD, &a2) < 0) {
        close(fd);
        return -1;
    }
    if (info.key_size == 0 || info.key_size > KEY_MAX) {
        close(fd);
        return -1;
    }
    g_fd[i] = fd;
    g_ksize[i] = info.key_size;
    return 0;
}

/* returns number of deleted keys */
static int sweep_map(int i)
{
    if (g_fd[i] < 0) {
        if (open_map(i) < 0) return 0;
        logline("[uidguard] opened %s key_size=%u\n", kMaps[i], g_ksize[i]);
    }
    uint32_t ks = g_ksize[i];
    uint8_t key[KEY_MAX], next[KEY_MAX];
    uint8_t bad[MAX_BAD][KEY_MAX];
    uint32_t baduid[MAX_BAD];
    int nbad = 0;
    int have = 0;

    for (;;) {
        union bpf_attr attr;
        memset(&attr, 0, sizeof(attr));
        attr.map_fd = g_fd[i];
        attr.key = have ? (uint64_t)(uintptr_t)key : 0;
        attr.next_key = (uint64_t)(uintptr_t)next;
        if (bpf_call(BPF_MAP_GET_NEXT_KEY, &attr) < 0) {
            if (errno == ENOENT) break;          /* end of map (or stale key) */
            if (errno == EINTR) continue;
            break;
        }
        memcpy(key, next, ks);
        have = 1;
        uint32_t uid;
        memcpy(&uid, next, sizeof(uid));
        if (uid >= MAX_UID) {
            if (nbad < MAX_BAD) {
                memcpy(bad[nbad], next, ks);
                baduid[nbad] = uid;
                nbad++;
            }
        }
    }

    int del = 0;
    for (int k = 0; k < nbad; k++) {
        union bpf_attr attr;
        memset(&attr, 0, sizeof(attr));
        attr.map_fd = g_fd[i];
        attr.key = (uint64_t)(uintptr_t)bad[k];
        if (bpf_call(BPF_MAP_DELETE_ELEM, &attr) == 0) {
            del++;
            logline("[uidguard] deleted map=%d uid=%u (0x%08x)\n", i, baduid[k], baduid[k]);
        }
    }
    return del;
}

int main(void)
{
    g_logfd = open("/data/local/tmp/skp_uidguard.log",
                   O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
    for (unsigned i = 0; i < NMAPS; i++) g_fd[i] = -1;

    int once = (getenv("UIDGUARD_ONCE") != NULL);
    logline("[uidguard] start pid=%d\n", (int)getpid());

    for (;;) {
        for (unsigned i = 0; i < NMAPS; i++) (void)sweep_map((int)i);
        log_rotate();
        if (once) break;
        usleep(100 * 1000);
    }
    return 0;
}

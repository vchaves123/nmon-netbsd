/*
 * nbsd_compat.h -- NetBSD compatibility layer for nmon (lmon.c)
 *
 * nmon for Linux reads its statistics from Linux /proc text files.
 * NetBSD has no such files, so this header intercepts fopen() on those
 * well-known paths and synthesises the same text from sysctl(3),
 * getifaddrs(3) and friends.  The original parsers in lmon.c are then
 * left untouched.  Process data (top) is handled separately via
 * KERN_PROC2 in lmon.c.
 *
 * Copyright (C) 2026 vchaves123 (NetBSD port; not endorsed by the original author)
 * Based on nmon by Nigel Griffiths, (C) Copyright 2009 Nigel Griffiths.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.  See the LICENSE file.
 */
#ifndef NBSD_COMPAT_H
#define NBSD_COMPAT_H

#ifdef __NetBSD__

#include <sys/param.h>
#include <sys/types.h>
#include <sys/time.h>
#include <sys/sysctl.h>
#include <sys/sched.h>
#include <sys/iostat.h>
#include <sys/mount.h>
#include <sys/statvfs.h>
#include <sys/socket.h>
#include <net/if.h>
#include <net/if_dl.h>
#include <ifaddrs.h>
#include <uvm/uvm_extern.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <sys/utsname.h>

/* ---- helpers ---------------------------------------------------- */

static int nb_ncpu(void)
{
    int mib[2] = { CTL_HW, HW_NCPU };
    int n = 1;
    size_t len = sizeof(n);
    if (sysctl(mib, 2, &n, &len, NULL, 0) == -1 || n < 1)
	n = 1;
    return n;
}

static int nb_stathz(void)
{
    struct clockinfo ci;
    size_t len = sizeof(ci);
    int mib[2] = { CTL_KERN, KERN_CLOCKRATE };
    if (sysctl(mib, 2, &ci, &len, NULL, 0) == -1 || ci.stathz <= 0)
	return 100;
    return ci.stathz;
}

static time_t nb_boottime(void)
{
    struct timeval tv;
    size_t len = sizeof(tv);
    int mib[2] = { CTL_KERN, KERN_BOOTTIME };
    if (sysctl(mib, 2, &tv, &len, NULL, 0) == -1)
	return time(NULL);
    return tv.tv_sec;
}

static int nb_uvmexp(struct uvmexp_sysctl *u)
{
    int mib[2] = { CTL_VM, VM_UVMEXP2 };
    size_t len = sizeof(*u);
    memset(u, 0, sizeof(*u));
    return sysctl(mib, 2, u, &len, NULL, 0);
}

/* all processes; caller frees.  returns NULL on failure */
static struct kinfo_proc2 *nb_fetch_procs(int *count)
{
    int mib[6];
    size_t size = 0;
    struct kinfo_proc2 *kp = NULL;
    int tries;

    *count = 0;
    mib[0] = CTL_KERN;
    mib[1] = KERN_PROC2;
    mib[2] = KERN_PROC_ALL;
    mib[3] = 0;
    mib[4] = sizeof(struct kinfo_proc2);
    for (tries = 0; tries < 5; tries++) {
	mib[5] = 0;
	if (sysctl(mib, 6, NULL, &size, NULL, 0) == -1)
	    return NULL;
	size += size / 8 + 8 * sizeof(struct kinfo_proc2);
	kp = malloc(size);
	if (kp == NULL)
	    return NULL;
	mib[5] = (int) (size / sizeof(struct kinfo_proc2));
	if (sysctl(mib, 6, kp, &size, NULL, 0) == 0) {
	    *count = (int) (size / sizeof(struct kinfo_proc2));
	    return kp;
	}
	free(kp);
	kp = NULL;
	if (errno != ENOMEM)
	    return NULL;
    }
    return NULL;
}

/* number of LWPs that are runnable or on a CPU (LSRUN=2, LSONPROC=7),
 * and number of sleepers waiting (LSSLEEP=3 is NOT counted as blocked) */
static int nb_count_running(void)
{
    int mib[5];
    size_t size = 0;
    struct kinfo_lwp *kl;
    int n, i, running = 0;

    mib[0] = CTL_KERN;
    mib[1] = KERN_LWP;
    mib[2] = -1;		/* all processes */
    mib[3] = sizeof(struct kinfo_lwp);
    mib[4] = 0;
    if (sysctl(mib, 5, NULL, &size, NULL, 0) == -1 || size == 0)
	return 0;
    size += size / 4 + 16 * sizeof(struct kinfo_lwp);
    kl = malloc(size);
    if (kl == NULL)
	return 0;
    mib[4] = (int) (size / sizeof(struct kinfo_lwp));
    if (sysctl(mib, 5, kl, &size, NULL, 0) == -1) {
	free(kl);
	return 0;
    }
    n = (int) (size / sizeof(struct kinfo_lwp));
    for (i = 0; i < n; i++)
	if (kl[i].l_stat == 2 || kl[i].l_stat == 7)
	    running++;
    free(kl);
    return running;
}

/* Full command line of a process (args joined by spaces).  Falls back to
 * "[comm]" for kernel threads / unreadable processes.  Returns out. */
static char *nb_proc_args(int pid, const char *comm, char *out, size_t outlen)
{
    int mib[4];
    size_t size = 0, i;
    char *buf;

    mib[0] = CTL_KERN;
    mib[1] = KERN_PROC_ARGS;
    mib[2] = pid;
    mib[3] = KERN_PROC_ARGV;
    out[0] = 0;
    if (sysctl(mib, 4, NULL, &size, NULL, 0) == 0 && size > 0 &&
	(buf = malloc(size + 1)) != NULL) {
	if (sysctl(mib, 4, buf, &size, NULL, 0) == 0 && size > 0) {
	    for (i = 0; i + 1 < size; i++)
		if (buf[i] == 0)
		    buf[i] = ' ';
	    buf[size] = 0;
	    snprintf(out, outlen, "%s", buf);
	}
	free(buf);
    }
    if (out[0] == 0)
	snprintf(out, outlen, "[%s]", comm ? comm : "?");
    return out;
}

/* ---- /proc/stat -------------------------------------------------- */

static FILE *nb_gen_stat(void)
{
    FILE *f = tmpfile();
    int ncpu = nb_ncpu();
    int hz = nb_stathz();
    uint64_t tot[CPUSTATES];
    uint64_t *per;
    size_t len;
    int i, c;
    struct uvmexp_sysctl u;
    struct kinfo_proc2 *kp;
    int np = 0, running = 0;

#define SC(v) ((unsigned long long)((v) * 100ULL / (uint64_t)hz))
    if (f == NULL)
	return NULL;
    memset(tot, 0, sizeof(tot));
    len = sizeof(tot);
    sysctlbyname("kern.cp_time", tot, &len, NULL, 0);

    /* user nice system idle iowait irq softirq steal guest guest_nice */
    fprintf(f, "cpu  %llu %llu %llu %llu 0 %llu 0 0 0 0\n",
	    SC(tot[CP_USER]), SC(tot[CP_NICE]), SC(tot[CP_SYS]),
	    SC(tot[CP_IDLE]), SC(tot[CP_INTR]));

    per = calloc((size_t) ncpu * CPUSTATES, sizeof(uint64_t));
    if (per) {
	len = (size_t) ncpu * CPUSTATES * sizeof(uint64_t);
	if (sysctlbyname("kern.cp_times", per, &len, NULL, 0) == -1)
	    memset(per, 0, (size_t) ncpu * CPUSTATES * sizeof(uint64_t));
	for (i = 0; i < ncpu; i++) {
	    uint64_t *s = &per[i * CPUSTATES];
	    fprintf(f, "cpu%d %llu %llu %llu %llu 0 %llu 0 0 0 0\n", i,
		    SC(s[CP_USER]), SC(s[CP_NICE]), SC(s[CP_SYS]),
		    SC(s[CP_IDLE]), SC(s[CP_INTR]));
	}
	free(per);
    } else {
	for (i = 0; i < ncpu; i++)
	    fprintf(f, "cpu%d 0 0 0 0 0 0 0 0 0 0\n", i);
    }

    nb_uvmexp(&u);
    (void) kp; (void) np; (void) c;
    running = nb_count_running();
    fprintf(f, "intr %lld\n", (long long) u.intrs);
    fprintf(f, "ctxt %lld\n", (long long) u.swtch);
    fprintf(f, "btime %lld\n", (long long) nb_boottime());
    fprintf(f, "processes %lld\n", (long long) u.forks);
    fprintf(f, "procs_running %d\n", running);
    fprintf(f, "procs_blocked 0\n");
#undef SC
    rewind(f);
    return f;
}

/* ---- /proc/uptime /proc/loadavg ---------------------------------- */

static FILE *nb_gen_uptime(void)
{
    FILE *f = tmpfile();
    uint64_t tot[CPUSTATES];
    size_t len = sizeof(tot);
    double up = (double) (time(NULL) - nb_boottime());
    double idle;

    if (f == NULL)
	return NULL;
    memset(tot, 0, sizeof(tot));
    sysctlbyname("kern.cp_time", tot, &len, NULL, 0);
    idle = (double) tot[CP_IDLE] / (double) nb_stathz();
    fprintf(f, "%.2f %.2f\n", up, idle);
    rewind(f);
    return f;
}

static FILE *nb_gen_loadavg(void)
{
    FILE *f = tmpfile();
    double la[3] = { 0, 0, 0 };
    int np = 0, c, running = 0;
    struct kinfo_proc2 *kp;

    if (f == NULL)
	return NULL;
    if (getloadavg(la, 3) == -1)
	la[0] = la[1] = la[2] = 0;
    kp = nb_fetch_procs(&np);
    if (kp)
	free(kp);
    (void) c;
    running = nb_count_running();
    fprintf(f, "%.2f %.2f %.2f %d/%d %d\n", la[0], la[1], la[2], running, np,
	    (int) getpid());
    rewind(f);
    return f;
}

/* ---- /proc/meminfo and /proc/vmstat ------------------------------ */

static FILE *nb_gen_meminfo(void)
{
    FILE *f = tmpfile();
    struct uvmexp_sysctl u;
    long long ps, kb;

    if (f == NULL)
	return NULL;
    if (nb_uvmexp(&u) == -1) {
	fclose(f);
	return NULL;
    }
    ps = u.pagesize;
    kb = ps / 1024;
#define KB(x) ((long long)(x) * kb)
    fprintf(f, "MemTotal:       %lld kB\n", KB(u.npages));
    fprintf(f, "MemFree:        %lld kB\n", KB(u.free));
    fprintf(f, "Buffers:        0 kB\n");
    fprintf(f, "Cached:         %lld kB\n", KB(u.filepages + u.execpages));
    fprintf(f, "SwapCached:     0 kB\n");
    fprintf(f, "Active:         %lld kB\n", KB(u.active));
    fprintf(f, "Inactive:       %lld kB\n", KB(u.inactive));
    fprintf(f, "SwapTotal:      %lld kB\n", KB(u.swpages));
    fprintf(f, "SwapFree:       %lld kB\n", KB(u.swpages - u.swpginuse));
    fprintf(f, "Dirty:          %lld kB\n", KB(u.filedirty));
    fprintf(f, "Writeback:      %lld kB\n", KB(u.paging));
    fprintf(f, "Mapped:         %lld kB\n", KB(u.execpages));
    fprintf(f, "Slab:           %lld kB\n", KB(u.poolpages));
    fprintf(f, "Shmem:          %lld kB\n", KB(u.anonpages));
    fprintf(f, "Committed_AS:   %lld kB\n", KB(u.wired));
    fprintf(f, "PageTables:     0 kB\n");
    fprintf(f, "HugePages_Total:   0\n");
    fprintf(f, "HugePages_Free:    0\n");
    fprintf(f, "Hugepagesize:   %lld kB\n", (long long) (ps / 1024) * 512);
#undef KB
    rewind(f);
    return f;
}

static FILE *nb_gen_vmstat(void)
{
    FILE *f = tmpfile();
    struct uvmexp_sysctl u;
    long long ps;

    if (f == NULL)
	return NULL;
    if (nb_uvmexp(&u) == -1) {
	fclose(f);
	return NULL;
    }
    ps = u.pagesize;
    fprintf(f, "nr_dirty %lld\n", (long long) u.filedirty);
    fprintf(f, "nr_writeback %lld\n", (long long) u.paging);
    fprintf(f, "nr_mapped %lld\n", (long long) u.execpages);
    fprintf(f, "nr_slab %lld\n", (long long) u.poolpages);
    fprintf(f, "pgpgin %lld\n", (long long) u.pageins * ps / 1024);
    fprintf(f, "pgpgout %lld\n", (long long) u.pdpageouts * ps / 1024);
    fprintf(f, "pswpin %lld\n", (long long) u.pgswapin);
    fprintf(f, "pswpout %lld\n", (long long) u.pgswapout);
    fprintf(f, "pgfree %lld\n", (long long) u.pdfreed);
    fprintf(f, "pgactivate %lld\n", (long long) u.pdreact);
    fprintf(f, "pgdeactivate %lld\n", (long long) u.pddeact);
    fprintf(f, "pgfault %lld\n", (long long) u.faults);
    fprintf(f, "pgmajfault %lld\n", (long long) u.pageins);
    fprintf(f, "pgscan_kswapd_normal %lld\n", (long long) u.pdscans);
    fprintf(f, "pgsteal_normal %lld\n", (long long) u.pdfreed);
    fprintf(f, "pageoutrun %lld\n", (long long) u.pdwoke);
    rewind(f);
    return f;
}

/* ---- /proc/cpuinfo and /proc/version ----------------------------- */

/*
 * CPU topology.  NetBSD has no sysctl for it, but the kernel prints
 * "cpuN: node X, package P, core C, smt S" at boot, and rc saves that in
 * /var/run/dmesg.boot.  Parse that (falling back to dmesg(8)); if nothing
 * is found, assume one chip with every CPU as a core and no SMT.
 */
#define NB_TOPO_MAX 256
static int nb_tp[NB_TOPO_MAX], nb_tc[NB_TOPO_MAX];
static int nb_topo_state = 0;	/* 0 = not read yet, 1 = found, -1 = none */

static void nb_topo_scan(FILE *fp)
{
    char line[512], *q;
    int c, p, k, s;

    while (fgets(line, sizeof(line), fp) != NULL) {
	for (q = line; (q = strstr(q, "cpu")) != NULL; q += 3) {
	    if (sscanf(q, "cpu%d: node %*d, package %d, core %d, smt %d",
		       &c, &p, &k, &s) == 4) {
		if (c >= 0 && c < NB_TOPO_MAX) {
		    nb_tp[c] = p;
		    nb_tc[c] = k;
		    nb_topo_state = 1;
		}
		break;
	    }
	}
    }
}

static void nb_topology_for(int cpu, int ncpu, int *pkg, int *sib, int *cor)
{
    int j, k, seen;

    if (nb_topo_state == 0) {
	FILE *fp = fopen("/var/run/dmesg.boot", "r");

	if (fp != NULL) {
	    nb_topo_scan(fp);
	    fclose(fp);
	}
	if (nb_topo_state == 0) {
	    fp = popen("/sbin/dmesg 2>/dev/null", "r");
	    if (fp != NULL) {
		nb_topo_scan(fp);
		pclose(fp);
	    }
	}
	if (nb_topo_state == 0)
	    nb_topo_state = -1;
    }
    if (nb_topo_state < 0 || cpu >= NB_TOPO_MAX) {
	*pkg = 0;
	*sib = ncpu;
	*cor = ncpu;
	return;
    }
    *pkg = nb_tp[cpu];
    *sib = 0;
    *cor = 0;
    for (j = 0; j < ncpu && j < NB_TOPO_MAX; j++) {
	if (nb_tp[j] != nb_tp[cpu])
	    continue;
	(*sib)++;
	seen = 0;
	for (k = 0; k < j; k++)
	    if (nb_tp[k] == nb_tp[cpu] && nb_tc[k] == nb_tc[j])
		seen = 1;
	if (!seen)
	    (*cor)++;
    }
    if (*sib < 1)
	*sib = 1;
    if (*cor < 1)
	*cor = 1;
}

static FILE *nb_gen_cpuinfo(void)
{
    FILE *f = tmpfile();
    char vendor[64] = "unknown";
    char brand[128] = "unknown";
    uint64_t tsc = 0;
    size_t len;
    int i, ncpu = nb_ncpu();
    int pkg, sib, cor;

    if (f == NULL)
	return NULL;
    len = sizeof(vendor);
    if (sysctlbyname("machdep.dmi.processor-vendor", vendor, &len, NULL, 0) == -1) {
	len = sizeof(vendor);
	if (sysctlbyname("machdep.cpu_vendor", vendor, &len, NULL, 0) == -1)
	    snprintf(vendor, sizeof(vendor), "unknown");
    }
    len = sizeof(brand);
    if (sysctlbyname("machdep.cpu_brand", brand, &len, NULL, 0) == -1) {
	len = sizeof(brand);
	if (sysctlbyname("hw.model", brand, &len, NULL, 0) == -1)
	    snprintf(brand, sizeof(brand), "unknown");
    }
    len = sizeof(tsc);
    if (sysctlbyname("machdep.tsc_freq", &tsc, &len, NULL, 0) == -1)
	tsc = 0;
    for (i = 0; i < ncpu; i++) {
	fprintf(f, "processor\t: %d\n", i);
	fprintf(f, "vendor_id\t: %s\n", vendor);
	fprintf(f, "model name\t: %s\n", brand);
	fprintf(f, "cpu MHz\t\t: %.3f\n", (double) tsc / 1.0e6);
	fprintf(f, "bogomips\t: %.2f\n", (double) tsc / 1.0e6 * 2.0);
	nb_topology_for(i, ncpu, &pkg, &sib, &cor);
	fprintf(f, "physical id\t: %d\n", pkg);
	fprintf(f, "siblings\t: %d\n", sib);
	fprintf(f, "cpu cores\t: %d\n", cor);
	fprintf(f, "\n");
    }
    rewind(f);
    return f;
}

static FILE *nb_gen_version(void)
{
    FILE *f = tmpfile();
    struct utsname u;

    if (f == NULL)
	return NULL;
    uname(&u);
    fprintf(f, "%s version %s %s (%s)\n%s\n", u.sysname, u.release, u.machine,
	    u.nodename, u.version);
    rewind(f);
    return f;
}

/* ---- /proc/diskstats --------------------------------------------- */

static FILE *nb_gen_diskstats(void)
{
    FILE *f = tmpfile();
    int mib[3];
    size_t size = 0;
    struct io_sysctl *io;
    int n, i, major = 1;

    if (f == NULL)
	return NULL;
    mib[0] = CTL_HW;
    mib[1] = HW_IOSTATS;
    mib[2] = sizeof(struct io_sysctl);
    if (sysctl(mib, 3, NULL, &size, NULL, 0) == -1 || size == 0) {
	rewind(f);
	return f;
    }
    size += 4 * sizeof(struct io_sysctl);
    io = malloc(size);
    if (io == NULL) {
	rewind(f);
	return f;
    }
    if (sysctl(mib, 3, io, &size, NULL, 0) == -1) {
	free(io);
	rewind(f);
	return f;
    }
    n = (int) (size / sizeof(struct io_sysctl));
    for (i = 0; i < n; i++) {
	unsigned long long ms;
	if (io[i].type != IOSTAT_DISK)
	    continue;
	ms = (unsigned long long) io[i].time_sec * 1000ULL +
	    io[i].time_usec / 1000;
	if (strncmp(io[i].name, "dk", 2) == 0) {
	    /* wedges behave like Linux partitions: 4 counters only */
	    fprintf(f, "%4d %4d %s %llu %llu %llu %llu\n", major, i,
		    io[i].name, (unsigned long long) io[i].rxfer,
		    (unsigned long long) io[i].rbytes / 512,
		    (unsigned long long) io[i].wxfer,
		    (unsigned long long) io[i].wbytes / 512);
	} else {
	    fprintf(f, "%4d %4d %s %llu 0 %llu 0 %llu 0 %llu 0 %d %llu %llu\n",
		    major, i, io[i].name, (unsigned long long) io[i].rxfer,
		    (unsigned long long) io[i].rbytes / 512,
		    (unsigned long long) io[i].wxfer,
		    (unsigned long long) io[i].wbytes / 512,
		    (int) io[i].busy, ms, ms);
	}
    }
    free(io);
    rewind(f);
    return f;
}

/* ---- /proc/net/dev ----------------------------------------------- */

static FILE *nb_gen_netdev(void)
{
    FILE *f = tmpfile();
    struct ifaddrs *ifap, *ifa;

    if (f == NULL)
	return NULL;
    fprintf(f, "Inter-|   Receive                                                |  Transmit\n");
    fprintf(f, " face |bytes    packets errs drop fifo frame compressed multicast|bytes    packets errs drop fifo colls carrier compressed\n");
    if (getifaddrs(&ifap) == 0) {
	for (ifa = ifap; ifa != NULL; ifa = ifa->ifa_next) {
	    struct if_data *d;
	    if (ifa->ifa_addr == NULL || ifa->ifa_addr->sa_family != AF_LINK ||
		ifa->ifa_data == NULL)
		continue;
	    d = (struct if_data *) ifa->ifa_data;
	    fprintf(f, "%6s: %llu %llu %llu %llu 0 0 0 %llu %llu %llu %llu 0 0 %llu 0 0\n",
		    ifa->ifa_name, (unsigned long long) d->ifi_ibytes,
		    (unsigned long long) d->ifi_ipackets,
		    (unsigned long long) d->ifi_ierrors,
		    (unsigned long long) d->ifi_iqdrops,
		    (unsigned long long) d->ifi_imcasts,
		    (unsigned long long) d->ifi_obytes,
		    (unsigned long long) d->ifi_opackets,
		    (unsigned long long) d->ifi_oerrors,
		    (unsigned long long) d->ifi_collisions);
	}
	freeifaddrs(ifap);
    }
    rewind(f);
    return f;
}

/* ---- dispatcher -------------------------------------------------- */

static FILE *nb_fopen(const char *path, const char *mode)
{
    if (path != NULL && strncmp(path, "/proc/", 6) == 0 && mode[0] == 'r') {
	const char *s = path + 6;
	if (!strcmp(s, "stat"))
	    return nb_gen_stat();
	if (!strcmp(s, "uptime"))
	    return nb_gen_uptime();
	if (!strcmp(s, "loadavg"))
	    return nb_gen_loadavg();
	if (!strcmp(s, "meminfo"))
	    return nb_gen_meminfo();
	if (!strcmp(s, "vmstat"))
	    return nb_gen_vmstat();
	if (!strcmp(s, "cpuinfo"))
	    return nb_gen_cpuinfo();
	if (!strcmp(s, "version"))
	    return nb_gen_version();
	if (!strcmp(s, "diskstats"))
	    return nb_gen_diskstats();
	if (!strcmp(s, "net/dev"))
	    return nb_gen_netdev();
	/* anything else under /proc (lparcfg, NFS, ...) is Linux only */
	errno = ENOENT;
	return NULL;
    }
    return fopen(path, mode);
}

#define fopen(p, m) nb_fopen((p), (m))

/* ---- statfs() on top of statvfs() -------------------------------- */

struct nb_statfs {
    unsigned long f_bsize;
    unsigned long long f_blocks;
    unsigned long long f_bfree;
    unsigned long long f_bavail;
};
#define statfs nb_statfs

static int fstatfs(int fd, struct nb_statfs *sb)
{
    struct statvfs v;
    if (fstatvfs(fd, &v) == -1)
	return -1;
    sb->f_bsize = v.f_frsize ? v.f_frsize : v.f_bsize;
    sb->f_blocks = v.f_blocks;
    sb->f_bfree = v.f_bfree;
    sb->f_bavail = v.f_bavail;
    return 0;
}

#endif /* __NetBSD__ */
#endif /* NBSD_COMPAT_H */

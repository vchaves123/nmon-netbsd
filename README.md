# nmon-netbsd

**Unofficial NetBSD port of [nmon](https://nmon.sourceforge.net/)** (Nigel's Monitor), version 16s for Linux.

> This is a community port. It is **not** affiliated with or endorsed by nmon's author, Nigel Griffiths.
> All credit for nmon goes to him. This repository only adds NetBSD support.

nmon is a curses performance monitor that can also record statistics to a CSV file
(readable by the nmon analyser spreadsheets).

## Status

Tested on **NetBSD 11.1 / amd64**, with the base-system compiler (GCC 12.5) and the native curses library.
No ncurses, no pkgsrc and no root are needed to build or run it.

| Area | Status |
|---|---|
| CPU (total and per core), load, uptime | working |
| Memory and swap | working |
| Disks (`hw.iostats`) | working |
| Network interfaces | working |
| Mounted file systems | working |
| Top processes, including full arguments (`u`) | working |
| CSV mode (`-f`) | working |
| NFS, GPU, POWER/LPAR, MAINFRAME | not supported |

Other architectures and NetBSD versions have not been tested. Reports and patches are welcome.

## Build and run

```sh
make -f Makefile.netbsd
./nmon                                    # interactive; keys: c m d n j k t l u ...
./nmon -f -s 5 -c 120 -F out.nmon -t      # CSV recording (put -t after -F)
```

## How it works

nmon for Linux reads its data from `/proc` text files. NetBSD has no such files, so
`nbsd_compat.h` intercepts `fopen()` on those paths and generates the same text from
`sysctl(3)`, `getifaddrs(3)` and `KERN_PROC2`. The original parsers in nmon are untouched.

Process data (top) and command lines are read directly with `KERN_PROC2` / `KERN_PROC_ARGS`.

## Files

| File | Purpose |
|---|---|
| `nmon_nb.c` | nmon 16s source with the NetBSD changes, all under `#ifdef __NetBSD__` |
| `nbsd_compat.h` | the NetBSD compatibility layer |
| `Makefile.netbsd` | build file |
| `nmon-16s-netbsd.patch` | the same changes as a patch against `upstream/lmon16s.c` |
| `upstream/lmon16s.c` | unmodified original source, kept so the patch can be applied and reviewed |
| `LICENSE` | GNU GPL v3 |

The Linux code paths are unchanged, but this port has **not** been build-tested on Linux.

## Known limitations

- Columns that NetBSD does not provide (syscalls, read/write counts) show `-1`.
  `iowait`, `steal` and `softirq` are always 0.
- Disk wedges (`dk0`, `dk1`) are listed like Linux partitions, without a %busy value.
- In an 80-column terminal the top screen is cramped (this is original nmon behaviour);
  120 columns or more is recommended.
- In CSV mode `-t` must come after `-F`, as in upstream nmon.

## License

GNU General Public License, version 3 or (at your option) any later version, the same as nmon.
See [LICENSE](LICENSE). The original copyright of Nigel Griffiths is kept in the source headers.

---

## Resumo em português

Port **não oficial** do nmon 16s para **NetBSD** (testado no NetBSD 11.1, amd64), sem depender de
ncurses, pkgsrc ou root. A camada `nbsd_compat.h` emula os arquivos `/proc` do Linux a partir de
`sysctl`, e o restante do nmon fica intacto. Para compilar: `make -f Makefile.netbsd`.
Licença GPLv3 ou posterior, igual ao nmon original.

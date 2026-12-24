# Installing NetBSD 11.1 for the first time (and building nmon on it)

A short, screenshot-by-screenshot guide for people who know Unix but have never run the NetBSD installer (`sysinst`).

**The three things that save the most time:**

1. **Partitioning looks confusing. Do not design your own layout.** Pick *Use default partition sizes*.
2. **Network setup asks many questions. With DHCP, press Enter** and accept what it offers.
3. **Create an extra user** and put it in group `wheel`, so you do not log in as root.

## Before you start

- Download `NetBSD-11.1-amd64-dvd.iso` from <https://www.netbsd.org/>.
- Create a 64-bit virtual machine with **BIOS** firmware (not UEFI), 2 CPUs, 2 GB of RAM, a 20 GB disk and a network card, with the ISO in the virtual DVD drive.

> **About VirtualBox:** these screens were captured on a KVM-based virtual machine with BIOS firmware. **The steps have not been tested on VirtualBox.** The installer is the same, but device names may differ (the network card shows up here as `vioif0`; VirtualBox's default Intel card is normally `wm0`). On KVM the screen went black after boot with a standard VGA adapter, and a Cirrus adapter fixed it. If you get a black screen, try another graphics controller.

In the installer, type the letter of an item or use the arrow keys, then press Enter.

## 1. Start the installer

Choose your language.

![Language](install/01-language.png)

Choose your keyboard. *unchanged* keeps the US layout.

![Keyboard](install/02-keyboard.png)

Choose **Install NetBSD to hard disk**, then answer **Yes**.

![Install menu](install/03-install-menu.png)

## 2. Disk and partitions

Pick the disk (`wd0` here), then **GPT**. Accept the disk geometry it shows.

![Disk](install/05-disk.png)

![GPT](install/06-gpt.png)

**Choose `b: Use default partition sizes`.** This is the important tip.

![Use default partition sizes](install/08-partition-choice.png)

You get one root file system and swap. Select **Partition sizes ok**.

![Partition table](install/09-partitions.png)

Nothing has been written yet. Answer **Yes** to write it.

![Confirm](install/10-write-confirm.png)

Keep **BIOS console** and choose `x: Continue`.

![Bootblocks](install/11-bootblocks.png)

## 3. Install the system

Choose **Full installation**. It includes the compiler and X11.

![Full installation](install/12-distribution.png)

Install from **CD-ROM / DVD**.

![Install from](install/13-install-from.png)

After a few minutes the sets are extracted. Press Enter.

![Extraction complete](install/15-sets-done.png)

## 4. Root password

Set one. It is not shown while you type.

![Root password](install/16-root-password.png)

## 5. Network

After the root password the installer shows its **configuration menu**. You will come back to it after each item, until you choose *Finished configuring*.

![Configuration menu](install/17-config-menu.png)

Choose `a: Configure network`, then select your interface.

![Interface](install/18-net-device.png)

Leave the media type **empty** and press Enter.

![Media type](install/19-net-media.png)

Answer **Yes** to autoconfiguration (DHCP).

![Autoconfiguration](install/20-net-autoconf.png)

Press Enter to accept the host name and the DNS domain offered by your network. (Local names and addresses are blurred in these pictures.)

![Host name](install/21-net-hostname.png)

![DNS domain](install/22-net-domain.png)

Check the summary and answer **Yes**.

![Summary](install/23-net-confirm.png)

Answer **Yes** again to save it to `/etc`.

![Save](install/24-net-save.png)

## 6. Shell, SSH and time

After saving the network settings you are back in the configuration menu.

![Back in the configuration menu](install/25-config-after-net.png)

Change **Root shell** to `/bin/ksh`.

![Root shell](install/26-root-shell-ksh.png)

Then switch these to **YES**:

- `sshd`, to log in over SSH
- `ntpd` and `ntpdate`, to keep the clock right

Leave **xdm** off (see [the note about graphics](#a-word-about-the-graphical-environment)). Set your **Timezone** here too if you do not want UTC.

![Services](install/27-config-services.png)

## 7. Add a user

Back in the configuration menu, choose **Add a user** and type a name.

![User name](install/28-add-user.png)

Answer **Yes** to group `wheel`, so the user can run `su`.

![wheel](install/29-wheel.png)

Choose `/bin/ksh`.

![User shell](install/30-user-shell-ksh.png)

Type the password twice.

![User password](install/31-user-password.png)

Choose **Finished configuring**.

![Finished](install/32-config-done.png)

## 8. Reboot

The installation is complete. Press Enter, choose **Reboot the computer** and remove the ISO.

![Installation complete](install/33-install-complete.png)

The first boot creates the SSH host keys and ends at the login prompt.

![First boot](install/34-first-boot-login.png)

On this first boot `ntpdate` reported a failure. `ntpd` synchronised by itself a few minutes later. To check, run the command below: a `*` marks the server in use.

```sh
/usr/sbin/ntpq -pn
```

## 9. Build nmon

A full installation already has the compiler (`cc` is GCC 12) and curses. **You do not need to install ncurses or any package.**

Log in as your user and run:

```sh
ftp -o nmon.tar.gz https://github.com/vchaves123/nmon-netbsd/archive/refs/heads/main.tar.gz
tar -xzf nmon.tar.gz
cd nmon-netbsd-main
make -f Makefile.netbsd
./nmon
```

Press `q` to quit nmon. To install it in `/usr/local/bin`:

```sh
su root -c 'make -f Makefile.netbsd install'
```

To shut the machine down, become root with `su` and run `shutdown -p now`.

## A word about the graphical environment

X11 is installed, and `startx` starts it with a very basic window manager. Be warned: **a graphical environment on NetBSD is pretty painful.** For nmon, a text console or SSH is all you need. That is why XDM stays disabled. (`startx` itself was not tried while writing this guide.)

On VirtualBox with the default NAT network, SSH from Windows needs a port forwarding rule. A bridged network avoids that.

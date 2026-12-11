# Packaging myshell

This document explains how myshell is packaged as a **snap** and as a
**Debian package**, why each decision was made, what strict confinement
changes, and what is still missing before either package could be
published.

All builds were done on Ubuntu 26.04 LTS running under WSL2 on Windows 11.

## Contents

1. [Packaging files](#1-packaging-files)
2. [Prerequisites](#2-prerequisites)
3. [Building](#3-building)
4. [Changes made to the upstream source](#4-changes-made-to-the-upstream-source)
5. [Snap: decisions](#5-snap-decisions)
6. [Snap: confinement](#6-snap-confinement)
7. [Debian package: decisions](#7-debian-package-decisions)
8. [Lintian results](#8-lintian-results)
9. [Known limitations](#9-known-limitations)
10. [Publishing](#10-publishing)

## 1. Packaging files

| File | Purpose |
|---|---|
| `LICENSE` | MIT license text |
| `makefile` | Builds the binary. `install` and `uninstall` respect `DESTDIR`, `PREFIX`, `BINDIR`, `DATADIR` and `MANDIR` |
| `myshell.1` | Manual page, installed by `make install` |
| `snap/snapcraft.yaml` | Snap recipe |
| `debian/control` | Source and binary package metadata |
| `debian/rules` | Build script; a makefile that calls `dh` |
| `debian/changelog` | Package version history; the top entry sets the version |
| `debian/copyright` | Copyright and license, in DEP-5 machine-readable format |
| `debian/source/format` | Source package format, `3.0 (quilt)` |
| `debian/myshell.lintian-overrides` | One justified lintian override |

## 2. Prerequisites

On Ubuntu 26.04 (or Debian unstable):

```bash
sudo apt install build-essential debhelper devscripts lintian fakeroot
sudo snap install snapcraft --classic
```

`build-essential` brings `gcc`, `make` and `dpkg-dev`. `devscripts`
brings `debuild` and `dch`. snapcraft itself is a classic snap because
it has to drive the host's build tools.

To build snaps in a clean container, snapcraft also needs LXD:

```bash
sudo snap install lxd
sudo lxd init --auto
sudo usermod -aG lxd $USER   # then log out and in again
```

## 3. Building

Build from a clean `git clone`, not from a working tree: a stray file in
the working tree would end up in the source package. On WSL, clone into
the Linux file system (`~/...`), not `/mnt/c` or `/mnt/d`.

### Upstream (plain make)

```bash
make                                  # builds ./myshell
make install DESTDIR=/tmp/stage PREFIX=/usr
make uninstall DESTDIR=/tmp/stage PREFIX=/usr
make clean
```

### Snap

```bash
snapcraft pack                        # builds inside an LXD container
# or, on an Ubuntu 26.04 host only:
sudo snapcraft pack --destructive-mode

sudo snap install --dangerous ./myshell_1.0_amd64.snap
myshell                               # runs /snap/bin/myshell
sudo snap remove myshell
```

`--dangerous` is required because a local build is not signed by the
Snap Store. Each local install gets a revision such as `x1`, `x2`.

### Debian package

The `3.0 (quilt)` format needs the upstream tarball next to the source
directory, named `<source>_<upstream version>.orig.tar.gz`:

```bash
git clone <repo> myshell-1.0
cd myshell-1.0
git archive --format=tar.gz --prefix=myshell-1.0/ \
    -o ../myshell_1.0.orig.tar.gz HEAD -- . ':!debian'
dpkg-buildpackage -us -uc
lintian --profile debian --pedantic ../myshell_1.0-1_amd64.changes

sudo dpkg -i ../myshell_1.0-1_amd64.deb
sudo dpkg -r myshell
```

`-us -uc` skips GPG signing of the source package and of the `.changes`
file. Signing is only needed for an upload.

The build writes these files into the parent directory:

| File | What it is |
|---|---|
| `myshell_1.0.orig.tar.gz` | Pristine upstream source |
| `myshell_1.0-1.debian.tar.xz` | The `debian/` directory |
| `myshell_1.0-1.dsc` | Source package description, with checksums of the two tarballs |
| `myshell_1.0-1_amd64.deb` | The binary package |
| `myshell_1.0-1_amd64.changes` | Upload manifest; lintian reads it to check everything at once |

## 4. Changes made to the upstream source

The shell's features were not changed. Three packaging problems had to
be fixed in the source tree.

### 4.1 The makefile ignored build flags and had no install target

The original rule was `gcc -Wall myshell.c utility.c -o myshell`.

- **`CFLAGS`, `CPPFLAGS` and `LDFLAGS` were ignored.** dpkg-buildpackage
  passes Debian's hardening flags through these variables:
  `-D_FORTIFY_SOURCE=3` (CPPFLAGS), `-fstack-protector-strong` (CFLAGS),
  `-Wl,-z,relro -Wl,-z,now` (LDFLAGS). A hardcoded command line drops all
  of them. The rule now uses `$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS)`.
  The built `.deb` binary was checked with `readelf` and `nm`: it is a
  PIE with `BIND_NOW` and RELRO, and it calls `__stack_chk_fail` and
  `__strcpy_chk`.
- **`CFLAGS += -Wall`** appends, so flags from the environment are kept.
  `CFLAGS` has no default, so a plain `make` still runs exactly
  `cc -Wall ...` and builds without warnings, as before.
- **`$(CC)` rather than `gcc`.** Make's built-in default is `cc`, which is
  gcc on Debian and Ubuntu; cross-builds can override it.
  `CC ?= gcc` would do nothing, because `CC` is always defined.
- **`PREFIX ?= /usr/local`** is the GNU default for software a user installs
  by hand. Packages override it with `PREFIX=/usr`.
- **`DESTDIR`** is a staging root put in front of every install path.
  debhelper sets it to `debian/myshell/`, snapcraft to
  `$CRAFT_PART_INSTALL`. It is used only at install time and never compiled
  into the binary.
- **`install -m 0755` with no `-s`.** Stripping is left to `dh_strip`,
  which moves debug symbols into a `-dbgsym` package and respects
  `DEB_BUILD_OPTIONS=nostrip`.

### 4.2 `help` crashed once the shell was installed

`help` reads its text from the `readme` file at runtime. `main()` looked
for it in the directory named by `argv[0]`, or in `$PWD` when started as
`myshell`. In an installed copy neither directory holds the manual.
`builtin_help` did not check the result of `fopen()`, so it called
`feof(NULL)` and crashed:

```
B: /…/usr/bin/myshell, no readme beside it  -> exit=139 (SIGSEGV)
C: bare `myshell` found via PATH             -> exit=139 (SIGSEGV)
```

The fix:

- `main()` finds its own binary with `readlink("/proc/self/exe")`, which
  is correct even when the shell was found through `PATH`. The old
  `argv[0]` logic remains as a fallback.
- It tries `<bindir>/readme` first, so a source tree works as before.
  Then it tries `<bindir>/../share/myshell/readme`.
- The second path is **relative to the binary**, not fixed at build time.
  It works for `/usr`, `/usr/local` and `/snap/myshell/<rev>/usr` with no
  rebuild.
- If the manual is still missing, `help` prints an error instead of
  crashing.

The manual is installed to `/usr/share/myshell/readme`, **not**
`/usr/share/doc`. Debian Policy 12.3 says a program must not depend on
files in `/usr/share/doc`: administrators and minimal images may exclude
it with dpkg's `path-exclude`. A file the program reads is data.

### 4.3 There was no man page

Debian Policy 12.1 requires a manual page for every program in
`/usr/bin`. `myshell.1` was written in the project root, not in
`debian/`, because we are also upstream: lintian's
`maintainer-manual-page` tag asks for man pages to live upstream. This
way the snap gets it too.

## 5. Snap: decisions

```yaml
name: myshell
base: core26
confinement: strict
apps:
  myshell:
    command: usr/bin/myshell
    plugs: [home]
parts:
  myshell:
    plugin: make
    source: .
    make-parameters: [PREFIX=/usr]
    build-environment: [CPPFLAGS: ..., CFLAGS: ..., LDFLAGS: ...]
```

- **`base: core26`.** This is the newest LTS base, built from Ubuntu 26.04.
  The base provides the root file system the app sees at runtime: libc,
  `/bin/sh`, coreutils. core26 matches the build host, which is what made
  destructive-mode builds possible.
- **`plugin: make`.** The make plugin runs `make` and then
  `make install DESTDIR=$CRAFT_PART_INSTALL`. `make-parameters` is passed
  to both runs, so `PREFIX=/usr` installs to `$SNAP/usr/bin`. That is
  where `command:` points, and where the relative manual lookup finds
  `$SNAP/usr/share/myshell/readme`.
- **`source: .`** builds from the directory that holds `snap/`.
- **`build-environment`.** dpkg-buildpackage injects hardening flags
  through `CPPFLAGS`, `CFLAGS` and `LDFLAGS`; snapcraft does not. Without
  this the snap was built with plain `cc -Wall`. The part sets the same
  hardening flags the `.deb` uses: `-D_FORTIFY_SOURCE=3`, `-O2`,
  `-fstack-protector-strong`, `-fstack-clash-protection`,
  `-fcf-protection`, `-Wl,-z,relro -Wl,-z,now`. The primed binary was
  checked with `readelf`: it is a PIE with `BIND_NOW` and a `GNU_RELRO`
  segment, and it calls fortified `_chk` functions. `-g` is left out
  because snapcraft does not split debug symbols into a separate package
  the way `dh_strip` does, so they would only make the snap bigger.
- **`command: usr/bin/myshell`.** The path is relative to `$SNAP`. The
  command is exposed as `/snap/bin/myshell` because the app name equals
  the snap name.
- **`grade: stable`** allows release to the stable and candidate channels.
  `devel` would restrict it to edge and beta.
- **`license: MIT`** is an SPDX license expression. The Snap Store shows
  it on the snap's page.
- **`title`, `license`, `website`, `source-code`, `issues`, `contact`**
  clear every snapcraft metadata linter note.

### Why destructive mode was used

By default snapcraft builds inside an LXD container. On this machine
`lxd init` failed:

```
Error: Failed creating local member network "lxdbr0" ...
dnsmasq: failed to bind DHCP server socket: Address already in use
```

The cause is the WSL setting `networkingMode=mirrored` in
`%UserProfile%\.wslconfig`. In mirrored mode WSL shares the Windows
network stack. The Windows **Internet Connection Sharing** service
(`SharedAccess`) holds UDP port 67 on `172.24.96.1`, so LXD's dnsmasq
could not start the bridge's DHCP server.

The options were to switch WSL to NAT networking, stop ICS, or build
with `--destructive-mode`. Destructive mode was chosen because it changes
nothing on Windows. It is safe only when the host release equals the base
(Ubuntu 26.04 and core26 here). The trade-off: build packages are
installed on the host, and the build is less reproducible than a clean
container build.

## 6. Snap: confinement

### Strict, classic and devmode

| | strict | classic | devmode |
|---|---|---|---|
| Sandbox | AppArmor, seccomp, mount namespace, device cgroup | None; runs like a `.deb` | Same as strict, but violations are logged, not blocked |
| Sees host `/usr` | No, sees the base snap | Yes | No |
| Store | Automatic review | Needs manual approval for a known use case | Cannot be released to stable or candidate |
| Install | `snap install` | `snap install --classic` | `snap install --devmode` |

**For a shell**, strict confinement defeats the main purpose. A shell
exists to run whatever programs the user has, on whatever files the user
owns. Under strict confinement it sees only the programs in core26, and
only the files its interfaces allow. Interactive shells, compilers and
IDEs are the standard cases where Snap Store reviewers grant classic
confinement. Strict is used here because the task asked for it, and to
show exactly what confinement changes. A real release should request
classic, or ship as a `.deb`.

### Interfaces a shell would need

| Interface | Gives | Auto-connects | Included |
|---|---|---|---|
| `home` | Read/write non-hidden files in `$HOME` | Yes, on classic distros | **Yes** |
| `removable-media` | `/media`, `/mnt`, `/run/media` | No, `snap connect` | No |
| `network` | Outgoing network for child commands (`curl`, `ping`) | Yes | No |
| `personal-files` | Named dotfiles such as `~/.bashrc` | No, needs Store approval | No |
| `system-files` | Named paths outside home, such as `/etc/...` | No, needs Store approval | No |
| `process-control` | Signals to processes it did not start | No | No |
| `system-observe` | Seeing other processes in `ps`/`top` | No | No |

Only `home` is plugged, following least privilege: the shell itself
needs nothing else. Every other interface is a capability that child
programs might want. Adding them all would make the snap as powerful as
classic, while still not giving it host binaries.

### Test results

The same command session ran against the `.deb` (no confinement) and the
snap (strict). The shell ran under `script(1)` to get a pseudo-terminal;
see [section 9](#9-known-limitations) for why.

| Test | `.deb` | Strict snap | Reason |
|---|---|---|---|
| Built-ins (`echo`, `pwd`, `environ`) | Works | Works | Run inside the shell process |
| `ls`, `date`, `ps`, `sleep` | Works | Works | Present in the core26 base |
| `>`, `>>`, `<` on files in `$HOME` | Works | Works | `home` interface |
| Background job `sleep 3 &` | Works | Works | `fork()`/`exec()` are allowed |
| `help cd` | Works | Works | Manual found at `$SNAP/usr/share/myshell/readme` |
| Batch file | Works | Works | |
| `~` / `$HOME` | `/home/user` | `/home/user/snap/myshell/x1` | snapd sets `HOME` to `$SNAP_USER_DATA` |
| `gcc`, `dpkg-buildpackage` | Works | `unsupported command` | The snap's `/usr` is core26, not the host |
| Write `/tmp/x` | Host sees it | Host does **not** see it | Each snap gets a private `/tmp` |
| `sudo -n true` | `interactive authentication is required` | sudo-rs panics: `could not restore to saved user id ... EPERM` | Setuid escalation is not allowed in a strict snap |
| `getent hosts localhost` | Works | Works | Reads `/etc/hosts`, no network needed |
| `cat /etc/hostname` | Works | Works | Base AppArmor rules allow it |
| `ls /mnt/wslg`, `wc -l ~/.bashrc` | Works | **Works here, but see below** | Needs AppArmor |

### What confinement breaks, and why

1. **Host programs are not found.** snapd sets up a mount namespace in
   which `/usr`, `/bin` and `/lib` come from the core26 base. `execvp()`
   searches `PATH` and finds only the base's programs. Anything installed
   on the host with apt is invisible.
2. **`~` points somewhere else.** snapd sets `HOME` to
   `~/snap/myshell/<revision>`. The shell's `cd` and `~` expansion use
   `HOME`, so files written to `~/file` end up in the snap's private
   directory. The real home is in `SNAP_REAL_HOME`, which the shell does
   not read.
3. **`/tmp` is private.** Files there cannot be shared with host programs.
4. **No privilege escalation.** `sudo`, `su` and `passwd` cannot gain
   root. With AppArmor, the snap profile denies `capability setuid`.
   seccomp allows the syscalls on purpose: the snap's seccomp profile says
   it "relies on AppArmor to mediate CAP_SETUID". On this WSL host, sudo-rs
   still failed with EPERM when switching user IDs. The exact kernel path
   was not traced further.
5. **Hidden files and paths outside home are denied** (`~/.bashrc`,
   `/mnt`, `/media`, other users' files). AppArmor enforces this.
6. **The prompt shows the snap's environment.** `environ` shows
   `SNAP_*` variables, and `PATH` starts with `/snap/myshell/<rev>/...`.

### Caveat: AppArmor is not enabled on WSL

```
$ snap debug confinement
partial
$ cat /sys/module/apparmor/parameters/enabled
N
```

The WSL2 kernel does not enable AppArmor. snapd still applies the mount
namespace, seccomp and the device cgroup, so items 1-4 and 6 above were
observed for real. Item 5 was **not** enforced here: the snap could read
`~/.bashrc` and list `/mnt/wslg`. On a normal Ubuntu install with
AppArmor, those commands fail with `Permission denied`. Run
`snap debug confinement` on any test machine; it must say `strict` for
results to be trusted.

## 7. Debian package: decisions

### `debian/control`

```
Source: myshell
Section: shells
Maintainer: Basem Daqarem <...>
Build-Depends: debhelper-compat (= 13)
Standards-Version: 4.7.4
Homepage: https://github.com/BasemDaqarem/Shell

Package: myshell
Architecture: any
Depends: ${misc:Depends}, ${shlibs:Depends}
Description: ...
```

- **`Source` / `Package`.** The first paragraph describes the source
  package, the second the binary `.deb` it produces.
- **`Section: shells`.** This is the archive section for command
  interpreters.
- **`Build-Depends: debhelper-compat (= 13)`.** Sets the debhelper
  compatibility level and the build dependency in one line. 13 is the
  highest *stable* level in debhelper 13.31 (`dh_assistant
  supported-compat-levels`); 14 and 15 are still experimental there.
- **`Standards-Version: 4.7.4`.** The Debian Policy version this package
  was checked against: the newest one lintian knows.
- **`Architecture: any`.** The package contains compiled code, so it is
  built separately for each architecture. `all` is for
  architecture-independent content.
- **`${shlibs:Depends}`** is filled in by `dh_shlibdeps`, which reads the
  binary's `NEEDED` entries. Here it became `libc6 (>= 2.34)`.
  **`${misc:Depends}`** is filled in by other debhelper tools.
- **No dependency on `util-linux` or `ncurses-bin`**, even though `help
  more` runs `more` and `clr` runs `clear`. Both packages are
  `Essential: yes`, and Policy 3.5 says not to depend on essential
  packages.
- **No `Priority` or `Rules-Requires-Root`.** Since dpkg 1.22.13 the
  defaults are `optional` and `no`. Lintian reported both as redundant.
  `Rules-Requires-Root: no` means the package is built without
  fakeroot.
- **`Description`.** The first line is the synopsis, under 80 characters,
  with no leading article. The extended description is indented one
  space, and a line holding only ` .` is a paragraph break.

### `debian/rules`

```make
#!/usr/bin/make -f
export DEB_BUILD_MAINT_OPTIONS = hardening=+all
%:
	dh $@
override_dh_auto_install:
	dh_auto_install -- PREFIX=/usr
```

- `debian/rules` is an executable makefile, so it needs mode 0755. NTFS
  has no execute bit, so the mode was recorded in git with
  `git add --chmod=+x debian/rules`.
- **`%: dh $@`.** One catch-all rule hands every target (`build`,
  `binary`, `clean`) to `dh`, which runs the standard sequence:
  `dh_auto_configure`, `dh_auto_build`, `dh_auto_install`,
  `dh_installman`, `dh_strip`, `dh_shlibdeps` and so on.
- **`hardening=+all`** adds the hardening options that are not on by
  default.
- **`override_dh_auto_install`.** The upstream default is `/usr/local`,
  which Debian packages must not use. `dh_auto_install` already passes
  `DESTDIR`; the override only adds `PREFIX=/usr`. Arguments after `--`
  go to `make install`.

### `debian/changelog`

```
myshell (1.0-1) unstable; urgency=medium

  * Initial release.

 -- Basem Daqarem <...>  Fri, 11 Dec 2026 17:00:15 +0200
```

`1.0` is the upstream version, `-1` the Debian revision. `unstable` is
the target suite: new packages are always uploaded there. The trailer
format, with one space before `--` and two spaces before the date, is
parsed by tools, so it must match exactly. `dch` writes it correctly.

### `debian/copyright`

DEP-5 machine-readable format. `Files: *` covers upstream code and
`Files: debian/*` covers the packaging. The copyright is shared by the
three authors, and all three agreed to release the code under the MIT
license (December 2026). Both paragraphs use the same license, so
its text appears once, in a standalone `License: Expat` paragraph that
the `Files` paragraphs refer to by name.

The upstream `LICENSE` file says "MIT", but `debian/copyright` says
`Expat`. Several different licenses are called "MIT", so the DEP-5 spec
uses the unambiguous name `Expat` for this text. SPDX calls the same
text `MIT`, which is why `snapcraft.yaml` uses `MIT`.

The `LICENSE` file is not installed by the makefile.
`/usr/share/doc/myshell/copyright` already carries the license, and
lintian flags a second copy as `extra-license-file`.

### `debian/source/format`: `3.0 (quilt)`, not `3.0 (native)`

`native` is for software that exists only for Debian, with no separate
upstream tarball. myshell is a standalone project, so the source package
keeps the pristine upstream tarball (`orig.tar.gz`) and the Debian
changes (`debian.tar.xz`) apart. Any later Debian-only changes to the
upstream code go in `debian/patches/` as quilt patches.

### `debian/myshell.lintian-overrides`

Lintian guesses that `/usr/share/myshell/readme` is documentation
outside `/usr/share/doc`. It is runtime data (see 4.2), and lintian's
own description of the tag says to override it in that case. The
override carries a comment saying why.

## 8. Lintian results

`lintian --profile debian --info --pedantic` on the `.changes` file.

| Tag | Level | Cause | Resolution |
|---|---|---|---|
| `bad-distribution-in-changes-file unstable` | E | Lintian on Ubuntu uses the `ubuntu` profile, which does not know Debian's `unstable` | Not a package bug. Use `--profile debian`, since Debian is the target |
| `no-manual-page` | W | Policy 12.1 | Added `myshell.1` |
| `initial-upload-closes-no-bugs` | W | A new Debian package must close its ITP bug | **Open.** Needs a real ITP number; see section 10 |
| `package-contains-documentation-outside-usr-share-doc` | I | False positive | Justified override |
| `debian-watch-file-is-missing` | I | No upstream release location for `uscan` | Open; add `debian/watch` once releases are tagged |
| `redundant-priority-optional-field` | P | dpkg ≥ 1.22.13 default | Field removed |
| `redundant-rules-requires-root-no-field` | P | dpkg ≥ 1.22.13 default | Field removed |
| `maintainer-manual-page` | P | Man page was first written in `debian/` | Moved upstream |
| `no-homepage-field` | P | No `Homepage` | Added the GitHub URL |

Final result: no errors, one warning (`initial-upload-closes-no-bugs`).

## 9. Known limitations

- **No per-file license headers.** The source files carry no license
  header, so `licensecheck` reports them as `UNKNOWN`. Debian does not
  require headers when a `LICENSE` file covers the whole tree, but an
  `SPDX-License-Identifier: MIT` line at the top of each file makes the
  license clear file by file.
- **Output is duplicated when stdout is not a terminal.** This bug was in
  the shell before packaging. When stdout is a pipe or file, stdio
  fully buffers it. The shell `fork()`s while text is still buffered;
  the child inherits the buffer, and when `execvp()` fails the child's
  `exit()` writes it out a second time. Redirected files can receive this
  leftover text. Interactive use on a terminal is not affected. The fix
  is an `fflush(NULL)` before each `fork()` and `_exit()` in failed
  children, a source change outside the scope of packaging.
- **Compiler warnings with hardening flags.** In both packages, `-O2`
  with `_FORTIFY_SOURCE=3` enables `warn_unused_result` on `fgets`,
  `chdir`, `getcwd` and `system`, giving 7 `-Wunused-result` warnings.
  They do not fail the build. A plain `make` shows none.
- **A strictly confined shell cannot run host programs** (section 6).
- **Not registered in `/etc/shells`.** The package does not call
  `add-shell`, so `chsh` will not accept it as a login shell. The shell
  clears the screen and prints a banner at startup, so it is not meant to
  be a login shell.
- **The ITP warning remains** (section 8).
- **Built in destructive mode on WSL** (section 5). Confinement results on
  WSL are `partial` (section 6).

## 10. Publishing

### Snap Store

1. Create an Ubuntu One account and run `snapcraft login`.
2. Reserve the name: `snapcraft register myshell`. Names are global; if
   it is taken, rename the snap.
3. Decide the confinement. Strict passes automatic review. For classic,
   change `confinement: classic` and request approval on the Snapcraft
   forum ("store-requests" category), explaining that a shell must run
   host programs. A classic snap runs on the host's root file system,
   so its binaries must be linked to find their libraries in `$SNAP` or
   the base rather than the host. snapcraft's `classic` linter, which
   runs at pack time, reports binaries that are not.
4. Build in a clean environment (`snapcraft pack` with LXD, or
   `snapcraft remote-build` for several architectures).
5. Upload and release to a channel:
   `snapcraft upload --release=edge myshell_1.0_amd64.snap`. Promote to
   `beta`, `candidate` and `stable` after testing.
6. Interfaces that do not auto-connect (`removable-media`,
   `personal-files`) need a Store request to auto-connect.

### Debian

New packages reach Debian through a Debian Developer who sponsors them.

1. File an **ITP** (Intent To Package) bug against the `wnpp`
   pseudo-package with `reportbug wnpp`. Put the bug number in the
   changelog: `* Initial release. (Closes: #NNNNNNN)`. This clears the
   last lintian warning. [ITP.md](ITP.md) has a ready-to-send ITP email
   and a step-by-step guide, in Arabic.
2. Tag a release upstream, and add `debian/watch` so `uscan` can find new
   versions.
3. Optional but expected: put the packaging on salsa.debian.org and add
   `Vcs-Git` / `Vcs-Browser`; add `debian/tests/` so autopkgtest can
   check the installed package; add `debian/upstream/metadata`.
4. Build in a clean `unstable` chroot (`sbuild` or `pbuilder`) to prove
   the build dependencies are complete. Run lintian with no errors or
   warnings.
5. Sign the source package (`debuild -S`) and upload it to
   **mentors.debian.net** with `dput mentors`.
6. File an **RFS** (Request For Sponsorship) bug against
   `sponsorship-requests`. A sponsor reviews the package and uploads it.
7. A new source package waits in the **NEW** queue until the FTP masters
   check its license and contents. After that, it migrates from
   `unstable` to `testing` when it meets the migration rules.

For Ubuntu, packages normally come from Debian (sync). Uploading
straight to Ubuntu needs a sponsor in the same way, through Launchpad.
For personal distribution, a Launchpad PPA accepts signed source
uploads without review.

# Changelog

All notable changes to **UniCore OS** are documented in this file following [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and [Semantic Versioning](https://semver.org/).

---

## [4.2.1] — UniCore OS: Bare-Metal Compatibility, Classic Desktop UX, .NET/DirectX & Multi-Repo Market (Beta/Debug)

*Developed by Raja Zahidi bin Raja Abdullah (`rajazahidi@aol.com`)*

### Added & Fixed
- **Isolated `x86_64` `glibc` + Kron4ek Wine 11.0 WoW64 & Legacy GPU Support:**
  - Replaced Alpine `musl` Wine segfaults with an isolated `x86_64` `glibc` runtime (`/lib64/ld-linux-x86-64.so.2`, `os-builder/x86_64-run-wine.sh`), forced `gdi-legacy` / `llvmpipe` software rendering on legacy GPUs without Vulkan (`GeForce 6150SE` / `nouveau`), and bound `/media/unicore` + `/data/uniload/otvdm` into `uniload-sandbox-exec`.
- **Embedded .NET Framework (1.1–4.8) & DirectX Runtimes:**
  - Pre-bundled `wine-mono-9.4.0-x86.msi` and extracted DirectX End-User Runtimes (`d3dx9`, `d3dx10`, `d3dx11`, `d3dcompiler`, `xinput`, `xaudio2`) into the ISO, plus `install-dotnet` in `uniload-win32-assets`.
- **Classic Games & User-Downloaded Software Compatibility (*EF2000*, *Wall Street Trader*, *7th Legion*):**
  - Enabled `cnc-ddraw` + single-core affinity (`taskset -c 0`) for `win98`/`win16` titles, exposed `UNILOAD_APP_WORKDIR` for user-downloaded folders in `core/orchestrator/src/sandbox.rs`, and tuned `uniload-dos` (`memsize=32`, `cycles=max`, explicit `C:`/`D:` mounts).
- **Bootsplash Visibility on BIOS & UEFI:**
  - Included `drm*.ko*`, `drm/client/*`, `simplefb`, `vesafb`, and `efifb` in Stage-1 `initramfs`, added `gfxterm`/`gfxpayload` framebuffer handoff to GRUB configs, and fixed `--max-secs 45` in `unicore-bootsplash-ctl`.
- **Desktop UX, Start Menu, Installer & Multi-Repo Market:**
  - Fixed desktop LMB/RMB menu separation, multi-select + marquee drag (`-lm` in `core/desktop-icons/Makefile`), Wayland Cut/Copy/Paste, and multi-root icon resolution.
  - Redesigned Start Menu into a classic two-column layout, simplified Disk Installation into a 4-step guided wizard, and added **Lutris**, **F-Droid (Android)**, **Flathub**, and **Archive Retro (DOS/Win9x)** sync to the Store.

---

## [4.2.0] — UniCore OS: Sovereign Craft Edition — Strict `UniCore` Branding, 15 HD Wallpapers, 15 Animated Screensavers & System Update Center

*Developed by Raja Zahidi bin Raja Abdullah (`rajazahidi@aol.com`)*

### Added & Upgraded
- **Strict `UniCore` Branding Restored System-Wide:**
  - Standardized all user-facing text, desktop icons (`UniCore-Icons` / `UniCore-Icons-Light`), Start Menu, Control Panel, window titles, `.desktop` shortcuts, GRUB entries, offline guides, and both `unicore-bootsplash` / `generate-splash.py` to exact camel-case **`UniCore OS`**.
- **15 Procedural HD Wallpapers (`os-builder/generate-theme-assets.py`):**
  - Expanded desktop backgrounds to 15 bespoke `1280x800` procedural HD artworks (*Solar Eclipse Corona, Daylight Silk, Aurora Violet, Nordic Frost, Dracula Neon, Emerald Forest, Amber Sunset, Sakura Blossom, Cyberpunk Synth, Retro Heritage 98, Imperial Gold Dunes, Bioluminescent Ocean, Crimson Volcano Nebula, Crystal Prism Cathedral,* and *Alpine Milky Way*) selectable via a 3×5 visual gallery and Display Settings.
- **Native 15-Mode Animated Screensaver Engine (`core/screensaver/unicore-screensaver.c` → `/usr/libexec/unicore-screensaver`):**
  - Lightweight C11 + Cairo + `gtk-layer-shell` Wayland screensaver with 15 real-time animations, live preview (`--preview`), optional drifting clock (`--clock`), configurable idle timeout (`unicore-power`), `0 MB` idle footprint, instant exit on any key/mouse/touch input, and password-gated lock compatibility.
- **Dedicated UniCore OS System Update Center (`--update`, `unicore-update`, `unicore-bootsplash --mode update`):**
  - Full-featured OS Update Center displaying side-by-side Dual-Slot A/B health cards (`UNICORE_SYS_A` / `UNICORE_SYS_B`), live 5-stage progress streaming (`UNICORE_PROGRESS`), release notes, `Stable`/`Beta` channel selection, offline `.iso` / manifest browser, persistent audit history (`/data/unicore/update-history.log`), instant A/B rollback, and `--mode update` boot splash progress indicator.

---

## [4.1.0] — UniCore OS: Solar Eclipse Corona Edition

*Developed by Raja Zahidi bin Raja Abdullah (`rajazahidi@aol.com`)*

### Added & Redesigned
- **Solar Eclipse Corona 30 FPS Framebuffer Boot Splash (`core/bootsplash/unicore-bootsplash.c` & `os-builder/generate-splash.py`):**
  - Replaced earlier boot splash with the sovereign **#4 Solar Eclipse Corona** identity: obsidian eclipse disc sliding smoothly into totality over a breathing 24k golden corona ring, orbiting comet progress arc, etched champagne-gold **`U`** crest, blazing 1-o'clock 4-point diamond ring star flare, `"UniCore OS"` / `"BY RAJA ZAHIDI"` wordmarks, and molten amber-to-gold kinetic aurora bar (`0 MB` idle after handoff).
- **Cohesive Solar Eclipse Corona Vector Icons, Taskbar & Lockscreen:**
  - Redesigned `unicore-os.svg` across `UniCore-Icons`, `UniCore-Icons-Light`, and `hicolor`, plus updated Computer Explorer (`computer.svg`) with a Solar Eclipse screen crest.
  - Updated the centered taskbar Start button (`\uf185` golden corona), Obsidian-Gold Center sidebar & About hero card, and `unicore-lock` obsidian/24k gold lockscreen palette.

---

## [4.0.0] — UniCore OS: Sovereign Imperial Golden-Emerald Leaf Edition, Custom Icons, Zero Redundant Emulators & Idle Hang Fix

*Developed by Raja Zahidi bin Raja Abdullah (`rajazahidi@aol.com`)*

### Added
- **Sovereign Imperial Golden-Emerald Leaf Identity & 30 FPS Boot Splash (`core/bootsplash/unicore-bootsplash.c`):**
  - Redesigned 30 FPS antialiased SDF framebuffer splash with split emerald-jade leaf blade, 24k gold midrib & chevron veins, tapered gold stem, top diamond crown spark, emerald-to-gold kinetic aurora progress bar, and `"UniCore OS"` + `"BY RAJA ZAHIDI"` wordmarks (`#05080b` obsidian canvas).
- **Bespoke Luxury OS Icon Theme (`UniCore-Icons` & `UniCore-Icons-Light` — 21 Custom Vectors):**
  - Handcrafted `128x128` vector icon suite covering *Computer Explorer (`computer.svg`), Recycle Bin Empty/Full (`user-trash.svg` / `user-trash-full.svg`), Hard Disk, Folder, Documents, Downloads, Pictures, Music, Videos, Home, Desktop, Control Panel, Terminal, Web Browser, App Store, Game Hub, AegisTunnel VPN, ResonanceFX Equalizer, Disk Installer,* and the *UniCore Leaf Crest (`unicore-os.svg`)*.
- **Renamed Native Wayland Desktop Icons Service (`core/desktop-icons/unicore-desktop-icons.c` → `/usr/libexec/unicore-desktop-icons`):**
  - Clean emerald-gold selection highlights, single-instance PID lock, automatic cleanup of legacy `fragaria-*.desktop` desktop files, and curated everyday shortcuts.

### Fixed
- **Permanent Screen Idle / Screensaver Hang Fix (`unicore-power`, `unicore-lock`, `unicore-sys-helper`, `/etc/pam.d/swaylock`):**
  - Replaced unstable `wlr-randr --output * --off` DPMS toggling with native Wayland `wlopm --off '*'` / `wlopm --on '*'`.
  - Added `/etc/pam.d/swaylock` PAM configuration and strict `user-has-password` gating (`unicore-users has-password`) so idle timers never trap passwordless sessions behind an un-unlockable lock screen.
  - Removed GPU-blocking `--screenshots --effect-blur` from `swaylock`, guarded idle suspend strictly to non-live discharging battery systems, and added duplicate-lock prevention.

### Removed & Streamlined
- **Zero-Redundancy Gaming Stack (`uniload` Native Engine + `CDEmu` Retained):**
  - Removed redundant third-party desktop emulator packages and UI/catalog clutter (`86Box` + 1,309 ROMs, `DOSBox-X`, `Lutris`, `Bottles`), while preserving our lightweight native compatibility engine (`uniload` + Wine/DXVK/D8VK/cnc-ddraw/dgVoodoo2/nGlide + `DOSBox-Staging` + `Box64` + `Waydroid`) and `0 MB`-idle **CDEmu (`vhba.ko`)** virtual optical CD-ROM drive.

---

## [3.0.0] — Fragaria OS: Original Crystal Strawberry Identity, Native Desktop Icons & Zero-Emulator Everyday Edition

*Developed by Raja Zahidi bin Raja Abdullah (`rajazahidi@aol.com`)*

### Added
- **100% Original Fragaria OS Crystal Strawberry Identity & 30 FPS Animated Boot Splash:**
  - Bespoke faceted ruby strawberry emblem with 5-leaf emerald crown, golden dewdrop seeds, and luminous ruby-to-emerald comet wave progress bar (`FRAGARIA OS` / `BY RAJA ZAHIDI`), replacing all earlier generic shapes.
  - Added official vector emblem `/usr/share/icons/hicolor/scalable/apps/fragaria-os.svg` and ruby-rose `FR` Center identity.
- **Native Wayland Desktop Icons Surface (`core/desktop-icons/fragaria-desktop-icons.c` → `/usr/libexec/fragaria-desktop-icons`):**
  - Compiled C `gtk-layer-shell` bottom-layer desktop icon grid anchored below all windows over `swaybg` wallpaper, with live `GFileMonitor` updates on `~/Desktop`.
  - Ships 6 curated consumer shortcuts (*This PC, Google Chrome, App Store, Game Hub, Fragaria Center, Trash*), double-click file/disc/app launching, and clean right-click context menus (*New Folder, New Text Document, Themes & Wallpaper, Display Settings, Control Panel, About Fragaria OS*).
- **Official About Fragaria OS & Developer Credits (`--about`, `/etc/os-release`, System Tab, User Guide):**
  - Embeds official developer attribution (**Raja Zahidi bin Raja Abdullah**, `rajazahidi@aol.com`) across system identity, GUI, and bilingual documentation.

### Changed
- **100% Invisible Zero-Emulator Everyday UX:**
  - Hid raw emulator icons (`86Box`, `DOSBox-X`, `Lutris`, `Bottles`) from Start Menu (`NoDisplay=true`), streamlined Game Hub tabs to `Game Library | Controllers | Save Backups` with power-user tools tucked cleanly behind `Advanced Compatibility...`, and wired silent double-click optical disc auto-mount & open (`unicore-cdemu load-open`).
  - Reordered Fragaria App Store Discover view to feature everyday consumer apps first (*Google Chrome, LibreOffice, VLC, GIMP, Steam, OBS Studio*).
- **100% Trademark-Clean Sovereign Terminology:**
  - Scrubbed all third-party OS and app store trademark references across UI labels, comments, menus, and handbooks.

---

## [2.2.0] — Google Chrome & Ultimate Retro PC Gaming Suite Edition

### Added
- **Google Chrome & Pre-Installed Native Wayland Chromium (`x86_64` & `aarch64`):**
  - Completely removed Firefox across OS wrappers, Store, OOBE, desktop entries, and documentation.
  - Pre-installed native Wayland `chromium` offline out-of-the-box alongside `/usr/bin/google-chrome` smart launcher and 1-click Official Google Chrome (`com.google.Chrome` Wayland) Flatpak integration in App Store & OOBE.
- **Native CDEmu Virtual Optical CD-ROM (`vhba.ko`, `libmirage`, `cdemu-daemon`, `cdemu-client`, `libao-pulse` — `0 MB` Idle RAM):**
  - Compiled directly against Alpine 3.22 `linux-edge 6.15` on both `x86_64` and `aarch64` with genuine SCSI `/dev/sr0` virtual optical drives and Red Book CD-DA background music support for classic PC games (*7th Legion*, *Jane's*, *MechWarrior 2*).
  - Supports `.bin/.cue`, `.mdf/.mds`, `.nrg`, `.ccd/.img`, `.cdi`, `.iso`, `.toc` via PCManFM right-click Mount/Eject actions, `/usr/libexec/unicore-cdemu`, and the graphical **Game Hub → Retro PC & CD-ROM (`--retro-suite`)** panel; daemon stops automatically when ejected (`0 MB` idle RAM).
- **86Box + Official `v6.0` Hardware ROM Pack + Win98 SE 3dfx VM Template:**
  - Embedded official `86Box/roms v6.0` offline inside `/usr/share/86Box/roms` plus pre-tuned `win98se-3dfx/86box.cfg` (Pentium II 350 MHz, 128 MB RAM, **3dfx Voodoo3 3000 AGP**, **Sound Blaster 16**, sparse 4 GB IDE disk persisted in `~/RetroPC/Win98SE`) and 1-click attachment for the user's own legal Windows 98 SE `.iso`.
- **DOSBox-X (3dfx Glide), Lutris & Bottles Suite (`--retro-suite`):**
  - Pre-tuned `dosbox-x-3dfx.conf` (Pentium MMX + 3dfx Voodoo Glide for *EF2000*, *Archimedean Dynasty*, *MechWarrior 2*), Start Menu & Store entries, and automatic Flatpak `--filesystem=/usr/share/86Box/roms:ro --filesystem=/media/unicore:ro --device=all` overrides so Lutris, Bottles, 86Box, and DOSBox-X immediately see CDEmu mounted discs and built-in ROMs.

---

## [2.1.0] — Authentic Windows 11 Desktop Redesign & 30 FPS Animated Boot Splash Edition

### Added
- **30 FPS Animated Boot Logo Splash (`core/bootsplash/unicore-bootsplash.c`, `/usr/sbin/unicore-bootsplash`, `~35 KB` static musl binary, `0 MB` idle after boot):**
  - Pure black (`#000000`) framebuffer splash featuring an anti-aliased glowing 4-pane crystalline UniCore emblem with subtle breathing pulse, authentic Windows 11 6-dot cubic-eased orbiting loading ring at 30 FPS, and crisp `"UNICORE OS"` wordmark.
  - Seamless handoff across GRUB (`insmod all_video`, `set gfxmode=auto`, `set gfxpayload=keep`, `quiet loglevel=3 vt.global_cursor_default=0`), Stage-1 `initramfs` (bundled `simpledrm` + `fbcon`), Stage-2 OpenRC (`unicore-bootsplash-ctl`), and clean `SIGTERM` exit right before `labwc` Wayland starts (`0 MB` idle RAM).
  - Includes `--render-ppm <path> --frame <n>` headless verification mode tested in both CI and Gate 1 Cloud QEMU QA (`desktop_v210_bootsplash.png`).

### Changed
- **Authentic Full-Width Windows 11 Taskbar (`Waybar` + 10 Themes):**
  - Edge-to-edge full-width docked taskbar by default for `win11` presets (`midnight`, `daylight`, `aurora`, `dracula`, `emerald`), eliminating double-margin clipping on `1366×768` and `1280×800` monitors.
  - Upgraded UI/Waybar/GTK/Fuzzel/Mako font stack to `"Carlito", "Liberation Sans"` fixing wide-spaced monospace/fullwidth digits (`1 5 : 4 9` / `8 4 %`).
  - Clean 3-zone layout: left Control Panel icon, centered transparent hover-only Start + Search + Explorer + Browser + Store + icon-first `{icon}` `wlr/taskbar` with short bottom active accent bar, compact right icon-only Wi-Fi/Volume/Battery/Quick-Settings cluster + 2-line clock + Show Desktop sliver.
- **Frameless Windows 11 Start Menu (`--start-menu`) & Quick Settings (`--quick-settings`):**
  - Rendered frameless (`no-frame` + `labwc` `serverDecoration="no" skipTaskbar="yes"`), anchored bottom-center / bottom-right right above the taskbar.
  - Start Menu redesigned to authentic Windows 11 flow: single search pill, 6×2 borderless Pinned icon grid + `"All apps >"` toggle, 2×3 borderless Recommended quick-access grid, clean single-column alphabetical All Apps view, and sleek user + Power footer bar.
  - Filtered noisy upstream `.desktop` utilities (`About Xfce`, `avahi-*`, `lstopo`, `xterm`, `pcmanfm-desktop-pref`) out of Start Menu discovery.
- **Clean Windows 11 Desktop Right-Click Menu & Left-Sidebar Main Center:**
  - Streamlined desktop context menu into 9 crisp items with `New ▸` (`Folder`, `Text Document`) and `System & Tools ▸` submenus + `menu.width.min: 230` / `menu.width.max: 340` in all 10 Openbox `themerc` files so zero menu labels truncate.
  - Replaced cramped top horizontal pill bar in main `unicore-center` (`980×610`) with a Windows 11 Settings-style Left Navigation Sidebar (`178px`) + high-contrast `+ Classic Game` button (`#2563eb` with crisp white text) and clean post-OOBE desktop boot (no unwanted auto-opening Center window).

---

## [2.0.0] — Sovereign Desktop Edition & Industry-Standard Documentation Suite

### Added
- **Complete Industry-Standard Documentation Suite (`docs/`):**
  - Documentation Portal ([`docs/README.md`](docs/README.md))
  - System Architecture Specification with Mermaid diagrams ([`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md))
  - Security Architecture & Formal Threat Model ([`docs/SECURITY.md`](docs/SECURITY.md))
  - Administration & Operations Guide + Troubleshooting Runbook ([`docs/ADMIN_AND_OPERATIONS.md`](docs/ADMIN_AND_OPERATIONS.md))
  - Developer & QA Engineering Guide ([`docs/DEVELOPER_GUIDE.md`](docs/DEVELOPER_GUIDE.md))
  - Hardware Compatibility Matrix ([`docs/HARDWARE_COMPATIBILITY.md`](docs/HARDWARE_COMPATIBILITY.md))
  - Complete End-User Manuals in English ([`docs/USER_MANUAL_EN.md`](docs/USER_MANUAL_EN.md)) and Bahasa Melayu ([`docs/USER_MANUAL_MS.md`](docs/USER_MANUAL_MS.md))
  - Semantic Release History ([`CHANGELOG.md`](CHANGELOG.md))
- Refreshed offline built-in User Guide (`docs/user-guide.md` / `unicore-center --help-guide`) for `v2.0.0`.

### Changed
- Polished `AegisTunnel VPN` (`--vpn`) footer button spacing and header subtitle so all controls fit cleanly at `1280×800` without edge clipping or ellipsis.
- Polished `ResonanceFX Equalizer` (`--equalizer`) spatial effects switch widths and ComboBox spacing so zero labels touch or elide.
- Updated OS release metadata, OTA manifests, and automated Cloud QEMU QA matrix to `2.0.0`.

### Fixed
- Fixed use-after-`dlclose` string dereference in `core/resonance-fx/src/resonance_test.cpp` so C++17 LADSPA self-test passes cleanly on both glibc and musl hosts.

---

## [1.6.0] — Native AegisTunnel PQ-VPN & ResonanceFX PipeWire DSP Edition

### Added
- **Embedded Native AegisTunnel VPN (`core/aegis-proto`, `core/aegis-vpn`, `/usr/bin/unicore-aegis-vpn`, `--vpn`):** Pure-Rust static musl WireGuard engine with AmneziaWG Anti-DPI obfuscation, REALITY TLS 1.3 TCP/443 stealth failover (Happy Eyeballs), Hybrid Post-Quantum `X25519 + ML-KEM-768` live key rotation (`SIGHUP`), Local DNS Ad/Tracker Sinkhole, and Zero-Drop Handover — `0 MB` idle RAM when disconnected.
- **Embedded Native ResonanceFX PipeWire Equalizer & Spatial DSP (`core/resonance-fx`, `/usr/lib/ladspa/libunicore_resonance_fx.so`, `--equalizer`):** Pure C++17 header-free LADSPA 1.1 PipeWire filter-chain studio featuring 10-band coupled Graphic EQ, Pure Bass, Silky Clarity, 3D Surround, Binaural / 8D Orbit, Analog Tube Warmth, UPOLA FFT Convolver IR, Schroeder Reverb, Stereo Chorus/Delay, Loudness, and 7 1-click acoustic presets — `0 MB` idle RAM when off.
- Live Gate 1 QEMU QA end-to-end verification of `aegis0` TUN start/PQ-rotate/stop, `unicore_resonance_fx_sink` PipeWire start/stop, and 2 new Wayland screenshots (20 total).

### Changed
- Upgraded Control Panel (`--control-panel`) from 4-column narrow tiles to a wide 2×5 (10-card) horizontal layout eliminating text elision and adding 1-click AegisTunnel VPN & ResonanceFX Equalizer launch cards.

### Fixed
- Filtered virtual `/dev/fd*` floppy devices from `unicore-storage` (`Storage Manager`).
- Added Windows SDK & MSVC `INCLUDE` path detection to `scripts/cargo-dev.ps1` and `musl-tools` (`musl-gcc`) support in CI & Release workflows.

---

## [1.5.0] — Global Control Panel, International Localization & Sovereign Desktop Edition

### Added
- **Unified Global Control Panel (`--control-panel`), Device Manager (`--devmgr`) & Storage Manager (`--storage`)** with live hardware category inspection, S.M.A.R.T. checks, safe USB unmount, and temp cache cleaner (`0 MB` idle).
- **12 International Languages, 21 Global Keyboard Layouts & 32 World Timezones (`--region`):** Automatic `us,<layout>` + `Alt+Shift` switching for non-Latin scripts (`ru`, `ar`, `jp`, `kr`, `cn`, `th`), bundled `font-noto-arabic` + `font-wqy-zenhei`, Dvorak/Colemak layouts, and 24h/12h Waybar clock format.
- **Multi-Monitor, Screen Rotation (`0°/90°/180°/270°`), DDC/CI Brightness & Live SANE Scanner Detection.**
- **Desktop & Computer Explorer Right-Click Context Menus** (`unicore-desktop-action` + PCManFM actions for Open Terminal, Copy Path, Print File, Extract/Compress, Run in Sandbox).
- **Simplified 5-Card 1-Click Legacy Game Auto-Tune (`--retro-game`)** with collapsible Advanced Hardware Tuning.

### Changed
- Cleaned third-party OS/store brand terminology across desktop menus, settings, and guides in favor of sovereign UniCore OS terminology.

---

## [1.4.0] – [1.4.3] — Mobile Device Certification, Open App Market & Full Persona Audit

### Added
- 1-click **Device GSF Certification Helper (`uniload android gsf-id`)** and **Open App Market (`uniload android install-aurora`)** inside `unicore-center --tab system`.
- Full automated Human & Machine Persona QA simulation inside Gate 1 (web browsing/HTTPS MIME, HTTP download, music & video streaming, Wine/DOSBox gaming, on-demand CUPS printing + Gutenprint, live 2-click Start Menu toggle).

---

## [1.3.0] – [1.3.1] — 10-Theme Desktop Environment Studio

### Added
- 10 complete cohesive desktop environments (`Midnight`, `Daylight`, `Aurora`, `Nordic`, `Dracula`, `Emerald`, `Sunset`, `Sakura`, `Cyberpunk`, `Retro Classic 98`) synchronized across 8 desktop layers (`swaybg`, `waybar`, `labwc`, GTK3/Papirus, `fuzzel`, `foot`, `mako`, and Slint `UiTheme`).

---

## [1.2.0] – [1.2.1] — Universal Hardware & NVIDIA Edition

### Added
- Upgraded base to **Alpine Linux 3.22 + Linux Kernel 6.15 + Mesa 25.1 + Wine 10.7**.
- Native open-source **NVIDIA NVK Vulkan 1.4 (`mesa-vulkan-nouveau`)** + **Open GSP Firmware (`NvGspRm=1`)** + **Hybrid Discrete GPU (`DRI_PRIME=1`)** toggle.
- Early `intel-ucode` + `amd-ucode` CPU microcode, Stage-1 I2C/USB-C initramfs drivers, `pipewire-alsa`, `wireless-regdb`, `bluez-firmware`, `gutenprint`, `btrfs-progs`, `xfsprogs`, `ddcutil`, `bolt`, `nvme-cli`, `v4l-utils`, `libcamera`, and `60-unicore-hardware.conf` Wi-Fi/HDA stability rules.

---

## [1.1.0] — Family Safety & 1-Click Web Apps (PWA)

### Added
- 1-click **Web Apps (PWA)** installer (`--webapps`) with isolated browser profiles (`0 MB` idle).
- **Family Safety & Parental Controls (`--parental`):** Family Safe DNS (`1.1.1.3`/`1.1.1.2`), screen-time limits, bedtime curfew, and per-app blocklist.

---

## [1.0.0] — Production Daily Driver & Zero-Trust Hardening

### Added
- Live **Zero-Trust Security Audit** (`unicore-security-audit` / `uniload security-audit`) enforcing `bwrap` hardening (`--cap-drop ALL --unshare-uts --unshare-ipc`), `0600` credentials, `umask 077` `mktemp`, mandatory Ed25519 OTA signatures, and verified `0 MB`-idle heavy services.
- **Health-Gated A/B OTA Auto-Rollback (`unicore-boot-health`)** and offline bilingual User Guide (`--help-guide`).

---

## [0.1.0] – [0.9.0] — Foundation Releases

- **v0.9.0:** Unified Game Hub (`--games`), pure-Rust `uinput` Gamepad → Keyboard/Mouse Mapper (`--gamepad`), Automatic Save Game Backups & Cloud Sync (`--saves`).
- **v0.8.0:** Phone Link (`KDE Connect` + `scrcpy`), 1-Click Cloud Drives (`rclone` VFS), Read-Only NTFS PC Data Migration Wizard, Hardware & Driver Manager + LVFS (`fwupd`).
- **v0.7.0:** Classic 98/XP/DOS Game Launcher (`cnc-ddraw`, `DXVK v2.4.1`, `VKD3D-Proton`, `OTVDM`, `DOSBox-Staging`), rootless `.iso` mount (`D:\`), smart post-install `.exe` scanner & crash auto-repair.
- **v0.6.0–v0.6.1:** Native Graphical Start Menu, Emoji Picker, Desktop layouts, Papirus icons, USB auto-mount (`udiskie`), translucent OSD (`wob`), 4-step OOBE wizard.
- **v0.5.0:** Branded framebuffer boot splash, GUI Screenshot & MP4 Recorder (`grim`/`slurp`/`wf-recorder`), SMB/SFTP/WebDAV/MTP/AFC mounts, PipeWire Bluetooth audio, bilingual EN/BM, Accessibility pack.
- **v0.1.0–v0.4.0:** Immutable A/B SquashFS + OverlayFS + LUKS2 installer, Non-Destructive Dual-Boot, GRUB Recovery, Universal App Store + on-demand Flatpak + GE-Proton, Multi-Provider AI Copilot, Podman DevBoxes, `nftables` firewall, Ed25519 OTA, UEFI Secure Boot (`shim` + MOK), and ARM64 (`aarch64`) + `Box64`/`Wine WoW64` support.

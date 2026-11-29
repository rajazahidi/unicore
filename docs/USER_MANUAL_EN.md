# UniCore OS `v4.2.0` — Official User Manual (English)

> **Developer & Architect:** Raja Zahidi bin Raja Abdullah (`rajazahidi@aol.com`)

Welcome to **UniCore OS `v4.2.0`** — an original, fast, zero-bloat universal desktop operating system crafted for effortless everyday usability with real clickable Desktop Icons (`UniCore-Icons`), 15 HD Wallpapers, 15 Animated Screensavers, a full A/B System Update Center (`--update`), bank-grade privacy, native Post-Quantum VPN, studio-grade audio Equalizer, and invisible automatic execution for desktop apps (`.exe`/`.msi`/`.com`/`.bat`), optical game discs (`.iso`/`.cue`/`.bin`/`.mds`/`.nrg`), Web Apps, and Mobile (`.apk`) applications.

---

## 1. Getting Around Your Desktop

### 1.1 Desktop Icons, Start Menu, Taskbar & Right-Click Menus
- **Clickable Desktop Icons (`~/Desktop`):** Real desktop shortcuts (*This PC, Google Chrome, App Store, Game Hub, UniCore Center, Trash*) plus any folder, document, or app shortcut you create — styled with bespoke `UniCore-Icons` luxury vectors. Double-click to open, right-click for quick actions (*Open, Copy Path, Move to Trash*).
- **Start Menu (`Super` / Meta key or bottom golden solar eclipse icon):** Instant search across all apps, 12 pinned everyday apps, 6 recommended quick tools, *All apps >* alphabetical list, personal folder shortcuts, Emoji Picker, and Power menu.
- **Taskbar:** Displays Control Panel icon, centered Start + Search + Files + Google Chrome + App Store + open window icons, Quick Settings cluster, Clock (24h or 12h), and Show Desktop sliver.
- **Desktop Right-Click Menu:** Right-click any empty desktop space for **New Folder**, **New Text Document**, **Wallpapers & Screensavers**, **Display Settings**, **Control Panel**, **UniCore OS Update**, **About UniCore OS**, **Refresh Desktop**, or **Open Terminal**.
- **Computer Explorer (`Super + E`):** Browse local folders (*Documents, Downloads, Pictures, Music, Videos*), internal drives, USB sticks (auto-mounted plug-and-play), and `~/Cloud` drives. Right-click any file or folder to **Open Terminal Here**, **Copy Path**, **Print File**, **Extract Here / Compress to ZIP**, or **Run in Sandbox**.

### 1.2 Essential Keyboard Shortcuts
| Shortcut | Action |
| :--- | :--- |
| `Super` (Meta) | Toggle UniCore Start Menu |
| `Super + E` | Open Computer Explorer |
| `Super + A` | Open AI Copilot |
| `Super + .` | Open Emoji Picker |
| `Super + V` | Open Clipboard History |
| `Super + L` | Lock Screen (password-gated obsidian/emerald lock) |
| `PrintScreen` | Open Screen Capture & MP4 Recorder |
| `Ctrl + Shift + Esc` | Open Task Manager |
| `Alt + Shift` | Switch active non-Latin / US keyboard script |
| `Alt + Tab` | Switch between open windows |

---

## 2. UniCore Control Panel (`--control-panel`)

Open **Start Menu → Control Panel** for a clean 2×5 unified hub covering every system setting:

1. **Wi-Fi & Network:** Connect to Wi-Fi/Ethernet, manage saved networks, mount SMB/SFTP/WebDAV network shares, and configure WireGuard/OpenVPN profiles.
2. **Audio & Bluetooth:** Adjust PipeWire volume/microphone, switch speakers/headphones/Bluetooth A2DP profiles, or launch **ResonanceFX Equalizer**.
3. **Display & Style:** Configure single or multi-monitor layouts (`Left Of`, `Right Of`, `Mirror`), resolution, scaling, screen rotation (`0°/90°/180°/270°`), Night Light, laptop & external DDC/CI monitor brightness, taskbar layout, and **10 Desktop Themes**.
4. **Region, Language & Keyboard (`--region`):**
   - **12 International Languages:** English, Bahasa Melayu, Bahasa Indonesia, Simplified Chinese, Japanese, Korean, Arabic, Spanish, French, German, Portuguese, and Russian.
   - **21 Global Keyboard Layouts:** Including QWERTY, AZERTY, QWERTZ, Dvorak, Colemak, Arabic, Russian, Japanese, Korean, Chinese, Thai, and Vietnamese (non-Latin keyboards automatically pair with US English — press `Alt + Shift` anytime to switch!).
   - **32 World Timezones & 24h/12h Clock Format.**
5. **UniCore Device Manager (`--devmgr`):** Live categorized hardware tree showing CPU, GPU, Network, Audio, Camera, Storage, USB, Bluetooth, Input HID, and SANE Scanners with active kernel drivers.
6. **UniCore Storage Manager (`--storage`):** Inspect drives and partitions, check S.M.A.R.T. health, safely unmount USB drives, and clean temporary cache files.
7. **Printers & Scanners:** Start on-demand CUPS printing (`0 MB` idle when off), discover USB/Wi-Fi printers (IPP Everywhere + Gutenprint), add/remove queues, and detect live SANE document scanners (`Simple Scan`).
8. **Security & Backup:** Switch Firewall (`Home/LAN` vs `Public Wi-Fi`), manage user accounts, create AES-256 encrypted `/data` backups, or launch **AegisTunnel VPN**.
9. **AegisTunnel VPN (`--vpn`):** Native Post-Quantum & Anti-DPI VPN studio.
10. **ResonanceFX Equalizer (`--equalizer`):** Native PipeWire 10-band equalizer & spatial audio studio.

---

## 3. Native AegisTunnel VPN (`--vpn`)

UniCore OS embeds the pure-Rust **AegisTunnel VPN** engine natively at **`0 MB` idle RAM** when disconnected:
- **Setup:** Open **Control Panel → AegisTunnel VPN**, click **Generate Keypair** (keys are saved strictly `chmod 0600`), enter your Server Endpoint and Peer Public Key (or test immediately using **Local Loopback Test Mode**), and click **Connect AegisTunnel**.
- **Anti-DPI & Stealth Transport:** Choose **Auto Happy Eyeballs (UDP + REALITY Fallback)** to start on high-speed AmneziaWG-obfuscated UDP and automatically fail over to **REALITY TLS 1.3 TCP/443** if a network blocks VPN traffic.
- **Hybrid Post-Quantum Security:** Keep **Hybrid PQ ML-KEM-768** enabled and click **Rotate PQ Key** anytime while connected to refresh your post-quantum session key without dropping your connection.
- **Local DNS Sinkhole:** Blocks known ad and tracker domains directly inside the tunnel.

---

## 4. Native ResonanceFX PipeWire Equalizer (`--equalizer`)

Transform speakers or headphones with the built-in C++17 **ResonanceFX Audio DSP Studio** (`0 MB` idle RAM when off):
1. Open **Control Panel → ResonanceFX Equalizer** and click **Enable PipeWire DSP**.
2. Choose one of **7 1-Click Acoustic Presets**: *Flat Reference*, *Pure Bass Boost*, *Vocal & Podcast Studio*, *Cinema 3D Surround*, *Hi-Fi Warm Tube*, *Gaming Footsteps*, or *8D Spatial Orbit Live*.
3. Fine-tune the **10-Band Graphic Equalizer (31 Hz–16 kHz)**, Preamp, **Pure Bass**, **Silky Clarity**, **3D Surround**, **Tube Warmth**, **Binaural / 8D Orbit**, **UPOLA Convolver IR**, **Schroeder Reverb**, **Stereo Chorus**, **Stereo Delay**, and **Loudness**, then click **Apply Live to PipeWire** for instant glitch-free updates.
4. Click **Disable PipeWire DSP (0 MB)** anytime to unload the filter completely.

---

## 5. Apps, Web Apps, Mobile Subsystem & Classic PC Games

- **Google Chrome & Chromium Wayland:** Native Wayland `chromium` ships pre-installed offline out-of-the-box alongside `/usr/bin/google-chrome` and 1-click Official Google Chrome (`com.google.Chrome`) installation in **App Store** (zero Firefox).
- **Universal App Store (`Start Menu → App Store`):** Install verified Linux (Flatpak), Desktop PC, Productivity, Media, and Gaming apps in 1 click with full sandbox permissions control (Network, GPU, Documents, Camera, Microphone).
- **1-Click Web Apps (`--webapps`):** Turn everyday websites into clean standalone Start Menu apps with isolated browser profiles (`0 MB` idle RAM).
- **Mobile App Subsystem (`UniCore Center → System → Mobile Subsystem`):** Run `.apk` apps natively in multi-window mode via Waydroid (`0 MB` idle until launched), with 1-click **Device GSF Certification Helper** (`google.com/android/uncertified`) and **Open App Market (Aurora)** installation.
- **Virtual CD-ROM & Native Compatibility Engine (`Game Hub → Virtual CD & Engine...` / `--retro-suite`):**
  - **Built-In `uniload` Engine (`0 MB` idle):** Launches DOS (`DOSBox-Staging`), Classic Win32/98/XP (`Wine + DXVK/D8VK/cnc-ddraw/dgVoodoo2/nGlide`), Native Linux, `Box64` (ARM64), and Android (`Waydroid`) apps seamlessly without heavy external emulators.
  - **Native CDEmu (`vhba.ko` + `libmirage` + `cdemu`, `0 MB` idle):** Right-click any `.bin/.cue`, `.mdf/.mds`, `.nrg`, `.ccd`, or `.iso` in Computer Explorer (or use Game Hub) to mount genuine `/dev/sr0` virtual optical discs with full Red Book CD-DA background music for classics like *Jane's* and *7th Legion*.
- **Simplified Classic & Legacy PC Games (`Start Menu → Classic Games` / `--retro-game`):**
  1. Select any `.exe`, `.msi`, Game CD `.iso`, `.zip`/`.7z`, or game folder.
  2. Pick 1 of **5 plain-language Auto-Tune cards**: **Smart Auto**, **90s 2D Classic**, **2000s 3D Classic**, **Retro DOS / 16-Bit**, or **Ultra-Safe Legacy** (automatically locks 1 CPU core, caps 60 FPS, and uses a safe `800×600` window to prevent speed bugs & crashes on modern CPUs!).
  3. Open **Unified Game Hub (`--games`)** to launch all your games, configure USB/Bluetooth controllers (`--gamepad` with Keyboard/Mouse mapper), and back up saves automatically (`--saves`).

---

## 6. 15 Wallpapers & Screensavers, 10 Themes, Phone Link, Family Safety & OS Update Center

- **Personalization Studio (`--themes` / `--wallpapers` / `--screensavers`):** Switch 10 coordinated OS themes (*UniCore Midnight, UniCore Daylight, Aurora, Nordic, Dracula, Emerald, Sunset, Sakura, Cyberpunk, Retro Classic 98*), browse all **15 HD `1280×800` Wallpapers**, and configure **15 Live Animated Wayland Screensavers** with zero-hang idle safety and live preview.
- **Phone Link (`--phone`):** Sync phone notifications, SMS, shared clipboard, and wireless file sharing (KDE Connect, `0 MB` idle) plus USB/Wi-Fi screen mirroring (`scrcpy`).
- **Cloud Drives (`--cloud`):** Mount external cloud storage (OAuth/WebDAV/Nextcloud) directly into `~/Cloud`.
- **Safe PC Data Migration (`--migrate`):** Import Documents, Pictures, Music, Videos, Browser Bookmarks, and Fonts from existing NTFS drives mounted strictly **Read-Only**.
- **Family Safety & Parental Controls (`--parental`):** 1-click Family Safe DNS (`1.1.1.3`), daily screen-time limits, bedtime curfew, and per-app blocking.
- **Dedicated OS Update Center (`--update` / `System → OS Updates`):** Ed25519-signed zero-downtime A/B updates with live 5-stage progress streaming, `Stable`/`Beta` channel switcher, offline ISO updates, and automatic rollback if a boot health check ever fails.

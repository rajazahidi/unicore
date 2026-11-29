#!/usr/bin/env python3
"""UniCore OS Phase 20D & Phase 21 Automated Release QA Matrix.

Verifies the built hybrid ISO across:
  1. Legacy BIOS ISO boot + Phase 20D Personalization/Theme/Input + Wayland Light screenshot + Ed25519 signing E2E
  2. UEFI firmware ISO boot (EDK2 OVMF)
  3. Simulated 2005 Legacy PC (512 MB RAM, 1 vCPU, no SSE4.2/AVX, zram + lightweight shell + unicore-center --check)
  4. Host ISO SHA-256, manifest validity, and Windows USB helper dry-check
"""

import base64
import glob
import gzip
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time

REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
OUT_DIR = os.path.join(REPO_ROOT, "os-builder", "out")
ISO_PATH = os.path.join(OUT_DIR, "unicore-os-x86_64.iso")
VMLINUZ_PATH = os.path.join(OUT_DIR, "vmlinuz-x86_64")
INITRD_PATH = os.path.join(OUT_DIR, "initramfs-x86_64.img")
SHA_PATH = ISO_PATH + ".sha256"
MANIFEST_PATH = os.path.join(OUT_DIR, "unicore-manifest-x86_64.json")
if not os.path.isfile(MANIFEST_PATH):
    MANIFEST_PATH = os.path.join(OUT_DIR, "unicore-manifest.json")


def _find_first(candidates):
    for p in candidates:
        if p and os.path.isfile(p):
            return p
    return candidates[0] if candidates else ""


if os.name == "nt":
    OVMF_BIOS = r"C:\Program Files\qemu\share\edk2-x86_64-code.fd"
    OVMF_VARS = r"C:\Program Files\qemu\share\edk2-i386-vars.fd"
    QEMU_BIN = r"C:\Program Files\qemu\qemu-system-x86_64.exe"
    QEMU_IMG_BIN = r"C:\Program Files\qemu\qemu-img.exe"
    DEFAULT_ACCEL = "tcg"
else:
    OVMF_BIOS = _find_first([
        "/usr/share/OVMF/OVMF_CODE_4M.fd",
        "/usr/share/OVMF/OVMF_CODE.fd",
        "/usr/share/edk2/x64/OVMF_CODE.fd",
        "/usr/share/qemu/OVMF.fd",
    ])
    OVMF_VARS = _find_first([
        "/usr/share/OVMF/OVMF_VARS_4M.fd",
        "/usr/share/OVMF/OVMF_VARS.fd",
        "/usr/share/edk2/x64/OVMF_VARS.fd",
    ])
    QEMU_BIN = shutil.which("qemu-system-x86_64") or "/usr/bin/qemu-system-x86_64"
    QEMU_IMG_BIN = shutil.which("qemu-img") or "/usr/bin/qemu-img"
    DEFAULT_ACCEL = "kvm" if os.access("/dev/kvm", os.R_OK | os.W_OK) else "tcg"

SCREENSHOT_DIR = os.environ.get(
    "UNICORE_QA_SCREENSHOT_DIR",
    os.path.join(OUT_DIR, "qa-screenshots"),
)
SCREENSHOT_DEST = os.path.join(SCREENSHOT_DIR, "desktop_phase20d.png")


def read_expected_os_version():
    os_rel = os.path.join(REPO_ROOT, "os-builder", "overlay", "etc", "os-release")
    if os.path.isfile(os_rel):
        with open(os_rel, "r", encoding="utf-8") as f:
            for line in f:
                m = re.match(r'^VERSION_ID=["\']?([^"\'\r\n]+)["\']?$', line.strip())
                if m:
                    return m.group(1)
    return "0.2.1"


EXPECTED_OS_VERSION = read_expected_os_version()


class SerialHarness:
    def __init__(self, qemu_args, label):
        self.label = label
        self.proc = subprocess.Popen(
            [QEMU_BIN] + qemu_args,
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            bufsize=0,
        )
        self.buf = ""
        self.lock = threading.Lock()
        self.reader = threading.Thread(target=self._read_loop, daemon=True)
        self.reader.start()

    def _read_loop(self):
        while True:
            chunk = self.proc.stdout.read(1)
            if not chunk:
                break
            txt = chunk.decode("utf-8", errors="replace")
            with self.lock:
                self.buf += txt

    def get_buf(self):
        with self.lock:
            return self.buf

    def wait_for(self, marker, timeout_sec):
        deadline = time.time() + timeout_sec
        while time.time() < deadline:
            cur = self.get_buf()
            if marker in cur:
                return cur
            if self.proc.poll() is not None:
                raise RuntimeError(f"[{self.label}] QEMU exited early while waiting for {marker!r}:\n{cur[-1500:]}")
            time.sleep(0.25)
        tail = self.get_buf()[-2000:]
        raise TimeoutError(f"[{self.label}] Timed out after {timeout_sec}s waiting for {marker!r}. Tail:\n{tail}")

    def send_raw(self, cmd_str):
        data = cmd_str.encode("utf-8")
        for i in range(0, len(data), 4):
            self.proc.stdin.write(data[i : i + 4])
            self.proc.stdin.flush()
            time.sleep(0.015)

    def send_script_b64(self, sh_script, remote_path="/tmp/qa_gate.sh"):
        compressed = gzip.compress(sh_script.encode("utf-8"))
        b64 = base64.b64encode(compressed).decode("ascii")
        lines = [
            f"cat <<'EOF_B64' | base64 -d | gunzip > {remote_path}",
        ]
        for i in range(0, len(b64), 72):
            lines.append(b64[i : i + 72])
        lines.append("EOF_B64")
        lines.append(f"chmod +x {remote_path} && sh {remote_path}")
        for line in lines:
            self.send_raw(line + "\n")
            time.sleep(0.04)

    def close(self):
        try:
            self.send_raw("\npoweroff -f || true\n")
            time.sleep(0.5)
        except Exception:
            pass
        if self.proc.poll() is None:
            self.proc.terminate()
            try:
                self.proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                self.proc.kill()
                self.proc.wait()


def boot_prompt_markers():
    # Alpine / BusyBox root getty prompt
    return ["unicore:~#", "~ # "]


def wait_for_shell(harness, timeout_sec):
    deadline = time.time() + timeout_sec
    last_len = 0
    sent_enter = False
    while time.time() < deadline:
        cur = harness.get_buf()
        if any(m in cur for m in boot_prompt_markers()):
            # Send a newline and confirm fresh prompt
            harness.send_raw("\necho ===SHELL_READY===\n")
            harness.wait_for("\n===SHELL_READY===", 20)
            return
        if not sent_enter and "localhost login:" in cur:
            harness.send_raw("root\n")
            sent_enter = True
        if harness.proc.poll() is not None:
            raise RuntimeError(f"[{harness.label}] QEMU exited before shell:\n{cur[-1500:]}")
        if len(cur) != last_len:
            last_len = len(cur)
        time.sleep(0.4)
    raise TimeoutError(f"[{harness.label}] Timed out waiting for Linux shell prompt:\n{harness.get_buf()[-2000:]}")


def gate1_bios_phase20d_and_ed25519():
    print("\n=== GATE 1: Legacy BIOS ISO + Phase 20D Personalization + Light Wayland UI + Ed25519 E2E ===")
    h = SerialHarness(
        [
            "-name", "UniCore-QA-BIOS-20D",
            "-m", "3072",
            "-smp", "2",
            "-cpu", "host" if DEFAULT_ACCEL == "kvm" else "qemu64,+sse4.2,+avx",
            "-accel", DEFAULT_ACCEL,
            "-vga", "std",
            "-cdrom", ISO_PATH,
            "-boot", "d",
            "-display", "none",
            "-serial", "stdio",
            "-monitor", "none",
            "-no-reboot",
        ],
        "Gate1-BIOS-20D",
    )
    try:
        wait_for_shell(h, 240)
        script = r"""#!/bin/sh
set -eu

echo "[1/5] Checking v__EXPECTED_OS_VERSION__ boot mode, wallpapers, Light theme & Phase 23/24/25 tools..."
. /mnt/unicore-boot.env
[ "${UNICORE_BOOT_MODE}" = "live" ] || { echo "Expected live boot mode, got ${UNICORE_BOOT_MODE}"; exit 1; }
grep -q 'VERSION_ID="__EXPECTED_OS_VERSION__"' /etc/os-release
uname -r
test -f /usr/share/unicore/wallpaper.png
test -f /usr/share/unicore/wallpaper-aurora.png
test -f /usr/share/unicore/wallpaper-light.png
test -f /usr/share/themes/UniCore-Light/openbox-3/themerc
test -f /usr/share/unicore/themes/waybar-light.css
test -f /usr/share/unicore/themes/fuzzel-light.ini
test -x /usr/libexec/unicore-personalize
test -x /usr/libexec/unicore-users
test -x /usr/libexec/unicore-power
test -x /usr/libexec/unicore-smart
test -x /usr/libexec/unicore-devbox
test -x /usr/libexec/unicore-ai
git --version
python3 --version
jq --version
podman --version
command -v swayidle
command -v smartctl
/usr/libexec/unicore-power status | grep -q '^profile=balanced$'
/usr/libexec/unicore-smart health | grep -q '^device='
/usr/libexec/unicore-users list | grep -q '^unicore'
/usr/libexec/unicore-devbox status | grep -q '^projects_dir=/data/dev/projects$'
/usr/libexec/unicore-ai status | grep -q '^endpoint=http://127.0.0.1:11434$'
modinfo ath9k forcedeth nouveau sata_nv snd_hda_intel >/dev/null
echo "Checking v0.3.0-v0.4.0 Secure Boot MOK, Auto-OTA, Browser Manager, Win32 Diagnoser, Flatpak, GE-Proton, TLP, Papirus, Gamepads & AI Copilot..."
test -f /etc/unicore/update.pub
test -f /etc/unicore/mok.der
grep -q 'unicore-manifest-x86_64.json' /etc/unicore/update.conf
grep -q '^AUTO_CHECK=1' /etc/unicore/update.conf
grep -q '^REQUIRE_SIGNATURE=1' /etc/unicore/update.conf
test -x /usr/libexec/unicore-update-check
test -x /usr/libexec/unicore-secureboot
test -x /usr/libexec/unicore-browser-mgr
test -x /usr/bin/unicore-browser
test -x /usr/libexec/unicore-flatpak
test -x /usr/libexec/unicore-proton
test -f /etc/udev/rules.d/60-unicore-gamepads.rules
test -d /usr/share/icons/Papirus-Dark
test -f /usr/share/file-manager/actions/unicore-open-sandbox.desktop
command -v flatpak
command -v tlp
command -v swaylock
/usr/libexec/unicore-secureboot status | grep -q '^mok_cert=1$'
/usr/libexec/unicore-secureboot status | grep -q '^shim_bundled=1$'
/usr/libexec/unicore-browser-mgr status | grep -q '^default_browser=chromium$'
/usr/libexec/unicore-flatpak status | grep -q '^installed=1$'
/usr/libexec/unicore-proton status | grep -q '^dir=/data/gaming/proton-ge$'
/usr/libexec/unicore-ai status | grep -q '^provider=ollama$'
/usr/libexec/unicore-ai context | grep -q 'UniCore OS Live Read-Only System Diagnostics'
echo "Checking v0.5.0 Boot Splash, Capture/Recorder, DND Notify, Network Drives, PipeWire BlueZ, Avahi & Accessibility..."
test -s /usr/share/unicore/splash.ppm
test -f /usr/share/unicore/splash.ini
test -x /usr/libexec/unicore-capture
test -x /usr/libexec/unicore-notify
test -x /usr/libexec/unicore-shares
test -x /usr/libexec/unicore-a11y
command -v wf-recorder
command -v espeak-ng
command -v sshfs
test -d /usr/lib/spa-0.2/bluez5
test -e /usr/libexec/gvfs/gvfsd-smb || test -e /usr/libexec/gvfsd-smb || test -e /usr/lib/gvfs/gvfsd-smb
/usr/libexec/unicore-capture status | grep -q '^wf_recorder=1$'
/usr/libexec/unicore-capture waybar-status | grep -q '"class":"idle"'
/usr/libexec/unicore-notify status | grep -q '^dnd='
/usr/libexec/unicore-a11y status | grep -q '^tts_available=1$'
echo "Checking v0.6.0 Everyday Desktop Polish (Desktop Menu, OSD, USB Auto-Mount, Thumbnails, Archives, Metric Fonts)..."
test -f /etc/xdg/labwc/menu.xml
test -f /etc/xdg/udiskie/config.yml
test -f /etc/fonts/local.conf
test -x /usr/libexec/unicore-osd
test -f /usr/share/file-manager/actions/unicore-archive-extract.desktop
test -f /usr/share/file-manager/actions/unicore-archive-compress.desktop
command -v udiskie
command -v wob
command -v wtype
command -v ffmpegthumbnailer
command -v xarchiver
/usr/libexec/unicore-osd status | grep -q '^wob=1$'
echo "Checking v0.7.0 Classic 98/XP Gaming Edition (Retro Media Helper, CD .iso Handler, taskset, archivemount, Classic Crash Diag)..."
test -x /usr/libexec/unicore-retro-media
test -f /usr/share/applications/unicore-retro-iso.desktop
test -f /usr/share/file-manager/actions/unicore-retro-import.desktop
command -v taskset
command -v archivemount
command -v bsdtar
/usr/libexec/unicore-retro-media status | grep -q '^taskset=1$'
/usr/libexec/unicore-retro-media status | grep -q '^archivemount=1$'
echo "Checking v0.8.0 Ecosystem, Phone Link (KDE Connect + scrcpy), Cloud Drives, Windows Migration & Hardware Drivers..."
test -x /usr/libexec/unicore-phone
test -x /usr/libexec/unicore-cloud
test -x /usr/libexec/unicore-migrate
test -x /usr/libexec/unicore-hw-mgr
command -v kdeconnect-cli
command -v scrcpy
command -v adb
command -v lsusb
command -v fwupdmgr
grep -q '1714-1764' /usr/libexec/unicore-firewall
/usr/libexec/unicore-phone status | grep -q '^kdeconnect_installed=1$'
/usr/libexec/unicore-phone status | grep -q '^scrcpy_installed=1$'
/usr/libexec/unicore-cloud status | grep -q '^rclone_installed=1$'
/usr/libexec/unicore-hw-mgr status | grep -q '^fwupd_available=1$'
echo "Checking v0.9.0 Unified Game Hub, Gamepad uinput Mapper & Save Cloud Backup..."
test -x /usr/libexec/unicore-gamepad
test -x /usr/libexec/unicore-gamesave
command -v evtest
uniload gamepad-map --profile wasd_mouse --dry-run | grep -q '"profile": "wasd_mouse"'
/usr/libexec/unicore-gamepad status | grep -q '^evtest_available=1$'
/usr/libexec/unicore-gamesave status | grep -q '^backup_dir='
echo "Checking v1.0.0 Zero-Trust Security Audit, 0-MB-Idle Gate & Health-Gated A/B Boot Check..."
test -x /usr/libexec/unicore-security-audit
test -x /usr/libexec/unicore-boot-health
uniload security-audit | grep -q '"all_passed": true'
/usr/libexec/unicore-security-audit check > /tmp/unicore_sec_audit.txt
cat /tmp/unicore_sec_audit.txt
grep -q '^status=PASS$' /tmp/unicore_sec_audit.txt
grep -q '^doas_conf_locked=1$' /tmp/unicore_sec_audit.txt
grep -q '^ota_signature_enforced=1$' /tmp/unicore_sec_audit.txt
grep -q '^libexec_perms_ok=1$' /tmp/unicore_sec_audit.txt
grep -q '^credentials_0600=1$' /tmp/unicore_sec_audit.txt
grep -q '^bwrap_available=1$' /tmp/unicore_sec_audit.txt
grep -q '^firewall_ready=1$' /tmp/unicore_sec_audit.txt
grep -q '^idle_heavy_count=0$' /tmp/unicore_sec_audit.txt
rm -f /tmp/unicore_sec_audit.txt
/usr/libexec/unicore-boot-health --dry-run | grep -q '^health_status=HEALTHY$'
echo "Checking v1.1.0 1-Click Web Apps (PWA) & Family Parental Controls..."
test -x /usr/libexec/unicore-webapps
test -x /usr/libexec/unicore-parental
/usr/libexec/unicore-webapps status | grep -q '^installed_count=0$'
/usr/libexec/unicore-parental status | grep -q '^enabled=0$'
su -s /bin/sh unicore -c '
    export HOME=/home/unicore
    /usr/libexec/unicore-webapps install qatest "QA WebApp" https://example.com internet QA "#0284c7" | grep -q "^installed=qatest$"
    test -f /home/unicore/.local/share/applications/unicore-webapp-qatest.desktop
    /usr/libexec/unicore-webapps remove qatest | grep -q "^removed=qatest$"
    test ! -f /home/unicore/.local/share/applications/unicore-webapp-qatest.desktop
'
echo "Checking v1.2.1 Universal Hardware & NVIDIA Edition (Alpine 3.22, Kernel 6.15, NVK Vulkan 1.4, GSP, ucode, zero missing firmware, pipewire-alsa & laptop tools)..."
test -f /etc/modprobe.d/60-unicore-hardware.conf
grep -q 'NvGspRm=1' /etc/modprobe.d/60-unicore-hardware.conf
grep -q 'rtw89_core' /etc/modprobe.d/60-unicore-hardware.conf
test -d /lib/firmware/qca
test -f /lib/firmware/regulatory.db -o -f /usr/lib/firmware/regulatory.db
test -f /boot/intel-ucode.img
test -f /boot/amd-ucode.img
/usr/libexec/unicore-hw-mgr status | grep -q '^nvk_installed=1$'
/usr/libexec/unicore-hw-mgr status | grep -q '^nvidia_gsp=on$'
/usr/libexec/unicore-hw-mgr status | grep -q '^ddc_available=1$'
/usr/libexec/unicore-hw-mgr status | grep -q '^thunderbolt_available=1$'
/usr/libexec/unicore-hw-mgr status | grep -q '^missing_firmware=none$'
ls /etc/alsa/conf.d/*pipewire* /usr/share/alsa/alsa.conf.d/*pipewire* >/dev/null 2>&1
command -v sensors
command -v ddcutil
command -v v4l2-ctl
command -v boltctl
command -v nvme
command -v dmidecode
command -v ethtool
command -v amixer
command -v vainfo
command -v b43-fwcutter
command -v btrfs
command -v mkfs.xfs
command -v hdparm
echo "Checking v1.3.0 10-Theme Desktop Environment Studio (10 wallpapers, 10 Labwc/Openbox themes, Waybar, Fuzzel, Foot & Mako)..."
test "$(/usr/libexec/unicore-personalize list-presets | wc -l)" -eq 10
for tid in midnight daylight aurora nordic dracula emerald sunset sakura cyberpunk classic98; do
    test -f "/usr/share/unicore/themes/waybar-${tid}.css"
    test -f "/usr/share/unicore/themes/fuzzel-${tid}.ini"
    test -f "/usr/share/unicore/themes/foot-${tid}.ini"
    test -f "/usr/share/unicore/themes/mako-${tid}.conf"
done
for wp in wallpaper.png wallpaper-light.png wallpaper-aurora.png wallpaper-nordic.png wallpaper-dracula.png wallpaper-emerald.png wallpaper-sunset.png wallpaper-sakura.png wallpaper-cyberpunk.png wallpaper-classic98.png; do
    test -s "/usr/share/unicore/${wp}"
done
for ob in UniCore-Midnight UniCore-Daylight UniCore-Aurora UniCore-Nordic UniCore-Dracula UniCore-Emerald UniCore-Sunset UniCore-Sakura UniCore-Cyberpunk UniCore-Classic98; do
    test -f "/usr/share/themes/${ob}/openbox-3/themerc"
done
for compat_ob in UniCore-Dark UniCore-Light; do
    test -L "/usr/share/themes/${compat_ob}"
    test -f "/usr/share/themes/${compat_ob}/openbox-3/themerc"
done
for compat_f in waybar-dark.css waybar-light.css fuzzel-dark.ini fuzzel-light.ini; do
    test -L "/usr/share/unicore/themes/${compat_f}"
    test -f "/usr/share/unicore/themes/${compat_f}"
done
echo "Checking v1.4.0/v1.4.1 Google Play GSF Certification & Aurora Store Helper..."
uniload android gsf-id --dry-run | grep -q 'google.com/android/uncertified'
uniload android restart --dry-run | grep -q '"restart"'
uniload android install-aurora --dry-run | grep -q '"install-aurora"'
grep -q 'android-gsf-id)' /usr/libexec/unicore-sys-helper
grep -q 'android-install-aurora)' /usr/libexec/unicore-sys-helper
/usr/libexec/unicore-update-check --waybar | grep -q '"text"'
printf 'err:module:import_dll Library MSVCP140.dll not found\nerr:module:import_dll Library dplayx.dll not found\n' > /tmp/fake_win32.log
uniload diagnose-log /tmp/fake_win32.log | grep -q 'vcrun2022'
uniload diagnose-log /tmp/fake_win32.log | grep -q 'directplay'
rm -f /tmp/fake_win32.log
echo "Checking v1.5.0 Global Control Panel, Device/Storage Manager, 12 Languages, 21 Keyboards, Scanners & Context Menus..."
test -x /usr/libexec/unicore-devmgr
test -x /usr/libexec/unicore-storage
test -x /usr/libexec/unicore-desktop-action
test -f /usr/share/file-manager/actions/unicore-open-terminal.desktop
test -f /usr/share/file-manager/actions/unicore-copy-path.desktop
test -f /usr/share/file-manager/actions/unicore-print-file.desktop
/usr/libexec/unicore-devmgr list | grep -q '^CPU'
/usr/libexec/unicore-storage list >/dev/null
/usr/libexec/unicore-storage summary | grep -q '^root_usage='
/usr/libexec/unicore-storage clean-cache | grep -q 'Cleaned temporary cache'
fc-list | grep -qiE 'Noto|WenQuanYi'
su -s /bin/sh unicore -c '
    export HOME=/home/unicore XDG_RUNTIME_DIR=/run/user/1000
    /usr/libexec/unicore-personalize set --kb-layout ar --clock-format 12h >/dev/null
'
grep -q '^XKB_DEFAULT_LAYOUT=us,ar$' /home/unicore/.config/labwc/environment
grep -q '^XKB_DEFAULT_OPTIONS=grp:alt_shift_toggle$' /home/unicore/.config/labwc/environment
grep -q '%I:%M %p' /home/unicore/.config/waybar/config.jsonc
su -s /bin/sh unicore -c '
    export HOME=/home/unicore XDG_RUNTIME_DIR=/run/user/1000
    /usr/libexec/unicore-personalize set --kb-layout us --clock-format 24h >/dev/null
    doas /usr/libexec/unicore-sys-helper set-timezone Asia/Kuala_Lumpur >/dev/null
    /usr/libexec/unicore-desktop-action new-folder
    test -d "/home/unicore/Desktop/New Folder"
    rmdir "/home/unicore/Desktop/New Folder"
'
grep -q '^Asia/Kuala_Lumpur$' /etc/timezone
echo "Checking v1.6.0 Native AegisTunnel PQ-VPN & ResonanceFX PipeWire DSP (0 MB Idle + Self-Tests)..."
test -x /usr/bin/unicore-aegis-vpn
test -x /usr/libexec/unicore-aegis-ctl
test -x /usr/libexec/unicore-resonance-ctl
test -x /usr/libexec/unicore-resonance-test
test -f /usr/lib/ladspa/libunicore_resonance_fx.so
/usr/bin/unicore-aegis-vpn self-test | grep -q '"all_passed": true'
/usr/libexec/unicore-aegis-ctl keygen | grep -q '"privateKey"'
/usr/libexec/unicore-aegis-ctl status | grep -q '^installed=1$'
/usr/libexec/unicore-aegis-ctl status | grep -q '^running=0$'
/usr/libexec/unicore-resonance-ctl self-test | grep -q '"all_passed":true'
/usr/libexec/unicore-resonance-ctl status | grep -q '^installed=1$'
/usr/libexec/unicore-resonance-ctl status | grep -q '^running=0$'
echo "Verified all v0.2.0-v1.6.0 helpers, AegisTunnel VPN, ResonanceFX DSP, Global Keyboards/Region, Device/Storage Manager, Context Menus, Themes & drivers OK"

echo "[2/5] Bypassing OOBE for desktop verification & waiting for Wayland..."
mkdir -p /data/unicore
touch /data/unicore/oobe.done
tries=0
while [ ! -S /run/user/1000/wayland-0 ] && [ "${tries}" -lt 80 ]; do
    sleep 0.5
    tries=$((tries + 1))
done
test -S /run/user/1000/wayland-0
pkill -f '[u]nicore-center' >/dev/null 2>&1 || true
sleep 0.6
if pgrep -f '[u]nicore-center' >/dev/null 2>&1; then
    echo "ERROR: unicore-center did not close cleanly after pkill -f"
    exit 1
fi

echo "[3/5] Running Human & Machine Persona Simulation (Surfing, Download, Music, Video Stream, Gaming, Printing, Menus)..."
# 3A. Machine & BusyBox helper health inside live Wayland session
su -s /bin/sh unicore -c '
    export HOME=/home/unicore XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-0
    /usr/libexec/unicore-notify status | grep -q "^mako_running=1$"
    /usr/libexec/unicore-a11y status | grep -q "^tts_available=1$"
    /usr/libexec/unicore-osd status | grep -q "^wob=1$"
    /usr/libexec/unicore-phone status | grep -q "^kdeconnect_running=0$"
    /usr/libexec/unicore-personalize status | grep -q "^theme_preset="
'

# 3B. Surfing, URL MIME handlers & Loopback HTTP Download + Video Streaming + Music Playback
command -v xdg-open
command -v xdg-mime
command -v celluloid
command -v mpv
command -v ffmpeg
epiphany --version | head -n 1
grep -q '^x-scheme-handler/https=unicore-browser.desktop' /etc/xdg/mimeapps.list
grep -q '^x-scheme-handler/http=unicore-browser.desktop' /etc/xdg/mimeapps.list
grep -q '^audio/aac=' /etc/xdg/mimeapps.list
grep -q '^audio/opus=' /etc/xdg/mimeapps.list
grep -q 'x-scheme-handler/https' /usr/share/applications/unicore-browser.desktop
su -s /bin/sh unicore -c '
    export HOME=/home/unicore XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-0
    def_http="$(xdg-mime query default x-scheme-handler/https 2>/dev/null || true)"
    echo "Default HTTPS handler: ${def_http}"
    [ "${def_http}" = "unicore-browser.desktop" ]
'
mkdir -p /tmp/qa_web /home/unicore/Downloads
chown unicore:unicore /home/unicore/Downloads
dd if=/dev/urandom of=/tmp/qa_web/sample.bin bs=1024 count=64 2>/dev/null
SRC_SHA="$(sha256sum /tmp/qa_web/sample.bin | awk '{print $1}')"
# Synthesize 1s 440Hz stereo music MP3 + 1s H.264/AAC MP4 video stream
ffmpeg -y -loglevel error -f lavfi -i "sine=frequency=440:duration=1" -c:a libmp3lame -q:a 5 /tmp/qa_web/music_440hz.mp3 2>/dev/null || \
    ffmpeg -y -loglevel error -f lavfi -i "sine=frequency=440:duration=1" /tmp/qa_web/music_440hz.wav
ffmpeg -y -loglevel error -f lavfi -i "testsrc=size=320x240:rate=15:duration=1" -f lavfi -i "sine=frequency=520:duration=1" -c:v libx264 -pix_fmt yuv420p -c:a aac -shortest /tmp/qa_web/test_stream.mp4 2>/dev/null || \
    ffmpeg -y -loglevel error -f lavfi -i "testsrc=size=320x240:rate=15:duration=1" -f lavfi -i "sine=frequency=520:duration=1" -c:v mpeg4 -c:a aac -shortest /tmp/qa_web/test_stream.mp4
test -s /tmp/qa_web/test_stream.mp4
python3 -m http.server 18080 --bind 127.0.0.1 --directory /tmp/qa_web >/tmp/qa_http.log 2>&1 &
HTTP_PID=$!
http_ready=0
for i in $(seq 1 25); do
    if curl -fsSL http://127.0.0.1:18080/sample.bin -o /home/unicore/Downloads/qa_sample.bin 2>/dev/null; then
        http_ready=1
        break
    fi
    sleep 0.4
done
if [ "${http_ready}" -ne 1 ]; then
    echo "ERROR: Local HTTP test server did not respond on 127.0.0.1:18080"
    cat /tmp/qa_http.log || true
    exit 1
fi
DL_SHA="$(sha256sum /home/unicore/Downloads/qa_sample.bin | awk '{print $1}')"
[ "${SRC_SHA}" = "${DL_SHA}" ]
# Verify PipeWire audio stack, OSD volume keys, local music playback & HTTP video streaming via mpv
for pw_proc in pipewire wireplumber pipewire-pulse; do
    pgrep -f "${pw_proc}" >/dev/null 2>&1
done
su -s /bin/sh unicore -c '
    export HOME=/home/unicore XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-0
    pactl info | grep -q "Server Name:"
    /usr/libexec/unicore-osd vol-up
    /usr/libexec/unicore-osd vol-down
    /usr/libexec/unicore-osd vol-mute
    /usr/libexec/unicore-osd vol-mute
    if [ -s /tmp/qa_web/music_440hz.mp3 ]; then
        mpv --no-config --ao=null --vo=null --really-quiet /tmp/qa_web/music_440hz.mp3
    else
        mpv --no-config --ao=null --vo=null --really-quiet /tmp/qa_web/music_440hz.wav
    fi
    mpv --no-config --ao=null --vo=null --really-quiet http://127.0.0.1:18080/test_stream.mp4
    # v1.6.0 Live ResonanceFX PipeWire Equalizer LADSPA filter-chain start -> sink -> stop (0 MB idle restored)
    /usr/libexec/unicore-resonance-ctl start
    rfx_ready=0
    for _r in $(seq 1 15); do
        if pactl list short sinks 2>/dev/null | grep -q "unicore_resonance_fx_sink"; then
            rfx_ready=1
            break
        fi
        sleep 0.3
    done
    [ "${rfx_ready}" -eq 1 ]
    /usr/libexec/unicore-resonance-ctl status | grep -q "^running=1$"
    /usr/libexec/unicore-resonance-ctl stop
    /usr/libexec/unicore-resonance-ctl status | grep -q "^running=0$"
    # v1.6.0 Live AegisTunnel VPN TUN loopback start -> PQ key rotate -> stop (0 MB idle restored)
    doas /usr/libexec/unicore-sys-helper aegis-start
    sleep 1
    /usr/libexec/unicore-aegis-ctl status | grep -q "^running=1$"
    ip link show aegis0 >/dev/null 2>&1
    doas /usr/libexec/unicore-sys-helper aegis-rotate-pq
    doas /usr/libexec/unicore-sys-helper aegis-stop
    /usr/libexec/unicore-aegis-ctl status | grep -q "^running=0$"
'
kill "${HTTP_PID}" 2>/dev/null || true
rm -rf /tmp/qa_web /tmp/qa_http.log /home/unicore/Downloads/qa_sample.bin
echo "Persona Surfing, Download, Music, HTTP Video Streaming, ResonanceFX PipeWire DSP & AegisTunnel VPN PASS"

# 3C. Gaming Persona (Wine, DOSBox-Staging, binary inspector, Gamepad Mapper & Save Backup)
wine --version | head -n 1
if command -v dosbox >/dev/null 2>&1; then
    dosbox --version | head -n 1
else
    dosbox-staging --version | head -n 1
fi
printf 'MZ\220\000\003\000\000\000\004\000\000\000\377\377\000\000' > /tmp/qa_dos_stub.exe
uniload inspect /tmp/qa_dos_stub.exe | grep -qiE 'dos|win'
rm -f /tmp/qa_dos_stub.exe
echo "Persona Gaming (Wine, DOSBox-Staging, Inspector, Gamepad, Saves) PASS"

# 3D. Printing Persona (On-Demand CUPS -> Gutenprint -> Scan USB/Wi-Fi via doas -> Add Queue -> Real Print Job -> Cancel -> Remove -> 0 MB Idle)
if pgrep -x cupsd >/dev/null 2>&1; then
    echo "ERROR: cupsd should be 0 MB idle before user requests printing"
    exit 1
fi
su -s /bin/sh unicore -c 'doas /usr/libexec/unicore-sys-helper cups-start'
cups_ready=0
for i in $(seq 1 20); do
    if lpstat -r 2>/dev/null | grep -qi 'is running'; then
        cups_ready=1
        break
    fi
    sleep 0.3
done
[ "${cups_ready}" -eq 1 ]
su -s /bin/sh unicore -c 'doas /usr/libexec/unicore-sys-helper printer-discover' | head -n 5 | grep -q .
ls /usr/share/cups/drv/* /usr/share/cups/model/* /usr/share/ppd/* >/dev/null 2>&1 || /usr/sbin/lpinfo -m | head -n 1 | grep -q .
su -s /bin/sh unicore -c 'doas /usr/libexec/unicore-sys-helper printer-add UniCoreQA socket://127.0.0.1:9100 raw'
lpstat -p UniCoreQA | grep -q 'UniCoreQA'
su -s /bin/sh unicore -c 'printf "UniCore OS v1.4.2 Persona Print Test\n" | lp -d UniCoreQA'
lpstat -o UniCoreQA | grep -q 'UniCoreQA'
cancel -a UniCoreQA || true
su -s /bin/sh unicore -c 'doas /usr/libexec/unicore-sys-helper printer-remove UniCoreQA'
su -s /bin/sh unicore -c 'doas /usr/libexec/unicore-sys-helper cups-stop'
sleep 0.5
if pgrep -x cupsd >/dev/null 2>&1; then
    echo "ERROR: cupsd still running after cups-stop"
    exit 1
fi
echo "Persona Printing (CUPS on-demand + doas printer-discover/add/remove + Gutenprint + 0 MB idle) PASS"

# 3E. Full Menu, Waybar, Labwc Keybinding, Live Toggle & Desktop Entry Executables Audit
for menu_bin in \
    /usr/bin/unicore-center \
    /usr/bin/unicore-browser \
    /usr/libexec/unicore-toggle \
    /usr/libexec/unicore-capture \
    /usr/libexec/unicore-update-check \
    /usr/libexec/unicore-osd \
    /usr/libexec/unicore-screenshot \
    /usr/libexec/unicore-a11y \
    /usr/libexec/unicore-lock \
    /usr/libexec/unicore-clipboard \
    pcmanfm foot fuzzel wlrctl pactl; do
    command -v "${menu_bin}" >/dev/null 2>&1 || { echo "Missing menu target: ${menu_bin}"; exit 1; }
done
for df in /usr/share/applications/unicore-*.desktop /usr/share/applications/fragaria-*.desktop; do
    [ -f "${df}" ] || continue
    exec_bin="$(awk -F= '$1=="Exec"{print $2; exit}' "${df}" | awk '{print $1}')"
    command -v "${exec_bin}" >/dev/null 2>&1 || { echo "Broken desktop Exec in ${df}: ${exec_bin}"; exit 1; }
done
# Live 2-click toggle verification (simulates pressing Super_L / clicking Waybar Start twice)
su -s /bin/sh unicore -c '
    export HOME=/home/unicore XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-0
    pkill -f "[u]nicore-center" >/dev/null 2>&1 || true
    sleep 0.4
    /usr/libexec/unicore-toggle --start-menu
    for i in $(seq 1 20); do
        pgrep -f "[u]nicore-center --start-menu" >/dev/null 2>&1 && break
        sleep 0.2
    done
    pgrep -f "[u]nicore-center --start-menu" >/dev/null 2>&1
    sleep 0.5
    /usr/libexec/unicore-toggle --start-menu
    sleep 0.6
    if pgrep -f "[u]nicore-center --start-menu" >/dev/null 2>&1; then
        echo "ERROR: unicore-toggle failed to close --start-menu on second click"
        exit 1
    fi
'
echo "Persona Menu, Shortcut & Live 2-Click Toggle Integrity Audit PASS"

echo "[3f/5] Applying Phase 20D/v0.4.0 Light Theme, Floating Pill Taskbar, Papirus Icons, Daylight Wallpaper & Input settings..."
su -s /bin/sh unicore -c '
    export HOME=/home/unicore XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-0
    /usr/libexec/unicore-personalize set \
        --theme light \
        --layout win11 \
        --accent purple \
        --wallpaper /usr/share/unicore/wallpaper-light.png \
        --kb-layout my \
        --natural-scroll no \
        --tap yes \
        --pointer-speed 0.3 \
        --taskbar-style floating
'
grep -q '^UNICORE_THEME=light$' /data/home/.config/unicore/personalize.conf
grep -q '^UNICORE_LAYOUT=win11$' /data/home/.config/unicore/personalize.conf
grep -q '^UNICORE_ACCENT_COLOR=purple$' /data/home/.config/unicore/personalize.conf
grep -q '^UNICORE_TASKBAR_STYLE=floating$' /data/home/.config/unicore/personalize.conf
grep -q '^UNICORE_KB_LAYOUT=my$' /data/home/.config/unicore/personalize.conf
grep -q '^UNICORE_NATURAL_SCROLL=no$' /data/home/.config/unicore/personalize.conf
grep -q 'gtk-application-prefer-dark-theme=0' /home/unicore/.config/gtk-3.0/settings.ini
grep -q 'gtk-icon-theme-name=Papirus-Light' /home/unicore/.config/gtk-3.0/settings.ini
grep -qE '<name>UniCore-(Daylight|Light)</name>' /home/unicore/.config/labwc/rc.xml
grep -q '<naturalScroll>no</naturalScroll>' /home/unicore/.config/labwc/rc.xml
grep -q '<pointerSpeed>0.3</pointerSpeed>' /home/unicore/.config/labwc/rc.xml
grep -q '^XKB_DEFAULT_LAYOUT=my$' /home/unicore/.config/labwc/environment
grep -q '#f1f5f9' /home/unicore/.config/waybar/style.css
grep -q 'border-radius: 14px' /home/unicore/.config/waybar/style.css

echo "[4/5] Verifying Fragaria OS v3.0.0 Identity, Native Desktop Icons, Zero-Emulator UX, Chrome, CDEmu & Capturing 28 Screenshots..."
# Verify Fragaria OS v3.0.0 identity, Crystal Strawberry emblem, Developer Attribution & Zero-Emulator Start Menu
grep -q 'NAME="Fragaria OS"' /etc/os-release
grep -q 'ID=fragaria' /etc/os-release
grep -q 'Raja Zahidi bin Raja Abdullah' /etc/os-release
grep -q 'rajazahidi@aol.com' /etc/os-release
test -f /usr/share/icons/hicolor/scalable/apps/fragaria-os.svg
test -x /usr/libexec/fragaria-desktop-icons
/usr/libexec/fragaria-desktop-icons --check | grep -q '"Fragaria OS"'
pgrep -f '[f]ragaria-desktop-icons' >/dev/null 2>&1 || { echo "ERROR: fragaria-desktop-icons is not running on Wayland!"; ps -ef | grep -i fragaria || true; cat /tmp/fragaria-desktop-icons.log 2>/dev/null || true; exit 1; }
for d_icon in unicore-files.desktop unicore-browser.desktop fragaria-store.desktop fragaria-games.desktop unicore-center.desktop fragaria-trash.desktop; do
    test -f "/home/unicore/Desktop/${d_icon}" || { echo "ERROR: Missing desktop shortcut ${d_icon}"; exit 1; }
done
for emu_df in unicore-86box.desktop unicore-dosbox-x.desktop unicore-lutris.desktop unicore-bottles.desktop; do
    grep -q '^NoDisplay=true$' "/usr/share/applications/${emu_df}" || { echo "ERROR: ${emu_df} should be hidden (NoDisplay=true)"; exit 1; }
done
grep -q 'load-open' /usr/share/applications/unicore-retro-iso.desktop

# Verify zero Firefox & pre-installed Chromium Wayland + Google Chrome smart launcher
if command -v firefox >/dev/null 2>&1; then
    echo "ERROR: Firefox binary must not exist in UniCore OS v2.2.0+"
    exit 1
fi
command -v chromium >/dev/null 2>&1
chromium --version
test -x /usr/bin/google-chrome
test -x /usr/bin/unicore-browser
/usr/libexec/unicore-browser-mgr status | grep -q '^chromium_installed=1$'
if /usr/libexec/unicore-browser-mgr status | grep -q 'firefox_installed'; then
    echo "ERROR: unicore-browser-mgr still emits firefox_installed"
    exit 1
fi
! grep -qi 'firefox' /usr/share/unicore/catalog.json
grep -q '"com.google.Chrome"' /usr/share/unicore/catalog.json
grep -q '"net._86box._86Box"' /usr/share/unicore/catalog.json
grep -q '"com.dosbox_x.DOSBox-X"' /usr/share/unicore/catalog.json
grep -q '"com.usebottles.bottles"' /usr/share/unicore/catalog.json
grep -q '"net.lutris.Lutris"' /usr/share/unicore/catalog.json

# Verify official 86Box v6.0 hardware ROM pack & pre-tuned Win98 SE 3dfx / DOSBox-X 3dfx templates
test -d /usr/share/86Box/roms
ROM_CNT="$(find /usr/share/86Box/roms -type f | wc -l)"
echo "Embedded 86Box hardware ROM files: ${ROM_CNT}"
[ "${ROM_CNT}" -gt 50 ]
test -f /usr/share/unicore/retro-templates/win98se-3dfx/86box.cfg
test -f /usr/share/unicore/retro-templates/dosbox-x-3dfx.conf
su -s /bin/sh unicore -c '/usr/libexec/unicore-retro-suite status' | grep -q '^roms_installed=1$'
su -s /bin/sh unicore -c '/usr/libexec/unicore-retro-suite prepare-win98'
test -f /home/unicore/RetroPC/Win98SE/86box.cfg
test -f /home/unicore/RetroPC/Win98SE/win98se.img

# Verify Real Native CDEmu Virtual CD-ROM (vhba.ko + libmirage + cdemu-daemon + cdemu + 0 MB idle)
test -x /usr/bin/cdemu
test -x /usr/bin/cdemu-daemon
modinfo vhba >/dev/null
mkdir -p /tmp/qa_cd
dd if=/dev/zero of=/tmp/qa_cd/test_disc.bin bs=2352 count=16 >/dev/null 2>&1
cat <<'EOF_CUE' > /tmp/qa_cd/test_disc.cue
FILE "test_disc.bin" BINARY
  TRACK 01 MODE1/2352
    INDEX 01 00:00:00
EOF_CUE
chown -R unicore:unicore /tmp/qa_cd
su -s /bin/sh unicore -c '/usr/libexec/unicore-cdemu load /tmp/qa_cd/test_disc.cue 0'
su -s /bin/sh unicore -c 'DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus cdemu status' | grep -qiE '^[[:space:]]*0[[:space:]]+True'
ls /dev/sr* >/dev/null 2>&1
su -s /bin/sh unicore -c '/usr/libexec/unicore-cdemu status' | grep -q '^daemon_running=1$'
su -s /bin/sh unicore -c '/usr/libexec/unicore-cdemu unload all'
if pgrep -x cdemu-daemon >/dev/null 2>&1; then
    echo "ERROR: cdemu-daemon still running after unload all (violates 0 MB idle)"
    exit 1
fi
rm -rf /tmp/qa_cd

# Verify v2.1.0 30 FPS Animated Boot Logo Splash binary, 0-MB idle handoff & headless frame render
test -x /usr/sbin/unicore-bootsplash
test -x /usr/libexec/unicore-bootsplash-ctl
if pgrep -f '[u]nicore-bootsplash' >/dev/null 2>&1; then
    echo "ERROR: unicore-bootsplash is still running after Wayland handoff (violates 0 MB idle)"
    exit 1
fi
grep -q 'menu.width.min: 230' /usr/share/themes/UniCore-Midnight/openbox-3/themerc
/usr/sbin/unicore-bootsplash --render-ppm /tmp/v210_bootsplash.ppm --frame 26 --width 1280 --height 800 | grep -q '"Fragaria OS"'
test -s /tmp/v210_bootsplash.ppm
python3 - <<'PY_PPM2PNG'
import struct, zlib
with open("/tmp/v210_bootsplash.ppm", "rb") as f:
    magic = f.readline().strip()
    assert magic == b"P6", f"unexpected ppm magic {magic}"
    dims = f.readline().split()
    w, h = int(dims[0]), int(dims[1])
    maxv = int(f.readline().strip())
    assert maxv == 255
    rgb = f.read(w * h * 3)
assert len(rgb) == w * h * 3
raw = bytearray()
stride = w * 3
for y in range(h):
    raw.append(0)
    raw.extend(rgb[y * stride:(y + 1) * stride])
def chunk(tag, data):
    return struct.pack("!I", len(data)) + tag + data + struct.pack("!I", zlib.crc32(tag + data) & 0xFFFFFFFF)
with open("/tmp/v210_bootsplash.png", "wb") as out:
    out.write(b"\x89PNG\r\n\x1a\n")
    out.write(chunk(b"IHDR", struct.pack("!IIBBBBB", w, h, 8, 2, 0, 0, 0)))
    out.write(chunk(b"IDAT", zlib.compress(bytes(raw), 6)))
    out.write(chunk(b"IEND", b""))
PY_PPM2PNG
test -s /tmp/v210_bootsplash.png
rm -f /tmp/v210_bootsplash.ppm

pkill -f '[u]nicore-center' >/dev/null 2>&1 || true
sleep 0.8
cat <<'EOF_SNAP' > /tmp/qa_snap.sh
#!/bin/sh
set -eu
export HOME=/home/unicore XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-0
out_png="$1"
shift
pkill -f '[u]nicore-center' >/dev/null 2>&1 || true
sleep 0.6
/usr/bin/unicore-center "$@" >/tmp/center_qa.log 2>&1 &
for i in $(seq 1 18); do
    if wlrctl toplevel list 2>/dev/null | grep -qiE "Fragaria|UniCore|Capture|Start|Classic|Legacy|Phone|Game|Guide|Web|Theme|Quick|Settings|Drivers|Control|Device|Storage|Region|Language|AegisTunnel|ResonanceFX|Equalizer|VPN"; then
        break
    fi
    sleep 0.3
done
sleep 3.0
grim "${out_png}"
pkill -f '[u]nicore-center' >/dev/null 2>&1 || true
sleep 0.5
EOF_SNAP
chmod +x /tmp/qa_snap.sh
su -s /bin/sh unicore -c '/tmp/qa_snap.sh /tmp/phase20d.png --tab settings:appearance'
su -s /bin/sh unicore -c '/tmp/qa_snap.sh /tmp/v020_dev_ai.png --tab dev'
su -s /bin/sh unicore -c '/tmp/qa_snap.sh /tmp/v050_capture.png --capture'
su -s /bin/sh unicore -c '/tmp/qa_snap.sh /tmp/v060_start.png --start-menu'
su -s /bin/sh unicore -c '/tmp/qa_snap.sh /tmp/v070_retro.png --retro-game'
su -s /bin/sh unicore -c '/tmp/qa_snap.sh /tmp/v080_ecosystem.png --phone'
su -s /bin/sh unicore -c '/tmp/qa_snap.sh /tmp/v090_games.png --games'
su -s /bin/sh unicore -c '/tmp/qa_snap.sh /tmp/v100_guide.png --help-guide'
su -s /bin/sh unicore -c '/tmp/qa_snap.sh /tmp/v110_webapps.png --webapps'
su -s /bin/sh unicore -c '/tmp/qa_snap.sh /tmp/v120_drivers.png --drivers'
su -s /bin/sh unicore -c '/tmp/qa_snap.sh /tmp/v141_quick.png --quick-settings'
su -s /bin/sh unicore -c '/tmp/qa_snap.sh /tmp/v141_printers.png --tab settings:printers'
su -s /bin/sh unicore -c '/tmp/qa_snap.sh /tmp/v150_cpanel.png --control-panel'
su -s /bin/sh unicore -c '/tmp/qa_snap.sh /tmp/v150_devmgr.png --devmgr'
su -s /bin/sh unicore -c '/tmp/qa_snap.sh /tmp/v150_storage.png --storage'
su -s /bin/sh unicore -c '/tmp/qa_snap.sh /tmp/v150_region.png --region'
su -s /bin/sh unicore -c '/tmp/qa_snap.sh /tmp/v160_vpn.png --vpn'
su -s /bin/sh unicore -c '/tmp/qa_snap.sh /tmp/v160_equalizer.png --equalizer'
# Test live 10-Theme Studio switching (Classic 98 -> Nordic Top Bar -> Cyberpunk Synth) & capture Theme Studio + System/Android screenshots
su -s /bin/sh unicore -c 'export HOME=/home/unicore XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-0; /usr/libexec/unicore-personalize preset classic98 >/dev/null'
grep -q '<name>UniCore-Classic98</name>' /home/unicore/.config/labwc/rc.xml
grep -q '<cornerRadius>0</cornerRadius>' /home/unicore/.config/labwc/rc.xml
su -s /bin/sh unicore -c 'export HOME=/home/unicore XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-0; /usr/libexec/unicore-personalize preset nordic >/dev/null'
grep -q '<name>UniCore-Nordic</name>' /home/unicore/.config/labwc/rc.xml
grep -q '"position": "top"' /home/unicore/.config/waybar/config.jsonc
su -s /bin/sh unicore -c 'export HOME=/home/unicore XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-0; /usr/libexec/unicore-personalize preset cyberpunk >/dev/null'
grep -q '<name>UniCore-Cyberpunk</name>' /home/unicore/.config/labwc/rc.xml
grep -q 'background=090814' /home/unicore/.config/foot/foot.ini
grep -q 'border-color=#22d3ee' /home/unicore/.config/mako/config
sleep 1
su -s /bin/sh unicore -c '/tmp/qa_snap.sh /tmp/v130_themes.png --themes'
su -s /bin/sh unicore -c '/tmp/qa_snap.sh /tmp/v140_android.png --tab system'

# Restore default Fragaria Midnight dark theme (docked taskbar + native Desktop Icons) & capture clean v3.0.0 desktop suite
su -s /bin/sh unicore -c '
    export HOME=/home/unicore XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-0
    /usr/libexec/unicore-personalize set --preset midnight --theme dark --wallpaper /usr/share/unicore/wallpaper.png --kb-layout us --natural-scroll yes --tap yes --pointer-speed 0.0
'
grep -qE '<name>UniCore-(Midnight|Dark)</name>' /home/unicore/.config/labwc/rc.xml
grep -q '^UNICORE_TASKBAR_STYLE=docked$' /data/home/.config/unicore/personalize.conf
grep -q '"Liberation Sans"' /home/unicore/.config/waybar/style.css
sleep 2.0
pgrep -f '[f]ragaria-desktop-icons' >/dev/null 2>&1 || { echo "ERROR: fragaria-desktop-icons stopped after preset restore!"; ps -ef | grep -i fragaria || true; cat /tmp/fragaria-desktop-icons.log 2>/dev/null || true; exit 1; }
pkill -f '[u]nicore-center' >/dev/null 2>&1 || true
sleep 0.8
su -s /bin/sh unicore -c 'export HOME=/home/unicore XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-0; grim /tmp/v210_clean_desktop.png'
su -s /bin/sh unicore -c '/tmp/qa_snap.sh /tmp/v210_start_dark.png --start-menu'
su -s /bin/sh unicore -c '/tmp/qa_snap.sh /tmp/v210_quick_dark.png --quick-settings'
su -s /bin/sh unicore -c '/tmp/qa_snap.sh /tmp/v210_center.png --tab apps'
su -s /bin/sh unicore -c '/tmp/qa_snap.sh /tmp/v220_retro_suite.png --retro-suite'
su -s /bin/sh unicore -c '/tmp/qa_snap.sh /tmp/v220_store.png --tab store'
su -s /bin/sh unicore -c '/tmp/qa_snap.sh /tmp/v300_about.png --about'
rm -f /tmp/qa_snap.sh
test -s /tmp/v210_clean_desktop.png
test -s /tmp/v210_start_dark.png
test -s /tmp/v210_quick_dark.png
test -s /tmp/v210_center.png
test -s /tmp/v220_retro_suite.png
test -s /tmp/v220_store.png
test -s /tmp/v300_about.png
# Verify Start Menu & Quick Settings visibly rendered over the Fragaria desktop with icons
CLEAN_SZ="$(wc -c < /tmp/v210_clean_desktop.png)"
START_SZ="$(wc -c < /tmp/v210_start_dark.png)"
QUICK_SZ="$(wc -c < /tmp/v210_quick_dark.png)"
DIFF_START=$((START_SZ - CLEAN_SZ)); [ "${DIFF_START}" -lt 0 ] && DIFF_START=$((-DIFF_START))
DIFF_QUICK=$((QUICK_SZ - CLEAN_SZ)); [ "${DIFF_QUICK}" -lt 0 ] && DIFF_QUICK=$((-DIFF_QUICK))
echo "Visual size check: clean=${CLEAN_SZ}B start=${START_SZ}B (diff=${DIFF_START}B) quick=${QUICK_SZ}B (diff=${DIFF_QUICK}B)"
[ "${DIFF_START}" -gt 3000 ] || { echo "ERROR: Start Menu did not visibly render over desktop!"; exit 1; }
[ "${DIFF_QUICK}" -gt 1500 ] || { echo "ERROR: Quick Settings did not visibly render over desktop!"; exit 1; }
test -s /tmp/phase20d.png
test -s /tmp/v020_dev_ai.png
test -s /tmp/v050_capture.png
test -s /tmp/v060_start.png
test -s /tmp/v070_retro.png
test -s /tmp/v080_ecosystem.png
test -s /tmp/v090_games.png
test -s /tmp/v100_guide.png
test -s /tmp/v110_webapps.png
test -s /tmp/v120_drivers.png
test -s /tmp/v130_themes.png
test -s /tmp/v140_android.png
test -s /tmp/v141_quick.png
test -s /tmp/v141_printers.png
test -s /tmp/v150_cpanel.png
test -s /tmp/v150_devmgr.png
test -s /tmp/v150_storage.png
test -s /tmp/v150_region.png
test -s /tmp/v160_vpn.png
test -s /tmp/v160_equalizer.png

echo "===PNG_B64_START==="
base64 /tmp/phase20d.png
echo "===PNG_B64_END==="
echo "===PNG_DEV_B64_START==="
base64 /tmp/v020_dev_ai.png
echo "===PNG_DEV_B64_END==="
echo "===PNG_CAP_B64_START==="
base64 /tmp/v050_capture.png
echo "===PNG_CAP_B64_END==="
echo "===PNG_START_B64_START==="
base64 /tmp/v060_start.png
echo "===PNG_START_B64_END==="
echo "===PNG_RETRO_B64_START==="
base64 /tmp/v070_retro.png
echo "===PNG_RETRO_B64_END==="
echo "===PNG_ECO_B64_START==="
base64 /tmp/v080_ecosystem.png
echo "===PNG_ECO_B64_END==="
echo "===PNG_GAMES_B64_START==="
base64 /tmp/v090_games.png
echo "===PNG_GAMES_B64_END==="
echo "===PNG_GUIDE_B64_START==="
base64 /tmp/v100_guide.png
echo "===PNG_GUIDE_B64_END==="
echo "===PNG_WEBAPPS_B64_START==="
base64 /tmp/v110_webapps.png
echo "===PNG_WEBAPPS_B64_END==="
echo "===PNG_DRIVERS_B64_START==="
base64 /tmp/v120_drivers.png
echo "===PNG_DRIVERS_B64_END==="
echo "===PNG_THEMES_B64_START==="
base64 /tmp/v130_themes.png
echo "===PNG_THEMES_B64_END==="
echo "===PNG_ANDROID_B64_START==="
base64 /tmp/v140_android.png
echo "===PNG_ANDROID_B64_END==="
echo "===PNG_QUICK_B64_START==="
base64 /tmp/v141_quick.png
echo "===PNG_QUICK_B64_END==="
echo "===PNG_PRINTERS_B64_START==="
base64 /tmp/v141_printers.png
echo "===PNG_PRINTERS_B64_END==="
echo "===PNG_CPANEL_B64_START==="
base64 /tmp/v150_cpanel.png
echo "===PNG_CPANEL_B64_END==="
echo "===PNG_DEVMGR_B64_START==="
base64 /tmp/v150_devmgr.png
echo "===PNG_DEVMGR_B64_END==="
echo "===PNG_STORAGE_B64_START==="
base64 /tmp/v150_storage.png
echo "===PNG_STORAGE_B64_END==="
echo "===PNG_REGION_B64_START==="
base64 /tmp/v150_region.png
echo "===PNG_REGION_B64_END==="
echo "===PNG_VPN_B64_START==="
base64 /tmp/v160_vpn.png
echo "===PNG_VPN_B64_END==="
echo "===PNG_EQ_B64_START==="
base64 /tmp/v160_equalizer.png
echo "===PNG_EQ_B64_END==="
echo "===PNG_BOOTSPLASH_B64_START==="
base64 /tmp/v210_bootsplash.png
echo "===PNG_BOOTSPLASH_B64_END==="
echo "===PNG_CLEAN_B64_START==="
base64 /tmp/v210_clean_desktop.png
echo "===PNG_CLEAN_B64_END==="
echo "===PNG_START_DARK_B64_START==="
base64 /tmp/v210_start_dark.png
echo "===PNG_START_DARK_B64_END==="
echo "===PNG_QUICK_DARK_B64_START==="
base64 /tmp/v210_quick_dark.png
echo "===PNG_QUICK_DARK_B64_END==="
echo "===PNG_CENTER_B64_START==="
base64 /tmp/v210_center.png
echo "===PNG_CENTER_B64_END==="
echo "===PNG_RETRO_SUITE_B64_START==="
base64 /tmp/v220_retro_suite.png
echo "===PNG_RETRO_SUITE_B64_END==="
echo "===PNG_STORE_B64_START==="
base64 /tmp/v220_store.png
echo "===PNG_STORE_B64_END==="
echo "===PNG_ABOUT_B64_START==="
base64 /tmp/v300_about.png
echo "===PNG_ABOUT_B64_END==="

echo "[5/5] Testing Ed25519 Release Manifest Signing & Tamper Rejection..."
mkdir -p /tmp/ed25519_qa
uniload update keygen --private /tmp/ed25519_qa/release.key --public /tmp/ed25519_qa/update.pub
H0="0000000000000000000000000000000000000000000000000000000000000000"
cat <<EOF_MAN > /tmp/ed25519_qa/test-manifest.json
{
  "arch": "x86_64",
  "artifacts": {
    "initramfs": {"filename": "initramfs-x86_64.img", "sha256": "${H0}", "size": 1024, "url": "initramfs-x86_64.img"},
    "squashfs": {"filename": "unicore-rootfs-x86_64.squashfs", "sha256": "${H0}", "size": 1024, "url": "unicore-rootfs-x86_64.squashfs"},
    "vmlinuz": {"filename": "vmlinuz-x86_64", "sha256": "${H0}", "size": 1024, "url": "vmlinuz-x86_64"}
  },
  "channel": "stable",
  "notes": "QA",
  "published_at": "unix:1795670630",
  "schema_version": 1,
  "version": "0.1.0"
}
EOF_MAN
uniload update sign-manifest /tmp/ed25519_qa/test-manifest.json --key /tmp/ed25519_qa/release.key --output /tmp/ed25519_qa/test-manifest.json.sig
uniload update verify-manifest /tmp/ed25519_qa/test-manifest.json --pubkey /tmp/ed25519_qa/update.pub --sig /tmp/ed25519_qa/test-manifest.json.sig --require-signature | grep -q '"signature_status": "verified"'

sed 's/"version": "0.1.0"/"version": "0.9.9"/' /tmp/ed25519_qa/test-manifest.json > /tmp/ed25519_qa/tampered.json
if uniload update verify-manifest /tmp/ed25519_qa/tampered.json --pubkey /tmp/ed25519_qa/update.pub --sig /tmp/ed25519_qa/test-manifest.json.sig --require-signature >/dev/null 2>&1; then
    echo "ERROR: tampered manifest unexpectedly passed signature check"
    exit 1
fi
rm -rf /tmp/ed25519_qa

printf '\n===GATE1_OK===\n'
"""
        script = script.replace("__EXPECTED_OS_VERSION__", EXPECTED_OS_VERSION)
        h.send_script_b64(script)
        out = h.wait_for("\n===GATE1_OK===", 840)
        m = re.search(r"===PNG_B64_START===\s*(.*?)\s*===PNG_B64_END===", out, re.DOTALL)
        if not m:
            raise RuntimeError("Missing screenshot base64 payload in Gate 1 output")
        b64_clean = re.sub(r"\s+", "", m.group(1))
        png_bytes = base64.b64decode(b64_clean)
        os.makedirs(os.path.dirname(SCREENSHOT_DEST), exist_ok=True)
        with open(SCREENSHOT_DEST, "wb") as f:
            f.write(png_bytes)
        dev_m = re.search(r"===PNG_DEV_B64_START===\s*(.*?)\s*===PNG_DEV_B64_END===", out, re.DOTALL)
        if not dev_m:
            raise RuntimeError("Missing Dev & AI screenshot payload in Gate 1 output")
        dev_dest = os.path.join(os.path.dirname(SCREENSHOT_DEST), "desktop_v020.png")
        with open(dev_dest, "wb") as f:
            f.write(base64.b64decode(re.sub(r"\s+", "", dev_m.group(1))))
        cap_m = re.search(r"===PNG_CAP_B64_START===\s*(.*?)\s*===PNG_CAP_B64_END===", out, re.DOTALL)
        if not cap_m:
            raise RuntimeError("Missing v0.5.0 Capture screenshot payload in Gate 1 output")
        cap_dest = os.path.join(os.path.dirname(SCREENSHOT_DEST), "desktop_v050_capture.png")
        with open(cap_dest, "wb") as f:
            f.write(base64.b64decode(re.sub(r"\s+", "", cap_m.group(1))))
        start_m = re.search(r"===PNG_START_B64_START===\s*(.*?)\s*===PNG_START_B64_END===", out, re.DOTALL)
        if not start_m:
            raise RuntimeError("Missing v0.6.0 Start Menu screenshot payload in Gate 1 output")
        start_dest = os.path.join(os.path.dirname(SCREENSHOT_DEST), "desktop_v060_start.png")
        with open(start_dest, "wb") as f:
            f.write(base64.b64decode(re.sub(r"\s+", "", start_m.group(1))))
        retro_m = re.search(r"===PNG_RETRO_B64_START===\s*(.*?)\s*===PNG_RETRO_B64_END===", out, re.DOTALL)
        if not retro_m:
            raise RuntimeError("Missing v0.7.0 Classic 98/XP Game Launcher screenshot payload in Gate 1 output")
        retro_dest = os.path.join(os.path.dirname(SCREENSHOT_DEST), "desktop_v070_retro.png")
        with open(retro_dest, "wb") as f:
            f.write(base64.b64decode(re.sub(r"\s+", "", retro_m.group(1))))
        eco_m = re.search(r"===PNG_ECO_B64_START===\s*(.*?)\s*===PNG_ECO_B64_END===", out, re.DOTALL)
        if not eco_m:
            raise RuntimeError("Missing v0.8.0 Ecosystem Hub screenshot payload in Gate 1 output")
        eco_dest = os.path.join(os.path.dirname(SCREENSHOT_DEST), "desktop_v080_ecosystem.png")
        with open(eco_dest, "wb") as f:
            f.write(base64.b64decode(re.sub(r"\s+", "", eco_m.group(1))))
        games_m = re.search(r"===PNG_GAMES_B64_START===\s*(.*?)\s*===PNG_GAMES_B64_END===", out, re.DOTALL)
        if not games_m:
            raise RuntimeError("Missing v0.9.0 Unified Game Hub screenshot payload in Gate 1 output")
        games_dest = os.path.join(os.path.dirname(SCREENSHOT_DEST), "desktop_v090_games.png")
        with open(games_dest, "wb") as f:
            f.write(base64.b64decode(re.sub(r"\s+", "", games_m.group(1))))
        guide_m = re.search(r"===PNG_GUIDE_B64_START===\s*(.*?)\s*===PNG_GUIDE_B64_END===", out, re.DOTALL)
        if not guide_m:
            raise RuntimeError("Missing v1.0.0 Official User Guide screenshot payload in Gate 1 output")
        guide_dest = os.path.join(os.path.dirname(SCREENSHOT_DEST), "desktop_v100_guide.png")
        with open(guide_dest, "wb") as f:
            f.write(base64.b64decode(re.sub(r"\s+", "", guide_m.group(1))))
        wa_m = re.search(r"===PNG_WEBAPPS_B64_START===\s*(.*?)\s*===PNG_WEBAPPS_B64_END===", out, re.DOTALL)
        if not wa_m:
            raise RuntimeError("Missing v1.1.0 Web Apps & Family Safety screenshot payload in Gate 1 output")
        wa_dest = os.path.join(os.path.dirname(SCREENSHOT_DEST), "desktop_v110_webapps.png")
        with open(wa_dest, "wb") as f:
            f.write(base64.b64decode(re.sub(r"\s+", "", wa_m.group(1))))
        drv_m = re.search(r"===PNG_DRIVERS_B64_START===\s*(.*?)\s*===PNG_DRIVERS_B64_END===", out, re.DOTALL)
        if not drv_m:
            raise RuntimeError("Missing v1.2.0 Universal Hardware & NVIDIA screenshot payload in Gate 1 output")
        drv_dest = os.path.join(os.path.dirname(SCREENSHOT_DEST), "desktop_v120_drivers.png")
        with open(drv_dest, "wb") as f:
            f.write(base64.b64decode(re.sub(r"\s+", "", drv_m.group(1))))
        th_m = re.search(r"===PNG_THEMES_B64_START===\s*(.*?)\s*===PNG_THEMES_B64_END===", out, re.DOTALL)
        if not th_m:
            raise RuntimeError("Missing v1.3.0 10-Theme Desktop Studio screenshot payload in Gate 1 output")
        th_dest = os.path.join(os.path.dirname(SCREENSHOT_DEST), "desktop_v130_themes.png")
        with open(th_dest, "wb") as f:
            f.write(base64.b64decode(re.sub(r"\s+", "", th_m.group(1))))
        and_m = re.search(r"===PNG_ANDROID_B64_START===\s*(.*?)\s*===PNG_ANDROID_B64_END===", out, re.DOTALL)
        if not and_m:
            raise RuntimeError("Missing v1.4.0 Google Play & Android Helper screenshot payload in Gate 1 output")
        and_dest = os.path.join(os.path.dirname(SCREENSHOT_DEST), "desktop_v140_android.png")
        with open(and_dest, "wb") as f:
            f.write(base64.b64decode(re.sub(r"\s+", "", and_m.group(1))))
        quick_m = re.search(r"===PNG_QUICK_B64_START===\s*(.*?)\s*===PNG_QUICK_B64_END===", out, re.DOTALL)
        if not quick_m:
            raise RuntimeError("Missing v1.4.1 Quick Settings screenshot payload in Gate 1 output")
        quick_dest = os.path.join(os.path.dirname(SCREENSHOT_DEST), "desktop_v141_quick.png")
        with open(quick_dest, "wb") as f:
            f.write(base64.b64decode(re.sub(r"\s+", "", quick_m.group(1))))
        prn_m = re.search(r"===PNG_PRINTERS_B64_START===\s*(.*?)\s*===PNG_PRINTERS_B64_END===", out, re.DOTALL)
        if not prn_m:
            raise RuntimeError("Missing v1.4.1 Printers Settings screenshot payload in Gate 1 output")
        prn_dest = os.path.join(os.path.dirname(SCREENSHOT_DEST), "desktop_v141_printers.png")
        with open(prn_dest, "wb") as f:
            f.write(base64.b64decode(re.sub(r"\s+", "", prn_m.group(1))))
        for tag_key, fname, label in [
            ("CPANEL", "desktop_v150_cpanel.png", "v1.5.0 Control Panel"),
            ("DEVMGR", "desktop_v150_devmgr.png", "v1.5.0 Device Manager"),
            ("STORAGE", "desktop_v150_storage.png", "v1.5.0 Storage Manager"),
            ("REGION", "desktop_v150_region.png", "v1.5.0 Region & Keyboard"),
            ("VPN", "desktop_v160_vpn.png", "v1.6.0 AegisTunnel VPN"),
            ("EQ", "desktop_v160_equalizer.png", "v1.6.0 ResonanceFX Equalizer"),
            ("BOOTSPLASH", "desktop_v210_bootsplash.png", "v3.0.0 Crystal Strawberry 30 FPS Boot Splash"),
            ("CLEAN", "desktop_v210_clean_desktop.png", "v3.0.0 Clean Fragaria Desktop with Native Icons"),
            ("START_DARK", "desktop_v210_start_dark.png", "v3.0.0 Frameless Fragaria Start Menu"),
            ("QUICK_DARK", "desktop_v210_quick_dark.png", "v3.0.0 Frameless Quick Settings"),
            ("CENTER", "desktop_v210_center.png", "v3.0.0 Fragaria Center Left Sidebar"),
            ("RETRO_SUITE", "desktop_v220_retro_suite.png", "v3.0.0 Advanced Compatibility Suite"),
            ("STORE", "desktop_v220_store.png", "v3.0.0 Fragaria Store (Consumer Apps)"),
            ("ABOUT", "desktop_v300_about.png", "v3.0.0 About Fragaria OS & Developer Attribution"),
        ]:
            mm = re.search(
                rf"===PNG_{tag_key}_B64_START===\s*(.*?)\s*===PNG_{tag_key}_B64_END===",
                out,
                re.DOTALL,
            )
            if not mm:
                raise RuntimeError(f"Missing {label} screenshot payload in Gate 1 output")
            with open(os.path.join(os.path.dirname(SCREENSHOT_DEST), fname), "wb") as f:
                f.write(base64.b64decode(re.sub(r"\s+", "", mm.group(1))))
        print(f"    [PASS] Gate 1 passed! 28 Screenshots saved in {os.path.dirname(SCREENSHOT_DEST)}")
    finally:
        h.close()


def gate2_uefi_boot():
    print("\n=== GATE 2: UEFI Firmware ISO Boot (EDK2 OVMF + Shim/MOK-Signed GRUB) ===")
    if not os.path.isfile(OVMF_BIOS):
        raise FileNotFoundError(f"EDK2 UEFI firmware not found: {OVMF_BIOS}")
    with tempfile.TemporaryDirectory(prefix="unicore_uefi_qa_") as tmpdir:
        uefi_args = [
            "-name", "UniCore-QA-UEFI",
            "-drive", f"if=pflash,format=raw,readonly=on,file={OVMF_BIOS}",
        ]
        if os.name != "nt" and OVMF_VARS and os.path.isfile(OVMF_VARS):
            vars_copy = os.path.join(tmpdir, "OVMF_VARS.fd")
            shutil.copyfile(OVMF_VARS, vars_copy)
            uefi_args += ["-drive", f"if=pflash,format=raw,file={vars_copy}"]
        uefi_args += [
            "-m", "2048",
            "-smp", "2",
            "-accel", DEFAULT_ACCEL,
            "-vga", "std",
            "-cdrom", ISO_PATH,
            "-boot", "d",
            "-display", "none",
            "-serial", "stdio",
            "-monitor", "none",
            "-no-reboot",
        ]
        h = SerialHarness(uefi_args, "Gate2-UEFI")
        try:
            wait_for_shell(h, 240)
            script = r"""#!/bin/sh
set -eu
test -d /sys/firmware/efi
. /mnt/unicore-boot.env
[ "${UNICORE_BOOT_MODE}" = "live" ]
test -f /mnt/unicore-media/ENROLL_UNICORE_MOK.cer
test -f /mnt/unicore-media/EFI/BOOT/BOOTX64.EFI
test -f /mnt/unicore-media/EFI/BOOT/grubx64.efi
/usr/libexec/unicore-secureboot status | grep -q '^uefi=1$'
/usr/libexec/unicore-secureboot status | grep -q '^shim_bundled=1$'
uname -r
printf '\n===GATE2_OK===\n'
"""
            h.send_script_b64(script, "/tmp/qa_uefi.sh")
            h.wait_for("\n===GATE2_OK===", 90)
            print("    [PASS] Gate 2 passed! UEFI EDK2 + shim + MOK-signed GRUB boot verified (/sys/firmware/efi active).")
        finally:
            h.close()


def gate3_legacy_2005():
    print("\n=== GATE 3: 2005 Legacy PC Simulation (512 MB RAM, 1 vCPU, no SSE4.2/AVX) ===")
    h = SerialHarness(
        [
            "-name", "UniCore-QA-2005",
            "-m", "512",
            "-smp", "1",
            "-cpu", "qemu64,-sse4.2,-avx,-avx2",
            "-accel", "tcg",
            "-vga", "std",
            "-cdrom", ISO_PATH,
            "-boot", "d",
            "-display", "none",
            "-serial", "stdio",
            "-monitor", "none",
            "-no-reboot",
        ],
        "Gate3-2005",
    )
    try:
        wait_for_shell(h, 240)
        script = r"""#!/bin/sh
set -eu
uniload hw-profile --env
uniload hw-profile --env | grep -q '^UNICORE_HW_TIER=legacy_ultra$'
uniload hw-profile --env | grep -q '^UNICORE_LIGHTWEIGHT_SHELL=1$'
grep -q 'zram0' /proc/swaps
/usr/bin/unicore-center --check
printf '\n===GATE3_OK===\n'
"""
        h.send_script_b64(script, "/tmp/qa_2005.sh")
        h.wait_for("\n===GATE3_OK===", 90)
        print("    [PASS] Gate 3 passed! 2005 512 MB RAM legacy_ultra profile + zram0 + unicore-center --check OK.")
    finally:
        h.close()


def gate4_host_artifacts():
    print("\n=== GATE 4: Host ISO SHA-256, Manifest Validity & USB Flasher Helper ===")
    if os.name == "nt":
        ps_res = subprocess.run(
            [
                "powershell",
                "-ExecutionPolicy",
                "Bypass",
                "-File",
                os.path.join(REPO_ROOT, "scripts", "write-usb-windows.ps1"),
                "-VerifyOnly",
            ],
            capture_output=True,
            text=True,
        )
        if ps_res.returncode != 0:
            raise RuntimeError(f"write-usb-windows.ps1 failed:\n{ps_res.stdout}\n{ps_res.stderr}")
        print(ps_res.stdout.strip())

        man_res = subprocess.run(
            [
                "powershell",
                "-ExecutionPolicy",
                "Bypass",
                "-File",
                os.path.join(REPO_ROOT, "scripts", "cargo-dev.ps1"),
                "run",
                "-q",
                "-p",
                "uniload",
                "--",
                "update",
                "verify-manifest",
                MANIFEST_PATH,
                "--allow-unsigned",
            ],
            cwd=REPO_ROOT,
            capture_output=True,
            text=True,
        )
        if man_res.returncode != 0 or '"valid": true' not in man_res.stdout:
            raise RuntimeError(f"Manifest check failed:\n{man_res.stdout}\n{man_res.stderr}")
    else:
        with open(SHA_PATH, "r", encoding="utf-8") as f:
            expected_sha = f.read().strip().split()[0].lower()
        h = hashlib.sha256()
        with open(ISO_PATH, "rb") as f:
            for chunk in iter(lambda: f.read(1048576), b""):
                h.update(chunk)
        actual_sha = h.hexdigest().lower()
        if actual_sha != expected_sha:
            raise RuntimeError(f"ISO SHA-256 mismatch: {actual_sha} != {expected_sha}")
        with open(MANIFEST_PATH, "r", encoding="utf-8") as f:
            man = json.load(f)
        if man.get("version") != EXPECTED_OS_VERSION or man.get("arch") != "x86_64":
            raise RuntimeError(f"Unexpected manifest metadata: {man}")
        print(f"    Verified ISO SHA-256 ({actual_sha}) & manifest v{man['version']} ({man['arch']})")
    print("    [PASS] Gate 4 passed! ISO SHA-256 & manifest valid.")


def gate5_ventoy_usb_xhci():
    print("\n=== GATE 5: Ventoy USB 3.0 xHCI + Internal NVMe Simulation (exFAT/NTFS3/ISO Loopback) ===")
    with tempfile.TemporaryDirectory(prefix="unicore_ventoy_qa_") as tmpdir:
        nvme_img = os.path.join(tmpdir, "nvme_dummy.qcow2")
        usb_img = os.path.join(tmpdir, "ventoy_usb.qcow2")
        subprocess.run([QEMU_IMG_BIN, "create", "-f", "qcow2", nvme_img, "128M"], check=True, stdout=subprocess.DEVNULL)
        subprocess.run([QEMU_IMG_BIN, "create", "-f", "qcow2", usb_img, "2G"], check=True, stdout=subprocess.DEVNULL)

        # Phase 5A: Populate a simulated Ventoy USB stick (MBR FAT32 label=Ventoy with /ISO/unicore-os-x86_64.iso)
        h_prep = SerialHarness(
            [
                "-name", "UniCore-QA-Ventoy-Prep",
                "-m", "2048",
                "-smp", "2",
                "-accel", DEFAULT_ACCEL,
                "-vga", "none",
                "-cdrom", ISO_PATH,
                "-boot", "d",
                "-drive", f"file={usb_img},if=virtio,format=qcow2",
                "-display", "none",
                "-serial", "stdio",
                "-monitor", "none",
                "-no-reboot",
            ],
            "Gate5-Ventoy-Prep",
        )
        try:
            wait_for_shell(h_prep, 240)
            prep_script = r"""#!/bin/sh
set -eu
parted -s /dev/vda mklabel msdos mkpart primary fat32 1MiB 100%
partprobe /dev/vda 2>/dev/null || true
tries=0
while [ ! -b /dev/vda1 ] && [ "${tries}" -lt 30 ]; do sleep 0.2; tries=$((tries + 1)); done
test -b /dev/vda1
mkfs.vfat -F 32 -n Ventoy /dev/vda1
mkdir -p /mnt/ventoy_prep
mount -t vfat /dev/vda1 /mnt/ventoy_prep
mkdir -p /mnt/ventoy_prep/ISO
dd if=/dev/sr0 of=/mnt/ventoy_prep/ISO/unicore-os-x86_64.iso bs=4M
sync
ls -lh /mnt/ventoy_prep/ISO/unicore-os-x86_64.iso
umount /mnt/ventoy_prep
sync
printf '\n===GATE5_PREP_OK===\n'
"""
            h_prep.send_script_b64(prep_script, "/tmp/qa_ventoy_prep.sh")
            h_prep.wait_for("\n===GATE5_PREP_OK===", 300)
        finally:
            h_prep.close()

        # Phase 5B: Boot vmlinuz+initrd directly (as Ventoy GRUB does) with internal NVMe + USB 3.0 xHCI Ventoy drive
        h_boot = SerialHarness(
            [
                "-name", "UniCore-QA-Ventoy-Boot",
                "-m", "2048",
                "-smp", "2",
                "-accel", DEFAULT_ACCEL,
                "-vga", "std",
                "-kernel", VMLINUZ_PATH,
                "-initrd", INITRD_PATH,
                "-append", "console=ttyS0",
                "-drive", f"id=nvme0,file={nvme_img},if=none,format=qcow2",
                "-device", "nvme,serial=ASUS_NVME,drive=nvme0",
                "-device", "qemu-xhci,id=xhci",
                "-drive", f"id=usb0,file={usb_img},if=none,format=qcow2",
                "-device", "usb-storage,bus=xhci.0,drive=usb0",
                "-display", "none",
                "-serial", "stdio",
                "-monitor", "none",
                "-no-reboot",
            ],
            "Gate5-Ventoy-Boot",
        )
        try:
            wait_for_shell(h_boot, 240)
            boot_log = h_boot.get_buf()
            if "can't create /dev/null" in boot_log:
                raise RuntimeError("Regressed early /dev/null warning in initramfs /init!")
            verify_script = r"""#!/bin/sh
set -eu
cat /mnt/unicore-boot.env
. /mnt/unicore-boot.env
[ "${UNICORE_BOOT_MODE}" = "live" ]
[ "${UNICORE_BOOT_ISO}" = "/ISO/unicore-os-x86_64.iso" ]
test -f /mnt/unicore-media/unicore/unicore-rootfs-x86_64.squashfs
test -f /mnt/unicore-media/boot/vmlinuz-x86_64
test -f /mnt/unicore-iso-host/ISO/unicore-os-x86_64.iso
test -b /dev/nvme0n1
grep -qw exfat /proc/filesystems
grep -qw ntfs3 /proc/filesystems
printf '\n===GATE5_OK===\n'
"""
            h_boot.send_script_b64(verify_script, "/tmp/qa_ventoy_verify.sh")
            h_boot.wait_for("\n===GATE5_OK===", 90)
            print("    [PASS] Gate 5 passed! Ventoy USB 3.0 xHCI ISO loopback + internal NVMe + exfat/ntfs3 verified.")
        finally:
            h_boot.close()


def main():
    if not os.path.isfile(ISO_PATH):
        raise FileNotFoundError(f"Missing ISO: {ISO_PATH}")
    requested = set(sys.argv[1:]) if len(sys.argv) > 1 else {"1", "2", "3", "4", "5"}
    if "4" in requested:
        gate4_host_artifacts()
    if "1" in requested:
        gate1_bios_phase20d_and_ed25519()
    if "2" in requested:
        gate2_uefi_boot()
    if "3" in requested:
        gate3_legacy_2005()
    if "5" in requested:
        gate5_ventoy_usb_xhci()
    print("\n============================================================")
    print("ALL REQUESTED RELEASE QA MATRIX GATES PASSED SUCCESSFULLY!")
    print("============================================================")


if __name__ == "__main__":
    main()

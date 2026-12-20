# NX Boot · test builds

[Download test releases and corresponding source](https://github.com/easyworld/NXBoot-Releases/releases) · [Signed compatibility database](https://github.com/easyworld/NXBoot-Database)

For Switch 1 hardware testing only. Back up your SD card and keep a separate known-good loader. Merge the SD ZIP at the card root and launch `bootloader/payloads/NXBoot.bin` (0.13.0 and later). Requires an existing compatible Hekate setup for OS launch. No console keys or wireless firmware are distributed.

Older releases use `WiFiDownloader.bin`. An online GUI update keeps that working entry and any existing boot shortcuts. To switch to the new filename, use the SD ZIP and select `NXBoot.bin` in your injector or boot configuration. Keep the old entry until you have verified the new one.

### Network and time

Choose 记住并连接 to remember one WPA2 network on this SD card after a successful connection. 仅本次 leaves the previous profile unchanged. Entering an update screen attempts the remembered network once. Offline boot does not require Wi-Fi. Use 高级选项 → 网络与时间 to disable automatic connections, forget the network or select the Hekate standard time zone.

The saved profile contains a reusable network credential. It is sealed with a board-specific value derived from public chip identifiers. Anyone with access to both the card and that device may be able to recover it. Keep `nxwifi/wifi.dat` and its temporary copies private. Use 忘记网络 before sharing a card. Do not distribute personal SD card backups.

After multi-source time synchronization and a validated catalog check, NX Boot caches a UTC reference for the current console. It can adjust the existing time offset in `bootloader/nyx.ini` if the standard time zone can be recognized or is chosen manually. It preserves the existing summer time setting. It leaves the hardware RTC alone.

The GUI ZIP is for the online updater only. It replaces nxwifi/gui.bin while leaving the recovery loader intact. Hold VOL+ when starting the payload to try nxwifi/rescue.bin after an update. VOL- skips the GUI. Test releases can contain bugs. No warranty.

Each release includes a corresponding source archive with rebuild.sh and license notices. Based on HWTest-RCM and Hekate with modifications for launch selection, networking, signed updates and rollback. See licenses/ and individual source files for third-party notices. This repository is for releases only.
Chinese UI glyphs are included in hw/gui/zh11.c. To regenerate in hw/gui, run python3 ../tools/font11.py /path/to/NotoSansCJKsc-Medium.otf using Pillow. See licenses/Noto-OFL.txt. Font SHA-256 ca094f6b0001fb048ca39ddd797a0cdb0179e1e55c6561e111c49c3e6a61d7b7.

## One-click updates in 0.12.0

Select 一键更新 and join Wi-Fi once. Connecting authorizes automatic installation of updates for the detected components on the SD card. It can replace bundled utilities, reboot payloads, and the NX Boot test GUI. Back up the card first. The console system software is left alone. Do not remove the card or power off during installation.

* The downloader initializes the network, clock and CA context once and checks the signed catalog over HTTPS. It uses separate asset requests for newer installed versions. Each signed size is limited to 8 MiB and has a separate buffer, SHA-256 and restart checkpoint.
* The database is embedded in the catalog. After all transfers complete the launcher verifies the catalog again, applies newer signed rules, and rechecks system compatibility. A missing or unreadable version is skipped. Automatic updates require at least one confirmed target for Atmosphere and Hekate and must preserve previously supported targets under the loaded rules.
* Software is staged and read back before installation. Hekate is installed first, followed by Atmosphere and then NX Boot. Backups and recovery journals are independent. An error stops the queue. Previously committed components stay installed. Reboot to allow interrupted recovery, then repeat the check to finish outstanding updates.
* 高级选项 → 单项更新 allows separate downloads, manual installation and rollback of software. The compatibility data tile refreshes signed rules. Its internal revision and catalog sequence are hidden in the interface.
* The three DRAM buffers occupy [0xA0800000, 0xA2000000). CPU0 publishes committed bytes after cache cleaning. The BPMP reads only published prefixes and handles SD writes. The payload and GUI share wifi_mbox.h.

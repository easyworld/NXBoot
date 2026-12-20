# NX Boot · test builds

[Download test releases and corresponding source](https://github.com/easyworld/NXBoot-Releases/releases) · [Signed compatibility database](https://github.com/easyworld/NXBoot-Database)

For Switch 1 hardware testing only. Back up your SD card and keep a separate known-good loader. Use the SD ZIP for initial installation. Merge at the card root and launch bootloader/payloads/WiFiDownloader.bin. Requires an existing compatible Hekate setup for OS launch. No console keys or wireless firmware are distributed.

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

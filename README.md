# NX Boot · test builds

[Download test releases and corresponding source](https://github.com/easyworld/NXBoot-Releases/releases) · [Signed compatibility database](https://github.com/easyworld/NXBoot-Database)

For Switch 1 hardware testing only. Back up your SD card and keep a separate known-good loader. Use the SD ZIP for initial installation. Merge at the card root and launch bootloader/payloads/WiFiDownloader.bin. Requires an existing compatible Hekate setup for OS launch. No console keys or wireless firmware are distributed.

The GUI ZIP is for the online updater only. It replaces nxwifi/gui.bin while leaving the recovery loader intact. Hold VOL+ when starting the payload to try nxwifi/rescue.bin after an update. VOL- skips the GUI. Test releases can contain bugs. No warranty.

Each release includes a corresponding source archive with rebuild.sh and license notices. Based on HWTest-RCM and Hekate with modifications for launch selection, networking, signed updates and rollback. See licenses/ and individual source files for third-party notices. This repository is for releases only.
Chinese UI glyphs are included in hw/gui/zh11.c. To regenerate in hw/gui, run python3 ../tools/font11.py /path/to/NotoSansCJKsc-Medium.otf using Pillow. See licenses/Noto-OFL.txt. Font SHA-256 ca094f6b0001fb048ca39ddd797a0cdb0179e1e55c6561e111c49c3e6a61d7b7.

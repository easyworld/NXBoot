# NX Boot · test builds

[Download test releases and corresponding source](https://github.com/easyworld/NXBoot-Releases/releases) · [Signed compatibility database](https://github.com/easyworld/NXBoot-Database)

For Switch 1 hardware testing only. Back up your SD card and keep a separate known-good loader. Merge the SD ZIP at the card root and launch `bootloader/payloads/NXBoot.bin` (0.13.0 and later). Requires an existing compatible Hekate setup for OS launch. No console keys or wireless firmware are distributed.

Older releases use `WiFiDownloader.bin`. An online GUI update keeps that working entry and any existing boot shortcuts. To switch to the new filename, use the SD ZIP and select `NXBoot.bin` in your injector or boot configuration. Keep the old entry until you have verified the new one.

### 0.15.0 HOS detection and Wi-Fi

The physical and stock entries share one sysMMC reading. Each partition or file emuMMC has a separate result and is rechecked before launch. The stock build uses BOOT0 estimates, including single-version rows. A range must be fully covered by both component rules. Unknown targets stay unavailable without blocking supported ones.

The optional linked `trusted_hos15` provider is reserved for directly accessible, current and target-verified version metadata. No such provider is present in this RCM build. A simulated provider is used only for regression tests. There is no user-supplied SD version override.

Select 记住并连接 to save after authentication and a confirmed DHCP lease, even if the subsequent download fails. Entering an online feature tries the saved profile and retries one failed association or lease. The offline home screen leaves the radio off. A damaged profile or one belonging to another board is protected from automatic replacement. Use 忘记网络 only when ready to remove the old record.

From the unpacked source root, run `python3 tests/hostest15.py` and `python3 tests/reconnect15test.py` on a POSIX host with GCC and UBSan. The DHCP state machine also has its own test in `hw/host_tools/test_net.c`.

### SD layout and download source since 0.14.0

A complete installation uses `nxboot/gui.bin`, `nxboot/compat.db`, `nxboot/wlan_fw.bin` and `nxboot/wlan_nvram.txt`. An existing valid pair of wireless files in `hwtest/` can be copied together automatically on first wireless use if both new paths are empty. The old pair stays on the card. Conflicting or partial pairs are never combined. Known settings, download checkpoints and time caches from `nxwifi/` migrate where possible. Keep the old directory until the new loader and recovery entry have been tested.

GitHub remains the default. To use an alternative, select 高级选项 → 网络与时间 → 下载源 or copy `nxboot/config.example.ini` to `nxboot/config.ini` and set `source=custom`, `custom_url=https://mirror.example.com/` and optionally `token=...`. The alias `cloudflare` also needs an explicit URL. Use a DNS name with a supported public TLS chain and no port, query, fragment, user info or redirects. Test mode validates the signed catalog on the custom server with no GitHub fallback. Updates allow fallback unless `fallback_github=0`. Credentials are never forwarded during fallback. Changing the address in the UI clears the token. Keep your configuration and temporary copies private.

Connection settings include `connect_timeout` (3–30 seconds) and `retry_count` (0–4). The optional network and time fields in the example override remembered preferences. Timezone accepts `auto` or a standard offset such as `+08:00`. An invalid configuration stops the network operation without overwriting the file. Offline boot remains available.

### Network and time

Choose 记住并连接 to remember one WPA2 network on this SD card after a successful connection. 仅本次 leaves the previous profile unchanged. Entering an update screen attempts the remembered network once. Offline boot does not require Wi-Fi. Use 高级选项 → 网络与时间 to disable automatic connections, forget the network or select the Hekate standard time zone.

The saved profile contains a reusable network credential. It is sealed with a board-specific value derived from public chip identifiers. Anyone with access to both the card and that device may be able to recover it. Keep `nxboot/wifi.dat`, legacy `nxwifi/wifi.dat` and its temporary copies private. Use 忘记网络 before sharing a card. Do not distribute personal SD card backups.

After multi-source time synchronization and a validated catalog check, NX Boot caches a UTC reference for the current console. It can adjust the existing time offset in `bootloader/nyx.ini` if the standard time zone can be recognized or is chosen manually. It preserves the existing summer time setting. It leaves the hardware RTC alone.

The GUI ZIP is for the online updater only. Its internal `nxwifi/gui.bin` name remains compatible with older clients. It replaces the running installation's GUI in `nxboot/` or the legacy `nxwifi/` directory and keeps the loader untouched. Hold VOL+ on startup to try the rescue image. VOL- skips the GUI. Test releases can contain bugs. No warranty.

Each release includes a corresponding source archive with rebuild.sh and license notices. Based on HWTest-RCM and Hekate with modifications for launch selection, networking, signed updates and rollback. See licenses/ and individual source files for third-party notices. This repository is for releases only.

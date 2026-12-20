# Offline compatibility baseline

Revision 2 includes 32 BOOT0 date ranges, 33 Atmosphère versions and 34 Hekate versions. This is the evidence snapshot used to initialize older installations. New releases continue to be checked independently by the scheduled workflow. See the [offline manifest](manifest.json) and [current rules](https://github.com/easyworld/NXBoot-Database/blob/main/rules.json).

Each row applies to one exact component version. The existing project policy uses HOS 1.0.0 as the floor. The listed HOS ceiling is an upper bound for that version, subject to the installed package header and the console's entire estimated range. For example, a 23.5.0 ceiling does not establish support for an estimate of 23.5.0 through 23.6.0. Binary identity, boot entry selection and hardware behavior require separate checks.

## Atmosphère

The official ZIP's package3 build version, commit prefix and HOS ceiling were checked against the source header at the asset build commit. The official SHA-256 digest was also checked where supplied. Earlier releases that predate GitHub's asset digests were used for offline version metadata only. The online downloader still requires a signed asset digest.

Releases marked as prereleases were omitted. Versions 1.5.0, 1.7.0 and 1.8.0 retained an older tag suffix, but the release API, release notes and published package identify official builds. Version 1.3.0 was omitted because the package3 commit identifier did not match the asset's build commit.

| Release | Maximum HOS | Build commit |
| --- | --- | --- |
| [1.12.3](https://github.com/Atmosphere-NX/Atmosphere/releases/tag/1.12.3) | 23.6.0 | [5a18bc2f0](https://github.com/Atmosphere-NX/Atmosphere/commit/5a18bc2f0) |
| [1.12.2](https://github.com/Atmosphere-NX/Atmosphere/releases/tag/1.12.2) | 23.5.0 | [4e3f37038](https://github.com/Atmosphere-NX/Atmosphere/commit/4e3f37038) |
| [1.12.1](https://github.com/Atmosphere-NX/Atmosphere/releases/tag/1.12.1) | 23.0.1 | [6b0c077b4](https://github.com/Atmosphere-NX/Atmosphere/commit/6b0c077b4) |
| [1.12.0](https://github.com/Atmosphere-NX/Atmosphere/releases/tag/1.12.0) | 23.0.0 | [28d6a2e11](https://github.com/Atmosphere-NX/Atmosphere/commit/28d6a2e11) |
| [1.11.2](https://github.com/Atmosphere-NX/Atmosphere/releases/tag/1.11.2) | 22.5.0 | [5388824be](https://github.com/Atmosphere-NX/Atmosphere/commit/5388824be) |
| [1.11.1](https://github.com/Atmosphere-NX/Atmosphere/releases/tag/1.11.1) | 22.1.0 | [d04c20a04](https://github.com/Atmosphere-NX/Atmosphere/commit/d04c20a04) |
| [1.11.0](https://github.com/Atmosphere-NX/Atmosphere/releases/tag/1.11.0) | 22.0.0 | [931e3c37f](https://github.com/Atmosphere-NX/Atmosphere/commit/931e3c37f) |
| [1.10.2](https://github.com/Atmosphere-NX/Atmosphere/releases/tag/1.10.2) | 21.2.0 | [eb34f9789](https://github.com/Atmosphere-NX/Atmosphere/commit/eb34f9789) |
| [1.10.1](https://github.com/Atmosphere-NX/Atmosphere/releases/tag/1.10.1) | 21.1.0 | [21c0f75a2](https://github.com/Atmosphere-NX/Atmosphere/commit/21c0f75a2) |
| [1.9.5](https://github.com/Atmosphere-NX/Atmosphere/releases/tag/1.9.5) | 20.5.0 | [de9b02007](https://github.com/Atmosphere-NX/Atmosphere/commit/de9b02007) |
| [1.9.4](https://github.com/Atmosphere-NX/Atmosphere/releases/tag/1.9.4) | 20.4.0 | [d7936d3fa](https://github.com/Atmosphere-NX/Atmosphere/commit/d7936d3fa) |
| [1.9.3](https://github.com/Atmosphere-NX/Atmosphere/releases/tag/1.9.3) | 20.3.0 | [8b8e4438e](https://github.com/Atmosphere-NX/Atmosphere/commit/8b8e4438e) |
| [1.9.2](https://github.com/Atmosphere-NX/Atmosphere/releases/tag/1.9.2) | 20.2.0 | [af859d9e6](https://github.com/Atmosphere-NX/Atmosphere/commit/af859d9e6) |
| [1.9.1](https://github.com/Atmosphere-NX/Atmosphere/releases/tag/1.9.1) | 20.1.0 | [b11850b3a](https://github.com/Atmosphere-NX/Atmosphere/commit/b11850b3a) |
| [1.8.0](https://github.com/Atmosphere-NX/Atmosphere/releases/tag/1.8.0-prerelease) | 19.0.0 | [c6014b533](https://github.com/Atmosphere-NX/Atmosphere/commit/c6014b533) |
| [1.7.1](https://github.com/Atmosphere-NX/Atmosphere/releases/tag/1.7.1) | 18.1.0 | [39c201e37](https://github.com/Atmosphere-NX/Atmosphere/commit/39c201e37) |
| [1.7.0](https://github.com/Atmosphere-NX/Atmosphere/releases/tag/1.7.0-prerelease) | 18.0.0 | [35d93a7c4](https://github.com/Atmosphere-NX/Atmosphere/commit/35d93a7c4) |
| [1.6.2](https://github.com/Atmosphere-NX/Atmosphere/releases/tag/1.6.2) | 17.0.0 | [f7bf379cf](https://github.com/Atmosphere-NX/Atmosphere/commit/f7bf379cf) |
| [1.5.5](https://github.com/Atmosphere-NX/Atmosphere/releases/tag/1.5.5) | 16.1.0 | [4fe9a89ab](https://github.com/Atmosphere-NX/Atmosphere/commit/4fe9a89ab) |
| [1.5.4](https://github.com/Atmosphere-NX/Atmosphere/releases/tag/1.5.4) | 16.0.3 | [3cb54e2b4](https://github.com/Atmosphere-NX/Atmosphere/commit/3cb54e2b4) |
| [1.5.3](https://github.com/Atmosphere-NX/Atmosphere/releases/tag/1.5.3) | 16.0.3 | [85c23b578](https://github.com/Atmosphere-NX/Atmosphere/commit/85c23b578) |
| [1.5.2](https://github.com/Atmosphere-NX/Atmosphere/releases/tag/1.5.2) | 16.0.1 | [434c8cefc](https://github.com/Atmosphere-NX/Atmosphere/commit/434c8cefc) |
| [1.5.1](https://github.com/Atmosphere-NX/Atmosphere/releases/tag/1.5.1) | 16.0.0 | [8274081e3](https://github.com/Atmosphere-NX/Atmosphere/commit/8274081e3) |
| [1.5.0](https://github.com/Atmosphere-NX/Atmosphere/releases/tag/1.5.0-prerelease) | 16.0.0 | [356d89244](https://github.com/Atmosphere-NX/Atmosphere/commit/356d89244) |
| [1.4.1](https://github.com/Atmosphere-NX/Atmosphere/releases/tag/1.4.1) | 15.0.1 | [7a69f2f06](https://github.com/Atmosphere-NX/Atmosphere/commit/7a69f2f06) |
| [1.4.0](https://github.com/Atmosphere-NX/Atmosphere/releases/tag/1.4.0) | 15.0.0 | [36a33617a](https://github.com/Atmosphere-NX/Atmosphere/commit/36a33617a) |
| [1.3.2](https://github.com/Atmosphere-NX/Atmosphere/releases/tag/1.3.2) | 14.1.1 | [e96972c93](https://github.com/Atmosphere-NX/Atmosphere/commit/e96972c93) |
| [1.3.1](https://github.com/Atmosphere-NX/Atmosphere/releases/tag/1.3.1) | 14.1.0 | [62eb4d698](https://github.com/Atmosphere-NX/Atmosphere/commit/62eb4d698) |
| [1.2.6](https://github.com/Atmosphere-NX/Atmosphere/releases/tag/1.2.6) | 13.2.1 | [173d5c2d3](https://github.com/Atmosphere-NX/Atmosphere/commit/173d5c2d3) |
| [1.2.5](https://github.com/Atmosphere-NX/Atmosphere/releases/tag/1.2.5) | 13.2.0 | [1019bc54e](https://github.com/Atmosphere-NX/Atmosphere/commit/1019bc54e) |
| [1.2.4](https://github.com/Atmosphere-NX/Atmosphere/releases/tag/1.2.4) | 13.1.0 | [e256261b8](https://github.com/Atmosphere-NX/Atmosphere/commit/e256261b8) |
| [1.2.3](https://github.com/Atmosphere-NX/Atmosphere/releases/tag/1.2.3) | 13.1.0 | [409a48ec7](https://github.com/Atmosphere-NX/Atmosphere/commit/409a48ec7) |
| [1.2.2](https://github.com/Atmosphere-NX/Atmosphere/releases/tag/1.2.2) | 13.1.0 | [b9c90b923](https://github.com/Atmosphere-NX/Atmosphere/commit/b9c90b923) |

## Hekate

The HOS bound comes from each official release's stated support. For this historical review the bootloader and Nyx package dates and starting versions were checked against the current date table up to that bound. Older timestamps use the first eight digits. Each tag's FS and exFAT identification rows were compared with the corresponding entries up to that HOS bound in the [6.5.6 reference table](https://github.com/CTCaer/hekate/blob/9bd664520bfb9a82c49924168b3120cf83678780/bootloader/hos/pkg2_patches.inl). Several HOS updates reused existing FS rows. This retrospective check uses later evidence. Live release checks retain the stricter source and release agreement requirement.

| Release | Maximum HOS | Tag commit |
| --- | --- | --- |
| [6.5.6](https://github.com/CTCaer/hekate/releases/tag/v6.5.6) | 23.6.0 | [9bd664520](https://github.com/CTCaer/hekate/commit/9bd664520) |
| [6.5.5](https://github.com/CTCaer/hekate/releases/tag/v6.5.5) | 23.5.0 | [9593272c5](https://github.com/CTCaer/hekate/commit/9593272c5) |
| [6.5.4](https://github.com/CTCaer/hekate/releases/tag/v6.5.4) | 23.0.1 | [45cd81ed0](https://github.com/CTCaer/hekate/commit/45cd81ed0) |
| [6.5.3](https://github.com/CTCaer/hekate/releases/tag/v6.5.3) | 22.5.0 | [e487de8fd](https://github.com/CTCaer/hekate/commit/e487de8fd) |
| [6.5.2](https://github.com/CTCaer/hekate/releases/tag/v6.5.2) | 22.1.0 | [e26b941f9](https://github.com/CTCaer/hekate/commit/e26b941f9) |
| [6.5.1](https://github.com/CTCaer/hekate/releases/tag/v6.5.1) | 21.2.0 | [9c62a590f](https://github.com/CTCaer/hekate/commit/9c62a590f) |
| [6.5.0](https://github.com/CTCaer/hekate/releases/tag/v6.5.0) | 21.2.0 | [3af777f83](https://github.com/CTCaer/hekate/commit/3af777f83) |
| [6.4.2](https://github.com/CTCaer/hekate/releases/tag/v6.4.2) | 21.1.0 | [6207a783d](https://github.com/CTCaer/hekate/commit/6207a783d) |
| [6.4.1](https://github.com/CTCaer/hekate/releases/tag/v6.4.1) | 21.0.0 | [50ac32fd4](https://github.com/CTCaer/hekate/commit/50ac32fd4) |
| [6.4.0](https://github.com/CTCaer/hekate/releases/tag/v6.4.0) | 21.0.0 | [8e813ae8b](https://github.com/CTCaer/hekate/commit/8e813ae8b) |
| [6.3.1](https://github.com/CTCaer/hekate/releases/tag/v6.3.1) | 20.5.0 | [5e8b01f72](https://github.com/CTCaer/hekate/commit/5e8b01f72) |
| [6.3.0](https://github.com/CTCaer/hekate/releases/tag/v6.3.0) | 20.0.1 | [47f8f3d6d](https://github.com/CTCaer/hekate/commit/47f8f3d6d) |
| [6.2.2](https://github.com/CTCaer/hekate/releases/tag/v6.2.2) | 19.0.1 | [3250b2e32](https://github.com/CTCaer/hekate/commit/3250b2e32) |
| [6.2.1](https://github.com/CTCaer/hekate/releases/tag/v6.2.1) | 18.1.0 | [5c39d04ca](https://github.com/CTCaer/hekate/commit/5c39d04ca) |
| [6.2.0](https://github.com/CTCaer/hekate/releases/tag/v6.2.0) | 18.1.0 | [c321d3508](https://github.com/CTCaer/hekate/commit/c321d3508) |
| [6.1.1](https://github.com/CTCaer/hekate/releases/tag/v6.1.1) | 18.0.1 | [9e1b2ee57](https://github.com/CTCaer/hekate/commit/9e1b2ee57) |
| [6.1.0](https://github.com/CTCaer/hekate/releases/tag/v6.1.0) | 17.0.1 | [29d1e4a80](https://github.com/CTCaer/hekate/commit/29d1e4a80) |
| [6.0.7](https://github.com/CTCaer/hekate/releases/tag/v6.0.7) | 17.0.1 | [226b30b57](https://github.com/CTCaer/hekate/commit/226b30b57) |
| [6.0.6](https://github.com/CTCaer/hekate/releases/tag/v6.0.6) | 16.1.0 | [e5a22230b](https://github.com/CTCaer/hekate/commit/e5a22230b) |
| [6.0.5](https://github.com/CTCaer/hekate/releases/tag/v6.0.5) | 16.0.3 | [0215d1640](https://github.com/CTCaer/hekate/commit/0215d1640) |
| [6.0.4](https://github.com/CTCaer/hekate/releases/tag/v6.0.4) | 16.0.3 | [937ab52d1](https://github.com/CTCaer/hekate/commit/937ab52d1) |
| [6.0.3](https://github.com/CTCaer/hekate/releases/tag/v6.0.3) | 16.0.2 | [ded959c44](https://github.com/CTCaer/hekate/commit/ded959c44) |
| [6.0.2](https://github.com/CTCaer/hekate/releases/tag/v6.0.2) | 16.0.1 | [5bdf323e5](https://github.com/CTCaer/hekate/commit/5bdf323e5) |
| [6.0.1](https://github.com/CTCaer/hekate/releases/tag/v6.0.1) | 15.0.1 | [f9e99212f](https://github.com/CTCaer/hekate/commit/f9e99212f) |
| [6.0.0](https://github.com/CTCaer/hekate/releases/tag/v6.0.0) | 15.0.1 | [47784faab](https://github.com/CTCaer/hekate/commit/47784faab) |
| [5.9.0](https://github.com/CTCaer/hekate/releases/tag/v5.9.0) | 15.0.1 | [1bef25957](https://github.com/CTCaer/hekate/commit/1bef25957) |
| [5.8.0](https://github.com/CTCaer/hekate/releases/tag/v5.8.0) | 14.1.2 | [1499f958d](https://github.com/CTCaer/hekate/commit/1499f958d) |
| [5.7.2](https://github.com/CTCaer/hekate/releases/tag/v5.7.2) | 14.1.2 | [8f540b254](https://github.com/CTCaer/hekate/commit/8f540b254) |
| [5.7.0](https://github.com/CTCaer/hekate/releases/tag/v5.7.0) | 13.2.1 | [2f1d1572f](https://github.com/CTCaer/hekate/commit/2f1d1572f) |
| [5.6.5](https://github.com/CTCaer/hekate/releases/tag/v5.6.5) | 13.2.0 | [01b6e645b](https://github.com/CTCaer/hekate/commit/01b6e645b) |
| [5.6.4](https://github.com/CTCaer/hekate/releases/tag/v5.6.4) | 13.0.0 | [c6fdb637c](https://github.com/CTCaer/hekate/commit/c6fdb637c) |
| [5.6.3](https://github.com/CTCaer/hekate/releases/tag/v5.6.3) | 13.0.0 | [9c29ee437](https://github.com/CTCaer/hekate/commit/9c29ee437) |
| [5.6.2](https://github.com/CTCaer/hekate/releases/tag/v5.6.2) | 13.0.0 | [0160df7fb](https://github.com/CTCaer/hekate/commit/0160df7fb) |
| [5.6.1](https://github.com/CTCaer/hekate/releases/tag/v5.6.1) | 13.0.0 | [ebefd1c2d](https://github.com/CTCaer/hekate/commit/ebefd1c2d) |

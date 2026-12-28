# OpenGNB 致谢名单

感谢以下开发者、安全研究人员与开源社区在平台移植、虚拟网卡接口开发、操作系统发行版打包及项目安全方面为 OpenGNB 提供的支持与贡献：

## 安全研究与漏洞报告

- **Dickson Wu (SEAL & CertiK)**（`dickson.wu@certik.com`）：发现并报告了在 OpenGNB `1.6.9` 版本中修复的安全漏洞（`make_worker_receive_queue_data` 长度校验）。
- **GitHub ID: `xmgzxmgz`**（应本人隐私要求不展示邮箱）：向 OpenGNB 项目报告了安全漏洞，协助项目提升安全性。

## OpenWRT 平台

- [charleschan](https://github.com/orgs/opengnb/people/charleschan2006-alias)（`hollidgelongsun157@gmail.com`）为 OpenGNB 移植到 OpenWRT 平台付出了大量工作，并提供了技术支持。

## Linux 发行版与服务脚本

- **Systemd 脚本**：[金步国](https://github.com/jinbuguo) 为 OpenGNB 项目制作了 systemd 服务管理脚本。
- **Debian 官方软件包**：[铜豌豆 Linux](https://www.atzlinux.com) 项目为 OpenGNB 制作了 Linux 下的 deb 格式软件包，并将其贡献成为 Debian 官方软件包。在 Debian 12（bookworm）及后续版本下可直接安装：
  ```bash
  apt install opengnb
  ```
- **Arch Linux AUR 软件包**：[taotieren](https://github.com/taotieren) 为 OpenGNB 项目制作并维护了 Arch Linux 的 AUR 软件包：
  - [https://aur.archlinux.org/packages/opengnb/](https://aur.archlinux.org/packages/opengnb/)
  - [https://aur.archlinux.org/packages/opengnb-git/](https://aur.archlinux.org/packages/opengnb-git/)

## Windows 平台

- [wuqiong](https://www.github.com/wuqiong) 为 OpenGNB 在 Windows 平台上开发了 Wintun 虚拟网卡的驱动接口模块，并提供了技术支持。

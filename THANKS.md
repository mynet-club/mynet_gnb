# OpenGNB Acknowledgments

Thank you to the following developers, security researchers, and open-source communities for their contributions to platform porting, virtual network interface drivers, distribution packaging, and project security:

## Security Research and Vulnerability Reports

- **Dickson Wu (SEAL & CertiK)** (`dickson.wu@certik.com`): Discovered and reported the security vulnerability (`make_worker_receive_queue_data` length validation) fixed in OpenGNB `1.6.9`.
- **GitHub ID: `xmgzxmgz`** (email omitted per privacy request): Reported security vulnerabilities to the OpenGNB project, helping improve overall security.

## OpenWRT Platform

- [charleschan](https://github.com/orgs/opengnb/people/charleschan2006-alias) (`hollidgelongsun157@gmail.com`): Contributed extensive work and technical support for porting OpenGNB to the OpenWRT platform.

## Linux Distributions and Service Scripts

- **Systemd Service Scripts**: [Jin Buguo (金步国)](https://github.com/jinbuguo) created the systemd service unit scripts for OpenGNB.
- **Official Debian Package**: The [Atzlinux (铜豌豆 Linux)](https://www.atzlinux.com) project packaged OpenGNB as a `.deb` package and contributed it to official Debian repositories. On Debian 12 (bookworm) and later, install directly via:
  ```bash
  apt install opengnb
  ```
- **Arch Linux AUR Packages**: [taotieren](https://github.com/taotieren) created and maintains the Arch Linux AUR packages for OpenGNB:
  - [https://aur.archlinux.org/packages/opengnb/](https://aur.archlinux.org/packages/opengnb/)
  - [https://aur.archlinux.org/packages/opengnb-git/](https://aur.archlinux.org/packages/opengnb-git/)

## Windows Platform

- [wuqiong](https://www.github.com/wuqiong): Developed the Wintun virtual network interface driver module for OpenGNB on Windows and provided technical support.

> [!CAUTION]
> Intermediate geek language.

This is an Operating System based on Linux, that I decided to make.

It's based on Murder Drones, and I'm trying to make a Murder Drone in real life. Yes, I did try to make my own kernel, but it was terrible. So I made it linux based.

The /init does link to the userspace now, but it doesnt link to wdinithost yet, and the required packages arent installed yet.
Also, before compiling, read the README.md in system_wd/krnl/initramfs. It might save you for an error later.

> [!IMPORTANT]
> Do NOT install this on a normal computer. Install this on a QEMU system mode emulation running ARM64 for testing or install it on the Worker Drone on Amazon (which has not yet been released.)

This uses multiple open source libraries, that have (according to the license) are permitted for use.

WDSYS contains:

1. A bot (because how else are we gonna make it talk?)
2. Linux
3. Improved userspace (I wouldnt call it improved.)
4. Working registry systems.

And more.

Read changelogs in CHANGELOG.md.

Have fun.

WDSYS update PR-BA-JC123126 (refer to SECURITY.md for version meanings)

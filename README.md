# Moonlight for SYNC 3, and syncmedia

Your PC's films, YouTube and games on the stock screen of a Ford with **SYNC 3**, with touch. Over your home Wi-Fi, or anywhere through your phone's hotspot.

![syncmedia's home screen at the car's size](docs/images/home.png)

Two programs, which also work without each other:

| | What it is | Runs on |
|---|---|---|
| **[car/](car)** Moonlight for SYNC 3 | Receives the picture and sound that [Sunshine](https://github.com/LizardByte/Sunshine) sends from a PC, and sends your touches back. A native QNX program with a Custom Apps page. | The car's SYNC 3 |
| **[pc/](pc)** syncmedia | A full-screen home for **Stremio** (or [an app of your choice](docs/YOUR-OWN-APP.md)), **Steam** and **YouTube without ads**, made for fingers and an 800x480 screen. It also looks good on a TV or a phone. | Windows 10 or 11 |

> **Status: experimental, confirmed in one car**, a 2016 Ford Edge with SYNC 3.4. The install, the picture and touch work there. Sound, full screen with the reverse camera, gamepads, pairing from the car's own page and the newest version are **not confirmed in a car yet**. [STATUS](car/STATUS.md) lists what was seen and what was only tested on a PC.

## Before you start

- **This is for a parked car.** A video in the driver's view while driving is dangerous, and illegal in most places.
- Your SYNC 3 must be jailbroken with the FMods tools. That changes the software of your car's screen: at your own risk, and possibly your warranty's.
- Nothing here flashes a module, sends CAN messages or changes Ford's own files. Everything comes off with an uninstall drive.

## What you need

| In the car | On the PC |
|---|---|
| Ford or Lincoln with **SYNC 3** and the **8-inch 800x480** screen. Not SYNC 2 or 4; tall and 10-inch screens were never tried | Windows 10 or 11 |
| The jailbreak, **FMods Installer** and **FMods Tools 3.5**: [FMods' guide](https://syncdb.fmods.net/manuals/getting-started) | [Sunshine](https://github.com/LizardByte/Sunshine/releases/latest) |
| **Custom Apps Loader**, from [SyncDB](https://syncdb.fmods.net/mods) | [Stremio](https://www.stremio.com/downloads) and [Steam](https://store.steampowered.com/about/), if you want them |
| Internet for the car: your Wi-Fi, or a phone's hotspot | A router you can open ports on, only for use away from home |
| A USB drive, FAT32 | |

## Install

### Let an AI do it

Claude Code, Codex, or any assistant that can run commands on your PC. Paste this and change the two choices:

```text
Set up https://github.com/dcibabyyy/moonlight-sync3 for me on this Windows PC and in my car.
Read AGENTS.md in that repository first and follow it exactly, step by step.

My first app: Stremio        (or: the program I want instead, for example Kodi)
Use away from home: yes      (or: no, only on my home Wi-Fi)

Do everything you can yourself, check each step before the next one, and tell me
in short numbered steps what I have to do by hand, such as in the car.
```

An assistant that only chats, such as ChatGPT in a browser, works too: paste the same text and the contents of [AGENTS.md](AGENTS.md). It then guides you instead of doing it.

### Do it yourself

[docs/INSTALL.md](docs/INSTALL.md), about 30 minutes once the FMods tools are in the car.

## More

- [Use your own app instead of Stremio](docs/YOUR-OWN-APP.md)
- [When something does not work](docs/TROUBLESHOOTING.md)
- [How it works, and what we learned about SYNC 3](docs/HOW-IT-WORKS.md)
- Build it: [car/README.md](car/README.md), [pc/README.md](pc/README.md)

Reports from other cars are the most useful help: the model and year, the SYNC version, what you saw, and the app's own report (**Settings > Save a report to USB**). Look through it before you post it, and leave out your home address, public IP and pairing files.

## Licences

`car/` is GPL-3.0-or-later ([LICENSE](LICENSE)). `pc/` is MIT ([pc/LICENSE](pc/LICENSE)). What each is built from: [car/THIRD_PARTY.md](car/THIRD_PARTY.md), [pc/THIRD_PARTY.md](pc/THIRD_PARTY.md).

An independent hobby project. Ford, SYNC, Moonlight, Sunshine, Stremio, Steam, YouTube and FMods belong to their owners, who have nothing to do with it. The FMods tools, Ford's files and the QNX SDK are not included.

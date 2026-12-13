# Install

Do the parts in order. Each ends with something you can see.

Only want **Moonlight**, to play your PC's games in the car? Skip part 3. Only want **syncmedia** on the PC? Do part 3 alone: its step 2 is for streaming.

## 1. Prepare the car, once

Already have Custom Apps in your SYNC? Check that FMods Tools is version 3.5, then go to part 2.

1. Follow [FMods' guide](https://syncdb.fmods.net/manuals/getting-started): the jailbreak, then **FMods Installer**, then **FMods Tools** 3.5.
2. Install **Custom Apps Loader** from [SyncDB](https://syncdb.fmods.net/mods) in the same way.

You see: a **Custom Apps** page on SYNC. These tools are FMods' work, so get them there; help is on [their forum](https://www.fmods.net/community/).

A SYNC software update from Ford removes part of them. Install FMods Tools again afterwards.

## 2. Sunshine on the PC

1. Install [Sunshine](https://github.com/LizardByte/Sunshine/releases/latest): `Sunshine-Windows-AMD64-installer`. Include its virtual gamepad driver if you will use a gamepad.
2. Open <https://localhost:47990>. The browser warns about the certificate, which is normal for a page on your own PC. Choose a user name and a password, and keep them.

You see: Sunshine's page, signed in.

The PC has to be on, awake and unlocked while you use it from the car.

## 3. syncmedia on the PC

1. From the [latest release](https://github.com/dcibabyyy/moonlight-sync3/releases/latest), get `syncmedia-Setup-….exe` and run it. It is not signed, so Windows may warn: **More info > Run anyway**. `SHA256SUMS.txt` on the same page lets you check the file first.
2. Download this repository (**Code > Download ZIP**), extract it, and in a PowerShell window in its `pc` folder run:

   ```powershell
   powershell -ExecutionPolicy Bypass -File .\sunshine\add-to-moonlight.ps1
   ```

   It adds syncmedia to Sunshine's list, keeps a copy of the old list, and restarts Sunshine. Windows asks for permission once.
3. In Stremio's settings turn on **gamepad support** and **Pause when minimized**.

You see: syncmedia under **Applications** in Sunshine's page. No Stremio? [Use your own app](YOUR-OWN-APP.md).

## 4. The USB drive

1. Use an empty USB drive formatted as **FAT32**.
2. From the latest release, extract `Moonlight-…-install.zip` to the **root** of the drive.

You see on the drive: `DONTINDX.MSA`, `SHA256SUMS` and the folder `SyncMyMod`. A drive holds only one `SyncMyMod`: if another mod's is there, rename that folder first.

## 5. In the car

Parked, engine on or ignition on. **Unplug your phone from USB.**

1. Start SYNC and wait a full minute.
2. Insert the drive. FMods' install screen appears by itself.
3. At **Moonlight installed. Remove the USB drive to restart.**, remove it. SYNC restarts.
4. Connect SYNC to your **home Wi-Fi**: Settings > Wi-Fi.
5. Open **Custom Apps > Moonlight**, tap **Find my PC** or **Add a PC**, then **Search this Wi-Fi**, and tap your PC when it appears. Nothing found? Type the PC's local address under **At home** (`ipconfig` shows it as *IPv4 Address*) and tap **Add**.

   ![Adding a PC in the car](images/add-a-pc.png)

6. Tap **Pair**. The car shows four digits and waits for as long as you need.

   ![The PIN in the car](images/moonlight-pair.png)

7. On the PC, open <https://localhost:47990>, choose **PIN**, type the four digits and any name.

You see: your PC's list, with **syncmedia**, Steam Big Picture and Desktop. Tap one.

## 6. Full screen

The picture starts in a window, because the video must never hide your reverse camera and nobody has tested every car. The app asks for this check once, and only **you** can answer it:

1. Parked, engine on, foot firmly on the brake, nobody behind the car.
2. Tap **Start the video**, then shift to **R**. The camera should appear over the video.
3. Shift back to **P**, touch the screen, and answer honestly. **Yes, I saw the camera** unlocks full screen.

If the camera did not appear, answer **No, or not sure** and keep the small window.

In full screen, hold the **top right corner** for the menu.

## 7. Away from home

1. In your router, give the PC a fixed local address and forward to it:

   | | Ports |
   |---|---|
   | TCP | 47984, 47989, 48010 |
   | UDP | 47998 to 48000 |

   **Never forward 47990**: that is Sunshine's settings page.
2. Find your public address: the router shows it, or search for "what is my IP". It can change; a free dynamic DNS name does not.
3. In the car: the PC's page > **Addresses** > **Away from home**, type it, **Save**.
4. Turn on your phone's hotspot (iPhone: also **Maximize Compatibility**), connect SYNC to it, open Moonlight and tap syncmedia.

Pair at home first. If your Internet provider shares one public address between customers (CGNAT), forwarding cannot work: ask them for a public address.

The stream uses your phone's data: 2.3 GB an hour at the normal quality, 1.1 GB at the lowest. **Settings > Quality** changes it.

## Remove it

- **From the car**: extract `Moonlight-…-uninstall.zip` to an empty drive and insert it, as in part 5. It removes the app, the service and the pairing.
- **Only stop it**: insert a drive with an empty file named `Moonlight-disable` at its root.
- **From Sunshine**: `add-to-moonlight.ps1 -Remove`, then uninstall syncmedia in Windows' settings. Remove the car under Sunshine's paired clients, and delete the router's forwards.

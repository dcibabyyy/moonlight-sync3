# When something does not work

## In the car

| You see | Do this |
|---|---|
| Nothing happens with the drive | SYNC needs a full minute after it starts. Remove the drive, wait, insert it again. Use only one drive, with your phone unplugged. Check that `SyncMyMod` is at the root of a FAT32 drive. |
| **Custom Apps Loader is not installed** or **FMods Tools: … is missing** | Part 1 of [INSTALL](INSTALL.md). After a SYNC update, install FMods Tools again. |
| The install stops | Send us `Moonlight-install.log` from the drive. |
| SYNC is frozen | Hold **Power + Seek Up** until the screen goes black. |
| **No PC found on this Wi-Fi** or **Nothing answered** | Type the PC's address. The car and the PC must be on the same network, not a guest Wi-Fi. |
| **No answer from …** at home | Is the PC awake? Does <https://localhost:47990> open on it? Is the Windows network set to *Private*? |
| **No answer from …** away | Usually the car's own Internet: keep the hotspot page open on the iPhone and reconnect SYNC. Then try Moonlight on your phone with Wi-Fi off. If that fails too, it is the router's ports or a changed public address. Do not tap **Remove**: it erases the pairing. |
| **No picture arrives** | UDP 47998 to 48000 is not forwarded, or the hotspot blocks UDP. |
| **The PC stopped at once** | The PC is locked or has no screen on. |
| **Weak connection**, stutter | Settings: lower **Quality**, 30 pictures a second. |
| No sound | Settings > **Sound** > **Other way**. Then **Test this car**: three beeps. Sound is not confirmed in a car yet, so tell us either way. |
| **No gamepad** | Use a cable. Wireless receivers for Xbox do not work. The downloadable version also needs the car's own `libusbdi.so.2`, which we have not confirmed. Touch works without it. |

## On the PC

| You see | Do this |
|---|---|
| syncmedia shows only the desktop | Update to 0.4.1 or later. |
| Ads are back on YouTube | YouTube changed something. Update syncmedia, or put a newer [VacuumTube](https://github.com/shy1132/VacuumTube) in `pc/vendor/vacuumtube` and build. |
| syncmedia is not in Moonlight's list | Run `add-to-moonlight.ps1` again. |
| A film is black | It is copy-protected. |
| No way back in YouTube | Touch the screen: the arrow and the house are at the top right. The grip on the right edge leads back to syncmedia. |

## Asking for help

Open an issue with the car's model and year, the SYNC version, both programs' versions, what you did and what you saw. **Never post** your public address, Sunshine's password, or the files `client.pem`, `key.pem` and `hosts.txt`: with them, others could control your PC.

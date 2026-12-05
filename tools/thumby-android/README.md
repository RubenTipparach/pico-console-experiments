# Thumby Uploader (Android)

Puts a Thumby game from this repo's site onto a Thumby over a USB OTG cable.

- The list comes from the site's `builds.json`: every game with
  `thumby: true`, downloaded from `uf2-thumby/<slug>.uf2`. Point the address
  field at a preview (`.../preview/<branch>/`) to flash a branch build.
- Flashing talks the RP2040 boot ROM's PICOBOOT protocol directly (the one
  `picotool` uses): erase, write and read back every 4 KB sector, then reboot.
  No file manager and no storage permission.
- A Thumby already running one of this repo's games is restarted into its
  boot ROM automatically. One running TinyCircuits' stock firmware is not:
  switch it off, hold down on the d-pad, and switch it on.
- "Flash a .uf2 file" takes any RP2040 UF2, including the stock firmware to
  go back.

CI builds the APK on every run and the gallery links it from its footer, at
`apps/thumby-uploader.apk`. It is signed with the committed
`debug.keystore` (password `android`) so each build installs over the last;
that key protects nothing and is not meant to.

Building locally needs JDK 17, Gradle 8.14 and the Android SDK:

```bash
gradle assembleRelease
```

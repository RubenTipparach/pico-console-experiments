# Thumby Uploader (Windows)

The WPF twin of the Android app: lists the Thumby games the site publishes,
downloads one and puts it on a Thumby.

- A Thumby running one of this repo's games is a USB serial port. Opening it
  at 1200 baud reboots it into the boot ROM, so flashing needs no button.
- In the boot ROM it is the `RPI-RP2` drive and the `.uf2` is copied onto it.
  (Windows binds no driver to the boot ROM's PICOBOOT interface without
  Zadig, which is why this copies where the Android app speaks PICOBOOT.)
- Drop any `.uf2` on the window to flash it. Anything that is not an RP2040
  image for 2 MB of flash is refused before it reaches the drive.

CI publishes it on every run at `apps/ThumbyUploader.exe`, framework
dependent: Windows offers the .NET 8 Desktop Runtime the first time it is
missing.

```bash
dotnet publish -c Release -r win-x64 --self-contained false -o publish
```

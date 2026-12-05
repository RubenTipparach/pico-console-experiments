using System.IO;
using System.IO.Ports;
using Microsoft.Win32;

namespace ThumbyUploader;

/// <summary>
/// Finding a Thumby on Windows, in either of its two states, and getting it
/// from the first to the second.
///
/// A Thumby running one of this repo's games is a USB serial port
/// (VID 2E8A, PID 000A). Opening that port at 1200 baud is the Pico SDK's
/// signal to reboot into the boot ROM, the same trick Arduino boards use, so
/// nobody has to power cycle it holding the dpad.
///
/// In the boot ROM it is the RPI-RP2 drive, and a .uf2 copied onto it is the
/// whole flash procedure. Windows has no driver bound to the boot ROM's
/// PICOBOOT interface without Zadig, which is why this copies to the drive
/// where the Android app talks PICOBOOT directly.
/// </summary>
public static class Thumby
{
    private const string RunningKey = @"SYSTEM\CurrentControlSet\Enum\USB\VID_2E8A&PID_000A";

    /// <summary>The COM port of a running Thumby game, if one is plugged in.</summary>
    public static string? FindRunningPort()
    {
        var present = new HashSet<string>(SerialPort.GetPortNames(), StringComparer.OrdinalIgnoreCase);
        try
        {
            using var root = Registry.LocalMachine.OpenSubKey(RunningKey);
            if (root == null) return null;
            // The enum key remembers every port this device ever had, so only
            // a name that is also present right now counts.
            foreach (var instance in root.GetSubKeyNames())
            {
                using var parameters = root.OpenSubKey(instance + @"\Device Parameters");
                if (parameters?.GetValue("PortName") is string port && present.Contains(port))
                {
                    return port;
                }
            }
        }
        catch (Exception)
        {
            // No access to the registry is the same as no Thumby.
        }
        return null;
    }

    /// <summary>The RPI-RP2 drive's root, if a board is sitting in its boot ROM.</summary>
    public static string? FindBootDrive()
    {
        foreach (var drive in SafeDrives())
        {
            try
            {
                if (!drive.IsReady) continue;
                if (!string.Equals(drive.VolumeLabel, "RPI-RP2", StringComparison.OrdinalIgnoreCase)) continue;
                return drive.RootDirectory.FullName;
            }
            catch (IOException)
            {
                // A drive that vanished between listing and asking.
            }
        }
        return null;
    }

    private static DriveInfo[] SafeDrives()
    {
        try { return DriveInfo.GetDrives(); }
        catch (Exception) { return Array.Empty<DriveInfo>(); }
    }

    /// <summary>The 1200 baud touch: open, set, close. The game reboots.</summary>
    public static void RebootToBootloader(string port)
    {
        using var serial = new SerialPort(port, 1200);
        serial.Open();
        serial.DtrEnable = false;
        Thread.Sleep(100);
        try { serial.Close(); } catch (IOException) { /* already gone */ }
    }

    /// <summary>
    /// Copy a UF2 image onto the boot drive. The copy is expected to fail at
    /// the very end: the boot ROM reboots the instant the last block lands,
    /// and whatever Windows does after that (closing the handle, writing the
    /// directory entry) talks to a device that has left the bus. Every block
    /// having been written is the success test, not the absence of an error.
    /// See tools/flasher/Uf2Flasher.cs for the same lesson in full.
    /// </summary>
    public static void CopyToBootDrive(byte[] image, string driveRoot, IProgress<int> progress)
    {
        const int chunk = 4096;
        var written = 0;
        try
        {
            using var stream = new FileStream(Path.Combine(driveRoot, "THUMBY.UF2"), FileMode.Create,
                                              FileAccess.Write, FileShare.None, chunk, FileOptions.WriteThrough);
            while (written < image.Length)
            {
                var n = Math.Min(chunk, image.Length - written);
                stream.Write(image, written, n);
                stream.Flush(true);
                written += n;
                progress.Report(written * 100 / image.Length);
            }
        }
        catch (IOException) when (written == image.Length)
        {
            // The expected ending: see above.
        }
    }
}

namespace ThumbyUploader;

/// <summary>
/// Refuse anything that is not an RP2040 image for 2 MB of flash before it
/// goes near the drive: a Tufty (RP2350) build copied onto a Thumby is
/// silently ignored by the boot ROM, which reads as "flashing is broken".
/// </summary>
public static class Uf2Check
{
    private const uint Magic0 = 0x0A324655, Magic1 = 0x9E5D5157, MagicEnd = 0x0AB16F30;
    private const uint FamilyRp2040 = 0xE48BFF56;
    private const uint FlashBase = 0x10000000, FlashSize = 2 * 1024 * 1024;

    public static string? Problem(byte[] bytes)
    {
        if (bytes.Length == 0 || bytes.Length % 512 != 0) return "not a UF2 file";
        for (var block = 0; block < bytes.Length / 512; block++)
        {
            var b = block * 512;
            if (BitConverter.ToUInt32(bytes, b) != Magic0 || BitConverter.ToUInt32(bytes, b + 4) != Magic1 ||
                BitConverter.ToUInt32(bytes, b + 508) != MagicEnd)
                return $"not a UF2 file (block {block})";
            var flags = BitConverter.ToUInt32(bytes, b + 8);
            if ((flags & 1) != 0) continue;
            if ((flags & 0x2000) != 0 && BitConverter.ToUInt32(bytes, b + 28) != FamilyRp2040)
                return "this UF2 is not for an RP2040, so it is not for a Thumby";
            var addr = BitConverter.ToUInt32(bytes, b + 12);
            var size = BitConverter.ToUInt32(bytes, b + 16);
            if (addr < FlashBase || addr + size > FlashBase + FlashSize)
                return $"block {block} writes 0x{addr:X8}, outside the Thumby's 2 MB of flash";
        }
        return null;
    }
}

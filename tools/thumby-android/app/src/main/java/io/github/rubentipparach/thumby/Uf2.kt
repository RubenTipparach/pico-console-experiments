package io.github.rubentipparach.thumby

import java.nio.ByteBuffer
import java.nio.ByteOrder

/**
 * A UF2 file, reduced to what goes into flash: 4 KB sectors keyed by
 * address, each a full sector with untouched bytes left at 0xFF, which is
 * what an erased sector reads as anyway.
 *
 * Only RP2040 images aimed at the Thumby's 2 MB of flash are accepted. A
 * Tufty build (RP2350) or anything addressed past the end of the chip is
 * refused here, before anything is erased.
 */
class Uf2Image private constructor(val sectors: Map<Int, ByteArray>) {

    val byteCount: Int get() = sectors.size * SECTOR

    companion object {
        const val SECTOR = 4096
        const val FLASH_BASE = 0x10000000
        const val FLASH_SIZE = 2 * 1024 * 1024
        private const val MAGIC0 = 0x0A324655
        private const val MAGIC1 = 0x9E5D5157.toInt()
        private const val MAGIC_END = 0x0AB16F30
        private const val FLAG_NOT_MAIN_FLASH = 0x00000001
        private const val FLAG_FAMILY_ID = 0x00002000
        private const val FAMILY_RP2040 = 0xE48BFF56.toInt()

        fun parse(bytes: ByteArray): Uf2Image {
            if (bytes.isEmpty() || bytes.size % 512 != 0) {
                throw IllegalArgumentException("not a UF2 file: its size is not a whole number of 512 byte blocks")
            }
            val sectors = sortedMapOf<Int, ByteArray>()
            val buf = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
            for (block in 0 until bytes.size / 512) {
                val base = block * 512
                if (buf.getInt(base) != MAGIC0 || buf.getInt(base + 4) != MAGIC1 ||
                    buf.getInt(base + 508) != MAGIC_END) {
                    throw IllegalArgumentException("not a UF2 file: block $block has the wrong magic")
                }
                val flags = buf.getInt(base + 8)
                if (flags and FLAG_NOT_MAIN_FLASH != 0) continue
                if (flags and FLAG_FAMILY_ID != 0 && buf.getInt(base + 28) != FAMILY_RP2040) {
                    throw IllegalArgumentException("this UF2 is not for an RP2040, so it is not for a Thumby")
                }
                val addr = buf.getInt(base + 12)
                val size = buf.getInt(base + 16)
                if (size <= 0 || size > 476) {
                    throw IllegalArgumentException("UF2 block $block has an impossible size $size")
                }
                val offset = addr - FLASH_BASE
                if (offset < 0 || offset + size > FLASH_SIZE) {
                    throw IllegalArgumentException(
                        "UF2 block $block writes 0x%08X, outside the Thumby's 2 MB of flash".format(addr))
                }
                var written = 0
                while (written < size) {
                    val at = offset + written
                    val sectorAddr = FLASH_BASE + (at / SECTOR) * SECTOR
                    val sector = sectors.getOrPut(sectorAddr) { ByteArray(SECTOR) { 0xFF.toByte() } }
                    val within = at % SECTOR
                    val n = minOf(size - written, SECTOR - within)
                    System.arraycopy(bytes, base + 32 + written, sector, within, n)
                    written += n
                }
            }
            if (sectors.isEmpty()) throw IllegalArgumentException("this UF2 has nothing to put in flash")
            return Uf2Image(sectors)
        }
    }
}

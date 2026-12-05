package io.github.rubentipparach.thumby

import android.hardware.usb.UsbConstants
import android.hardware.usb.UsbDevice
import android.hardware.usb.UsbDeviceConnection
import android.hardware.usb.UsbEndpoint
import android.hardware.usb.UsbInterface
import android.hardware.usb.UsbManager
import java.io.IOException
import java.nio.ByteBuffer
import java.nio.ByteOrder

/** The two ways a Thumby shows up on USB, and what each can do. */
object Rp2040Usb {
    const val VENDOR = 0x2E8A
    /** The RP2040 boot ROM: mass storage plus the PICOBOOT interface. */
    const val PID_BOOTSEL = 0x0003
    /** A running Pico SDK program with USB serial, which is every game this
     *  repo builds for the Thumby: it carries the SDK's reset interface. */
    const val PID_STDIO = 0x000A

    fun isBootsel(d: UsbDevice) = d.vendorId == VENDOR && d.productId == PID_BOOTSEL
    fun isRunning(d: UsbDevice) = d.vendorId == VENDOR && d.productId == PID_STDIO

    /**
     * Ask a running game to drop into BOOTSEL. This is the reset interface
     * pico_stdio_usb adds (vendor class, subclass 0, protocol 1), and the
     * request picotool sends: RESET_REQUEST_BOOTSEL, 0x01, to the interface.
     * The device is gone before the transfer completes, so its result means
     * nothing; the bootloader appearing a moment later is the answer.
     */
    fun rebootToBootsel(manager: UsbManager, device: UsbDevice) {
        val iface = (0 until device.interfaceCount).map { device.getInterface(it) }.firstOrNull {
            it.interfaceClass == UsbConstants.USB_CLASS_VENDOR_SPEC &&
                it.interfaceSubclass == 0x00 && it.interfaceProtocol == 0x01
        } ?: throw IOException("this device has no reset interface, so it cannot be rebooted from here")
        val connection = manager.openDevice(device) ?: throw IOException("could not open the device")
        try {
            connection.claimInterface(iface, true)
            connection.controlTransfer(0x41, 0x01, 0, iface.id, null, 0, 1000)
        } finally {
            connection.close()
        }
    }
}

/**
 * The RP2040 boot ROM's PICOBOOT protocol, which is what picotool speaks:
 * a 32 byte command on the bulk OUT endpoint, an optional data phase, and a
 * zero length packet the other way as the acknowledgement. Commands and
 * layouts are from pico-sdk's boot/picoboot.h.
 *
 * Using this rather than copying the file onto the RPI-RP2 drive means no
 * file manager, no storage permission and no guessing which mount is the
 * Thumby, and the flash can be read back and checked afterwards.
 */
class Picoboot private constructor(
    private val connection: UsbDeviceConnection,
    private val iface: UsbInterface,
    private val epOut: UsbEndpoint,
    private val epIn: UsbEndpoint,
) : AutoCloseable {

    private var token = 1

    companion object {
        private const val MAGIC = 0x431FD10B
        private const val PC_EXCLUSIVE_ACCESS = 0x01
        private const val PC_REBOOT = 0x02
        private const val PC_FLASH_ERASE = 0x03
        private const val PC_READ = 0x84
        private const val PC_WRITE = 0x05
        private const val PC_EXIT_XIP = 0x06
        private const val IF_RESET = 0x41
        private const val TIMEOUT_MS = 5000
        private const val SRAM_END = 0x20042000

        fun open(manager: UsbManager, device: UsbDevice): Picoboot {
            for (i in 0 until device.interfaceCount) {
                val iface = device.getInterface(i)
                if (iface.interfaceClass != UsbConstants.USB_CLASS_VENDOR_SPEC) continue
                var out: UsbEndpoint? = null
                var inp: UsbEndpoint? = null
                for (e in 0 until iface.endpointCount) {
                    val ep = iface.getEndpoint(e)
                    if (ep.type != UsbConstants.USB_ENDPOINT_XFER_BULK) continue
                    if (ep.direction == UsbConstants.USB_DIR_OUT) out = ep else inp = ep
                }
                if (out == null || inp == null) continue
                val connection = manager.openDevice(device) ?: throw IOException("could not open the Thumby")
                if (!connection.claimInterface(iface, true)) {
                    connection.close()
                    throw IOException("could not claim the PICOBOOT interface")
                }
                // Clear any half finished command a previous attempt left.
                connection.controlTransfer(0x41, IF_RESET, 0, iface.id, null, 0, 1000)
                return Picoboot(connection, iface, out, inp)
            }
            throw IOException("no PICOBOOT interface: is the Thumby in its bootloader?")
        }
    }

    private fun command(id: Int, args: ByteArray, transferLength: Int) {
        val cmd = ByteBuffer.allocate(32).order(ByteOrder.LITTLE_ENDIAN)
        cmd.putInt(MAGIC)
        cmd.putInt(token++)
        cmd.put(id.toByte())
        cmd.put(args.size.toByte())
        cmd.putShort(0)
        cmd.putInt(transferLength)
        cmd.put(args)
        val bytes = cmd.array()
        if (connection.bulkTransfer(epOut, bytes, 32, TIMEOUT_MS) != 32) {
            throw IOException("the Thumby did not take command 0x%02X".format(id))
        }
    }

    // The status is a zero length packet. picotool asks for one byte and gets
    // none, and so does this: a zero byte request is not reliably completed
    // by every Android USB stack.
    private fun ackIn() {
        if (connection.bulkTransfer(epIn, ByteArray(1), 1, TIMEOUT_MS) != 0) {
            throw IOException("the Thumby did not acknowledge")
        }
    }

    private fun ackOut() {
        if (connection.bulkTransfer(epOut, ByteArray(0), 0, TIMEOUT_MS) < 0) {
            throw IOException("the Thumby did not acknowledge the read")
        }
    }

    private fun range(addr: Int, size: Int) =
        ByteBuffer.allocate(8).order(ByteOrder.LITTLE_ENDIAN).putInt(addr).putInt(size).array()

    private fun sendAll(data: ByteArray) {
        var sent = 0
        while (sent < data.size) {
            val n = connection.bulkTransfer(epOut, data, sent, data.size - sent, TIMEOUT_MS)
            if (n <= 0) throw IOException("the Thumby stopped taking data")
            sent += n
        }
    }

    private fun readAll(size: Int): ByteArray {
        val data = ByteArray(size)
        var got = 0
        while (got < size) {
            val n = connection.bulkTransfer(epIn, data, got, size - got, TIMEOUT_MS)
            if (n <= 0) throw IOException("the Thumby stopped sending data")
            got += n
        }
        return data
    }

    fun exclusive() { command(PC_EXCLUSIVE_ACCESS, byteArrayOf(1), 0); ackIn() }
    fun exitXip() { command(PC_EXIT_XIP, ByteArray(0), 0); ackIn() }
    fun erase(addr: Int, size: Int) { command(PC_FLASH_ERASE, range(addr, size), 0); ackIn() }
    fun write(addr: Int, data: ByteArray) {
        command(PC_WRITE, range(addr, data.size), data.size); sendAll(data); ackIn()
    }
    fun read(addr: Int, size: Int): ByteArray {
        command(PC_READ, range(addr, size), size)
        val data = readAll(size)
        ackOut()
        return data
    }

    /** Back into the program just written, half a second from now. */
    fun reboot() {
        val args = ByteBuffer.allocate(12).order(ByteOrder.LITTLE_ENDIAN)
            .putInt(0).putInt(SRAM_END).putInt(500).array()
        command(PC_REBOOT, args, 0)
        try { ackIn() } catch (_: IOException) { /* already rebooting */ }
    }

    /**
     * Erase, write and verify every sector of [image], then reboot into it.
     * [progress] gets (done, total) in sectors and a line for the log.
     */
    fun flash(image: Uf2Image, progress: (Int, Int, String) -> Unit) {
        val total = image.sectors.size
        progress(0, total, "taking the bootloader")
        exclusive()
        exitXip()
        var done = 0
        for ((addr, data) in image.sectors) {
            erase(addr, Uf2Image.SECTOR)
            write(addr, data)
            val back = read(addr, Uf2Image.SECTOR)
            if (!back.contentEquals(data)) {
                throw IOException("flash at 0x%08X did not read back what was written".format(addr))
            }
            done++
            progress(done, total, "")
        }
        progress(total, total, "verified ${image.byteCount / 1024} KB, rebooting")
        reboot()
    }

    override fun close() {
        try { connection.releaseInterface(iface) } catch (_: Exception) {}
        connection.close()
    }
}

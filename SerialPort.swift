import Foundation

enum SerialError: LocalizedError {
    case openFailed(String, Int32)
    case configureFailed(String, Int32)

    var errorDescription: String? {
        switch self {
        case .openFailed(let path, let code):
            return "Couldn't open \(path): \(String(cString: strerror(code))). Another program may be using the keyer."
        case .configureFailed(let path, let code):
            return "Couldn't set up \(path): \(String(cString: strerror(code)))."
        }
    }
}

/// A minimal POSIX serial port for macOS.
///
/// Everything runs on the main thread. At 1200 baud a WinKeyer sends at most
/// about 120 bytes per second, so there's no need for background threads.
@MainActor
final class SerialPort {
    let path: String
    private var fd: Int32 = -1
    private var readSource: DispatchSourceRead?

    /// Called with each batch of bytes received from the device.
    var onData: (@MainActor ([UInt8]) -> Void)?
    /// Called if the device disappears (for example, the USB cable is unplugged).
    var onClose: (@MainActor () -> Void)?

    var isOpen: Bool { fd >= 0 }

    init(path: String) {
        self.path = path
    }

    /// Lists likely keyer ports.
    /// - `cu.usbmodem…`     native USB serial (RP2040, so the Mortty v5)
    /// - `cu.usbserial…`    FTDI and CH340 adapters using Apple's built-in drivers
    /// - `cu.wchusbserial…` CH340 adapters using WCH's own driver
    static func availablePorts() -> [String] {
        let prefixes = ["cu.usbmodem", "cu.usbserial", "cu.wchusbserial"]
        let names = (try? FileManager.default.contentsOfDirectory(atPath: "/dev")) ?? []
        return names
            .filter { name in prefixes.contains { name.hasPrefix($0) } }
            .sorted()
            .map { "/dev/" + $0 }
    }

    func open(baud: speed_t = speed_t(B1200), stopBits: Int = 1) throws {
        guard !isOpen else { return }

        let fd = Darwin.open(path, O_RDWR | O_NOCTTY | O_NONBLOCK)
        guard fd >= 0 else { throw SerialError.openFailed(path, errno) }

        var settings = termios()
        guard tcgetattr(fd, &settings) == 0 else {
            let code = errno
            Darwin.close(fd)
            throw SerialError.configureFailed(path, code)
        }

        cfmakeraw(&settings)
        _ = cfsetspeed(&settings, baud)
        settings.c_cflag |= tcflag_t(CS8 | CREAD | CLOCAL)
        settings.c_cflag &= ~tcflag_t(PARENB | CCTS_OFLOW | CRTS_IFLOW)
        if stopBits == 2 {
            settings.c_cflag |= tcflag_t(CSTOPB)
        } else {
            settings.c_cflag &= ~tcflag_t(CSTOPB)
        }

        guard tcsetattr(fd, TCSANOW, &settings) == 0 else {
            let code = errno
            Darwin.close(fd)
            throw SerialError.configureFailed(path, code)
        }
        tcflush(fd, TCIOFLUSH)

        self.fd = fd

        let source = DispatchSource.makeReadSource(fileDescriptor: fd, queue: .main)
        source.setEventHandler { [weak self] in
            MainActor.assumeIsolated {
                self?.readAvailable()
            }
        }
        source.resume()
        readSource = source
    }

    @discardableResult
    func write(_ bytes: [UInt8]) -> Bool {
        guard isOpen, !bytes.isEmpty else { return false }
        let written = bytes.withUnsafeBufferPointer { buffer in
            Darwin.write(fd, buffer.baseAddress, buffer.count)
        }
        return written == bytes.count
    }

    func close() {
        guard let source = readSource else { return }
        readSource = nil
        let fd = self.fd
        self.fd = -1
        tcdrain(fd)  // let any last bytes (like "host close") go out first
        source.setCancelHandler {
            Darwin.close(fd)
        }
        source.cancel()
    }

    private func readAvailable() {
        guard isOpen else { return }
        var buffer = [UInt8](repeating: 0, count: 256)
        let count = Darwin.read(fd, &buffer, buffer.count)

        if count > 0 {
            onData?(Array(buffer.prefix(count)))
        } else if count == 0 || (errno != EAGAIN && errno != EINTR) {
            // End of file or a real error: the device has gone away.
            close()
            onClose?()
        }
    }
}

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
    /// How long a write may wait for a full output buffer before giving up.
    private let writeTimeout: Duration = .milliseconds(250)
    /// How long `close` may wait for output to finish.
    private let drainTimeout: DispatchTimeInterval = .milliseconds(500)

    /// Called with each batch of bytes received from the device.
    var onData: (@MainActor ([UInt8]) -> Void)?
    /// Called if the device disappears (for example, the USB cable is unplugged)
    /// or a write fails. The port is already closed by then.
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

    /// Writes every byte, or closes the port, calls `onClose` and returns false.
    @discardableResult
    func write(_ bytes: [UInt8]) -> Bool {
        guard isOpen, !bytes.isEmpty else { return false }
        let deadline = ContinuousClock.now + writeTimeout
        var offset = 0

        while offset < bytes.count {
            let written = bytes.withUnsafeBufferPointer { buffer in
                Darwin.write(fd, buffer.baseAddress! + offset, buffer.count - offset)
            }
            if written > 0 {
                offset += written
                continue
            }
            if written < 0 && errno == EINTR { continue }

            // The output buffer is full: wait briefly for room. Anything else is fatal.
            let wouldBlock = written < 0 && errno == EAGAIN
            guard wouldBlock, ContinuousClock.now < deadline else {
                // Part of a command may have gone out, so the stream can't be
                // trusted any more. Don't wait for output that isn't moving.
                close(discardingOutput: true)
                onClose?()
                return false
            }
            var descriptor = pollfd(fd: fd, events: Int16(POLLOUT), revents: 0)
            _ = poll(&descriptor, 1, 20)
        }
        return true
    }

    /// Closes the port, waiting up to `drainTimeout` for output to go out.
    /// Returns false if some output had to be thrown away.
    @discardableResult
    func close(discardingOutput: Bool = false) -> Bool {
        guard let source = readSource else { return true }
        readSource = nil
        let fd = self.fd
        self.fd = -1

        var sentEverything = false
        if !discardingOutput {
            // Let any last bytes (like key-up and "host close") go out first.
            // tcdrain has no timeout and blocks for as long as the device is
            // stalled, so it runs on its own thread.
            let drained = DispatchSemaphore(value: 0)
            Thread.detachNewThread {
                if tcdrain(fd) == 0 { drained.signal() }
            }
            sentEverything = drained.wait(timeout: .now() + drainTimeout) == .success
        }
        if !sentEverything {
            tcflush(fd, TCOFLUSH)  // also releases a thread stuck in tcdrain
        }
        source.setCancelHandler {
            // Closing a serial port can block too, so keep it off the main thread.
            DispatchQueue.global().async { Darwin.close(fd) }
        }
        source.cancel()
        return sentEverything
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

import Foundation

/// The device end of a pseudo-terminal. It records what the host writes and
/// sends back only what a test tells it to, so it doesn't emulate real firmware.
final class FakeKeyer: @unchecked Sendable {
    let path: String
    private let device: Int32
    private let host: Int32
    private let lock = NSLock()
    private var bytes: [UInt8] = []
    private var reading = true
    private var running = true

    init() {
        var device: Int32 = -1
        var host: Int32 = -1
        precondition(openpty(&device, &host, nil, nil, nil) == 0)
        var settings = termios()
        tcgetattr(host, &settings)
        cfmakeraw(&settings)
        tcsetattr(host, TCSANOW, &settings)
        _ = fcntl(device, F_SETFL, O_NONBLOCK)
        self.device = device
        self.host = host
        path = String(cString: ttyname(host))

        Thread.detachNewThread { [self] in
            while tick() { usleep(2_000) }
            Darwin.close(device)
            Darwin.close(host)
        }
    }

    private func tick() -> Bool {
        lock.lock()
        defer { lock.unlock() }
        if reading {
            var buffer = [UInt8](repeating: 0, count: 4096)
            let count = Darwin.read(device, &buffer, buffer.count)
            if count > 0 { bytes += buffer.prefix(count) }
        }
        return running
    }

    var received: [UInt8] { lock.withLock { bytes } }
    func clear() { lock.withLock { bytes = [] } }
    func send(_ reply: [UInt8]) { _ = Darwin.write(device, reply, reply.count) }
    func stop() { lock.withLock { running = false } }

    /// Stops reading, like a stalled USB device.
    func stall() { lock.withLock { reading = false } }
    func unstall() { lock.withLock { reading = true } }

    /// Stops reading and fills the output buffer, so the host's next write blocks.
    func stallWithFullBuffer() {
        stall()
        _ = fcntl(host, F_SETFL, O_NONBLOCK)
        let junk = [UInt8](repeating: 1, count: 64)
        while Darwin.write(host, junk, 64) > 0 {}
        while Darwin.write(host, junk, 1) > 0 {}
    }
}

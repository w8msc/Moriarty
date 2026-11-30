import Foundation
import Observation

/// Talks to a K1EL WinKeyer or a WinKeyer 2.3 emulator such as the Mortty v5
/// running K3NG's CW Keyer. Only WK2 commands are used, so it works with both.
@MainActor
@Observable
final class WinKeyer {

    // MARK: - Protocol constants (K1EL WinKeyer 2 datasheet)

    private enum Cmd {
        static let admin: UInt8         = 0x00
        static let setSpeed: UInt8      = 0x02
        static let pinConfig: UInt8     = 0x09
        static let clearBuffer: UInt8   = 0x0A
        static let keyImmediate: UInt8  = 0x0B
        static let setMode: UInt8       = 0x0E
        static let requestStatus: UInt8 = 0x15
    }

    private enum Admin {
        static let hostOpen: UInt8  = 0x02   // keyer replies with its version byte
        static let hostClose: UInt8 = 0x03   // returns keyer to standalone mode
    }

    private enum Mode {
        // Bits 4–5 = 00 selects iambic B. Bit 2 turns on serial echo, which
        // sends each character back as it's keyed so we can show it and
        // pace how much text we hand the keyer. Paddle echo (bit 6) stays off:
        // handleEcho would count paddled characters against inFlight.
        static let serialEcho: UInt8 = 0x04
    }

    /// Pin configuration bits.
    /// ⚠️ VERIFY keyOut1/keyOut2 against the "Set PinConfig" section of the
    /// WK2 datasheet and on your Mortty. If choosing Radio 1 keys the Radio 2
    /// jack, swap these two values.
    private enum PinConfig {
        static let ptt: UInt8      = 0x01
        static let sidetone: UInt8 = 0x02
        static let keyOut1: UInt8  = 0x04
        static let keyOut2: UInt8  = 0x08
    }

    /// Characters the WinKeyer can send. Everything else is dropped.
    private static let sendable: Set<UInt8> = Set(
        "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 ./?=+-,'\"():;@".utf8
    )

    // MARK: - Connection state

    var availablePorts: [String] = []
    var selectedPort: String?
    /// The Mortty uses 1200 8N1. A genuine K1EL keyer uses 1200 8N2.
    var useTwoStopBits = false
    var errorMessage: String?

    private(set) var isConnected = false
    private(set) var isConnecting = false
    private(set) var firmwareVersion: Int?

    // MARK: - Keyer state

    private(set) var isBusy = false
    private(set) var isTuning = false
    private(set) var sentText = ""

    var wpm = 25 {
        didSet { if isConnected { sendSpeed() } }
    }

    var radio = 1 {
        didSet { if isConnected { sendPinConfig() } }
    }

    /// Characters waiting here plus characters handed to the keyer but not yet keyed.
    var queuedCount: Int { pending.count + inFlight }

    private var port: SerialPort?
    private var pending: [UInt8] = []
    private var inFlight = 0
    private var xoff = false
    private var connectTimeout: Task<Void, Never>?
    private var tuneTimeout: Task<Void, Never>?

    /// Keep only a few characters inside the keyer at a time, so Abort and
    /// typo corrections take effect almost immediately.
    private let maxInFlight = 8

    // MARK: - Connecting

    func refreshPorts() {
        availablePorts = SerialPort.availablePorts()
        if selectedPort == nil || !availablePorts.contains(selectedPort!) {
            selectedPort = availablePorts.first
        }
    }

    func connect() {
        guard !isConnected, !isConnecting, let path = selectedPort else { return }
        errorMessage = nil

        let port = SerialPort(path: path)
        port.onData = { [weak self] bytes in self?.handle(bytes) }
        port.onClose = { [weak self] in self?.connectionLost() }

        do {
            try port.open(stopBits: useTwoStopBits ? 2 : 1)
        } catch {
            errorMessage = error.localizedDescription
            return
        }

        self.port = port
        firmwareVersion = nil
        isConnecting = true
        guard port.write([Cmd.admin, Admin.hostOpen]) else { return }

        // If the keyer hasn't answered within two seconds, give up.
        connectTimeout = Task { [weak self] in
            try? await Task.sleep(for: .seconds(2))
            guard !Task.isCancelled, let self, self.isConnecting else { return }
            self.errorMessage = """
                No WinKeyer response on \(path). If this is a Mortty, set the \
                rear switch to CW (green LED lit), then unplug and replug the USB cable.
                """
            self.teardown()
        }
    }

    func disconnect() {
        if isTuning { tune(false) }
        if isConnected { port?.write([Cmd.admin, Admin.hostClose]) }
        teardown()
    }

    // MARK: - Sending

    func send(_ text: String) {
        guard isConnected else { return }
        let cleaned = text
            .replacingOccurrences(of: "\n", with: " ")
            .uppercased()
        let bytes = cleaned.utf8.filter { Self.sendable.contains($0) }
        pending.append(contentsOf: bytes)
        pump()
    }

    /// Stops sending right away and throws away everything queued.
    func abort() {
        pending.removeAll()
        inFlight = 0
        port?.write([Cmd.clearBuffer])
        if isTuning { tune(false) }
    }

    /// Holds the key down for tuning. Releases automatically after 10 seconds.
    func tune(_ on: Bool) {
        guard isConnected, let port else { return }
        // Until a key-up has been written, assume the key may be down. A failed
        // write goes through connectionLost(), which relies on isTuning to warn.
        if on { isTuning = true }
        guard port.write([Cmd.keyImmediate, on ? 0x01 : 0x00]) else { return }
        isTuning = on

        tuneTimeout?.cancel()
        tuneTimeout = nil
        if on {
            tuneTimeout = Task { [weak self] in
                try? await Task.sleep(for: .seconds(10))
                guard !Task.isCancelled, let self, self.isTuning else { return }
                self.tune(false)
            }
        }
    }

    func clearSentText() {
        sentText = ""
    }

    // MARK: - Private

    private func configure() {
        port?.write([Cmd.setMode, Mode.serialEcho])
        sendSpeed()
        sendPinConfig()
        port?.write([Cmd.requestStatus])
    }

    private func sendSpeed() {
        let value = UInt8(min(max(wpm, 5), 99))
        port?.write([Cmd.setSpeed, value])
    }

    private func sendPinConfig() {
        let keyOut = radio == 1 ? PinConfig.keyOut1 : PinConfig.keyOut2
        port?.write([Cmd.pinConfig, PinConfig.ptt | PinConfig.sidetone | keyOut])
    }

    /// Hands queued characters to the keyer while it has room.
    private func pump() {
        guard isConnected, let port else { return }
        while !xoff, inFlight < maxInFlight, !pending.isEmpty {
            guard port.write([pending[0]]) else { return }  // connectionLost() has cleaned up
            pending.removeFirst()
            inFlight += 1
        }
    }

    private func handle(_ bytes: [UInt8]) {
        for byte in bytes {
            guard port != nil else { return }  // a write failed partway through

            // The first byte after "host open" is the firmware version
            // (23 means WinKeyer 2.3, which is what the Mortty reports).
            if isConnecting {
                firmwareVersion = Int(byte)
                connectTimeout?.cancel()
                connectTimeout = nil
                isConnecting = false
                isConnected = true
                configure()
                continue
            }

            switch byte & 0xC0 {
            case 0xC0: handleStatus(byte)
            case 0x80: break  // speed pot reading; not used yet
            default:   handleEcho(byte)
            }
        }
    }

    private func handleStatus(_ byte: UInt8) {
        xoff = (byte & 0x01) != 0
        let paddleBreakIn = (byte & 0x02) != 0
        isBusy = (byte & 0x04) != 0

        // Touching the paddle makes the keyer discard its buffer, so we do too.
        if paddleBreakIn {
            pending.removeAll()
            inFlight = 0
        }
        // When the keyer goes idle, nothing is left inside it.
        if !isBusy {
            inFlight = 0
        }
        pump()
    }

    private func handleEcho(_ byte: UInt8) {
        sentText.append(Character(UnicodeScalar(byte)))
        if inFlight > 0 { inFlight -= 1 }
        pump()
    }

    private func connectionLost() {
        errorMessage = isTuning
            ? "Lost contact with the keyer while tuning. YOUR TRANSMITTER MAY STILL BE KEYED: check it now, and unplug the keyer if needed."
            : "Lost contact with the keyer. Check the USB cable, then connect again."
        teardown()
    }

    private func teardown() {
        connectTimeout?.cancel()
        connectTimeout = nil
        tuneTimeout?.cancel()
        tuneTimeout = nil
        port?.close()
        port = nil
        isConnected = false
        isConnecting = false
        isBusy = false
        isTuning = false
        xoff = false
        pending.removeAll()
        inFlight = 0
    }
}

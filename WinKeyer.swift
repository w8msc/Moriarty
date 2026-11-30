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

    /// Version bytes accepted as a reply to "host open": WK1 (10) through WK3 (31).
    /// Status, speed pot and echo bytes all fall outside this range.
    private static let versions: ClosedRange<UInt8> = 10...31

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

    /// Characters the WinKeyer can send. Others are reported in `droppedText`.
    private static let sendable: Set<UInt8> = Set(
        "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 ./?=+-,'\"():;@".utf8
    )

    /// Typographic characters, which macOS may substitute while typing or
    /// pasting, and their plain equivalents.
    private static let plainEquivalents: [Character: String] = [
        "\u{2018}": "'", "\u{2019}": "'",                     // curly single quotes
        "\u{201C}": "\"", "\u{201D}": "\"",                   // curly double quotes
        "\u{2010}": "-", "\u{2011}": "-", "\u{2012}": "-",    // hyphens, figure dash
        "\u{2013}": "-", "\u{2014}": "-", "\u{2212}": "-",    // en and em dash, minus
        "\u{2026}": "...",
    ]

    /// Longest `sentText` kept, and how much is left after trimming. Trimming
    /// in large steps keeps the visible text from shifting on every character.
    static let sentTextLimit = 4000
    static let sentTextKept = 3000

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
    /// Characters left out of the most recent `send` because Morse or the
    /// keyer has no equivalent. Each is listed once.
    private(set) var droppedText = ""

    var wpm = 25 {
        didSet { if isConnected { sendSpeed() } }
    }

    var radio = 1 {
        didSet {
            guard isConnected, radio != oldValue else { return }
            // Never move a live key line from one transmitter to the other.
            if isTuning || isBusy || queuedCount > 0 { abort() }
            sendPinConfig()
        }
    }

    /// Characters waiting here plus characters handed to the keyer but not yet keyed.
    var queuedCount: Int { pending.count + inFlight }

    private var port: SerialPort?
    private var pending: [UInt8] = []
    private var inFlight = 0
    private var xoff = false
    private var paddleBreakIn = false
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
            // It may have opened without our hearing the reply; don't leave it
            // in host mode.
            self.port?.write([Cmd.admin, Admin.hostClose])
            self.teardown()
            self.errorMessage = """
                No WinKeyer response on \(path). If this is a Mortty, set the \
                rear switch to CW (green LED lit), then unplug and replug the USB cable.
                """
        }
    }

    func disconnect() {
        let wasTuning = isTuning
        if isTuning { tune(false) }
        if isConnected { port?.write([Cmd.admin, Admin.hostClose]) }
        // The key-up may be among the bytes that never went out.
        if !teardown(), wasTuning { errorMessage = Self.keyedWarning }
    }

    // MARK: - Sending

    func send(_ text: String) {
        guard isConnected else { return }
        var dropped = ""
        // Go by whole characters, so an accented letter is reported rather
        // than losing its accent or only part of itself.
        for character in text {
            let plain = character.isWhitespace
                ? " "
                : Self.plainEquivalents[character] ?? character.uppercased()
            if plain.utf8.allSatisfy(Self.sendable.contains) {
                pending.append(contentsOf: plain.utf8)
            } else if !dropped.contains(character) {
                dropped.append(character)
            }
        }
        droppedText = dropped
        pump()
    }

    /// Stops sending right away and throws away everything queued.
    func abort() {
        pending.removeAll()
        inFlight = 0
        paddleBreakIn = false  // a way out if the end of a break-in is missed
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
        // During a break-in the keyer ignores text, so hold it here until it ends.
        while !xoff, !paddleBreakIn, inFlight < maxInFlight, !pending.isEmpty {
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
                guard Self.versions.contains(byte) else { continue }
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
        let breakInStarted = (byte & 0x02) != 0 && !paddleBreakIn
        paddleBreakIn = (byte & 0x02) != 0
        isBusy = (byte & 0x04) != 0

        // Touching the paddle makes the keyer discard its buffer, so we do too.
        // Only at the start: status repeats, and text typed since then is kept.
        if breakInStarted {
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
        if sentText.utf8.count > Self.sentTextLimit {
            sentText = String(sentText.suffix(Self.sentTextKept))
        }
        if inFlight > 0 { inFlight -= 1 }
        pump()
    }

    private static let keyedWarning = "Lost contact with the keyer while tuning. YOUR TRANSMITTER MAY STILL BE KEYED: check it now, and unplug the keyer if needed."

    private func connectionLost() {
        errorMessage = isTuning
            ? Self.keyedWarning
            : "Lost contact with the keyer. Check the USB cable, then connect again."
        teardown()
    }

    /// Returns false if output still waiting to be sent had to be thrown away.
    @discardableResult
    private func teardown() -> Bool {
        connectTimeout?.cancel()
        connectTimeout = nil
        tuneTimeout?.cancel()
        tuneTimeout = nil
        let sentEverything = port?.close() ?? true
        port = nil
        isConnected = false
        isConnecting = false
        isBusy = false
        isTuning = false
        xoff = false
        paddleBreakIn = false
        pending.removeAll()
        inFlight = 0
        return sentEverything
    }
}

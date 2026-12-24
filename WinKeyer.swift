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
        static let setupSpeedPot: UInt8 = 0x05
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
    /// The output bits match K3NG, and Radio 1 was confirmed on a Mortty v5.
    /// K1EL's WK2 datasheet has the two swapped.
    private enum PinConfig {
        static let ptt: UInt8      = 0x01
        static let sidetone: UInt8 = 0x02
        static let keyOut1: UInt8  = 0x04
        static let keyOut2: UInt8  = 0x08
    }

    /// The speed knob's lowest speed and how far it goes above that: 5 to 40 WPM.
    /// K1EL only documents 32 steps, so a genuine WinKeyer may not reach the top.
    private enum SpeedPot {
        static let lowest: UInt8 = 5
        static let range: UInt8  = 35
        /// How far apart the knob's speeds are, in WPM.
        static let interval = 2
    }

    /// Characters the WinKeyer can send. Others are reported in `droppedText`.
    private nonisolated static let sendable: Set<UInt8> = Set(
        "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 ./?=+-,'\"():;@".utf8
    )

    /// Typographic characters, which macOS may substitute while typing or
    /// pasting, and their plain equivalents.
    private nonisolated static let plainEquivalents: [Character: String] = [
        "\u{2018}": "'", "\u{2019}": "'",                     // curly single quotes
        "\u{201C}": "\"", "\u{201D}": "\"",                   // curly double quotes
        "\u{2010}": "-", "\u{2011}": "-", "\u{2012}": "-",    // hyphens, figure dash
        "\u{2013}": "-", "\u{2014}": "-", "\u{2212}": "-",    // en and em dash, minus
        "\u{2026}": "...",
    ]

    /// Roughly how long each character takes, in dits, including the gap after it.
    private static let morseLength: [UInt8: Int] = {
        let codes = "A.- B-... C-.-. D-.. E. F..-. G--. H.... I.. J.--- K-.- L.-.. M-- N-. O--- "
            + "P.--. Q--.- R.-. S... T- U..- V...- W.-- X-..- Y-.-- Z--.. 0----- 1.---- 2..--- "
            + "3...-- 4....- 5..... 6-.... 7--... 8---.. 9----. ..-.-.- /-..-. ?..--.. =-...- "
            + "+.-.-. --....- ,--..-- '.----. \".-..-. (-.--. )-.--.- :---... ;-.-.-. @.--.-."
        var lengths: [UInt8: Int] = [UInt8(ascii: " "): 4]
        for code in codes.utf8.split(separator: UInt8(ascii: " ")) {
            lengths[code.first!] = code.dropFirst().reduce(2) { $0 + ($1 == UInt8(ascii: "-") ? 4 : 2) }
        }
        return lengths
    }()

    /// What will be sent for `text`, and the characters that can't be, each once.
    nonisolated static func encode(_ text: String) -> (bytes: [UInt8], dropped: String) {
        var bytes: [UInt8] = []
        var dropped = ""
        // Go by whole characters, so an accented letter is reported rather
        // than losing its accent or only part of itself.
        for character in text {
            let plain = character.isWhitespace
                ? " "
                : plainEquivalents[character] ?? character.uppercased()
            if plain.utf8.allSatisfy(sendable.contains) {
                bytes.append(contentsOf: plain.utf8)
            } else if !dropped.contains(character) {
                dropped.append(character)
            }
        }
        return (bytes, dropped)
    }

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
            if isBusy || queuedCount > 0 { abort() }
            sendPinConfig()
        }
    }

    /// Characters waiting here plus characters handed to the keyer but not yet keyed.
    var queuedCount: Int { pending.count + inFlight.count }

    /// Text from this app is being sent; paddle sending doesn't count.
    var isSending: Bool { batchLength > 0 }

    /// How much of it has been sent, 0 to 1, by approximate Morse length.
    var progress: Double {
        guard batchLength > 0 else { return 0 }
        let left = (pending + inFlight).reduce(0) { $0 + Self.morseLength[$1, default: 0] }
        return 1 - Double(left) / Double(batchLength)
    }

    private var port: SerialPort?
    private var pending: [UInt8] = []
    private var inFlight: [UInt8] = []
    /// Total length of the text being sent, in dits. Zero when none is.
    private var batchLength = 0
    private var xoff = false
    private var paddleBreakIn = false
    /// The speed last set by the knob. Nil until it reports after connecting.
    private var knobSpeed: Int?
    private var connectTimeout: Task<Void, Never>?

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

    /// Stops sending, releases the key, returns the keyer to standalone mode and
    /// closes the port. Also used when quitting.
    func disconnect() {
        if isConnected {
            abort()  // otherwise the keyer would finish the text in its buffer
            port?.write([Cmd.admin, Admin.hostClose])
        }
        teardown()
    }

    // MARK: - Sending

    func send(_ text: String) {
        guard isConnected else { return }
        let encoded = Self.encode(text)
        pending += encoded.bytes
        batchLength += encoded.bytes.reduce(0) { $0 + Self.morseLength[$1, default: 0] }
        droppedText = encoded.dropped
        pump()
    }

    /// Stops sending right away and throws away everything queued.
    func abort() {
        clearQueue()
        paddleBreakIn = false  // a way out if the end of a break-in is missed
        if port?.write([Cmd.clearBuffer]) == true { port?.write([Cmd.keyImmediate, 0]) }
    }

    func clearSentText() {
        sentText = ""
    }

    // MARK: - Private

    private func configure() {
        port?.write([Cmd.setMode, Mode.serialEcho])
        sendSpeed()
        knobSpeed = nil
        port?.write([Cmd.setupSpeedPot, SpeedPot.lowest, SpeedPot.range, 0])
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
        while !xoff, !paddleBreakIn, inFlight.count < maxInFlight, !pending.isEmpty {
            guard port.write([pending[0]]) else { return }  // connectionLost() has cleaned up
            inFlight.append(pending.removeFirst())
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
            case 0x80: handleSpeedPot(byte)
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
            clearQueue()
        }
        // When the keyer goes idle, nothing is left inside it.
        if !isBusy {
            inFlight.removeAll()
        }
        pump()
        endBatchIfDone()
    }

    /// The speed knob was turned. The keyer only reports it; the speed is ours to set.
    /// It moves to multiples of the interval, plus the ends of its range, so that it
    /// isn't too sensitive.
    private func handleSpeedPot(_ byte: UInt8) {
        let lowest = Int(SpeedPot.lowest), highest = lowest + Int(SpeedPot.range)
        var exact = min(lowest + Int(byte & 0x3F), highest)
        // Turned all the way, a knob can stop 1 short of the end of its range.
        if exact <= lowest + 1 {
            exact = lowest
        } else if exact >= highest - 1 {
            exact = highest
        }
        let atEnd = exact == lowest || exact == highest
        let interval = SpeedPot.interval
        let nearest = (exact + interval / 2) / interval * interval
        let speed = atEnd ? exact : min(max(nearest, lowest), highest)
        guard speed != knobSpeed else { return }  // keep a speed set in the app until the knob really moves
        if let knobSpeed, !atEnd {
            // Turn a little past halfway to the next speed, so it can't flicker between two.
            let needed = min(interval, interval / 2 + 2, abs(speed - knobSpeed))
            if abs(exact - knobSpeed) < needed { return }
        }
        knobSpeed = speed
        if speed != wpm { wpm = speed }
    }

    private func handleEcho(_ byte: UInt8) {
        sentText.append(Character(UnicodeScalar(byte)))
        if sentText.utf8.count > Self.sentTextLimit {
            sentText = String(sentText.suffix(Self.sentTextKept))
        }
        if !inFlight.isEmpty { inFlight.removeFirst() }
        pump()
        endBatchIfDone()
    }

    private func endBatchIfDone() {
        if queuedCount == 0, !isBusy { batchLength = 0 }
    }

    private func clearQueue() {
        pending.removeAll()
        inFlight.removeAll()
        batchLength = 0
    }

    private func connectionLost() {
        errorMessage = "Lost contact with the keyer. Check the USB cable, then connect again."
        teardown()
    }

    /// Returns false if output still waiting to be sent had to be thrown away.
    @discardableResult
    private func teardown() -> Bool {
        connectTimeout?.cancel()
        connectTimeout = nil
        let sentEverything = port?.close() ?? true
        port = nil
        isConnected = false
        isConnecting = false
        isBusy = false
        xoff = false
        paddleBreakIn = false
        clearQueue()
        return sentEverything
    }
}

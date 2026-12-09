import Foundation
import Observation

// The macro and tap logic is ported to Macros.kt; keep the two in step.

/// A one-touch message. <MYCALL> and <GRID> are filled in when it's used. One
/// ending in <TX> is sent at once, along with whatever is in the text box; the
/// rest are only added to the box.
struct Macro: Equatable {
    var label: String
    var message: String

    static let tx = "<TX>", myCall = "<MYCALL>", grid = "<GRID>"
    static let maxLabel = 6

    static let starters = [
        Macro(label: "CQ", message: "CQ CQ CQ DE <MYCALL> <MYCALL> K<TX>"),
        Macro(label: "CALL", message: "<MYCALL><TX>"),
        Macro(label: "DE", message: "DE <MYCALL> K<TX>"),
        Macro(label: "RST", message: "UR RST 599 599 "),
        Macro(label: "NAME", message: "NAME "),
        Macro(label: "QTH", message: "QTH "),
        Macro(label: "GRID", message: "GRID <GRID> "),
        Macro(label: "AGN", message: "AGN?<TX>"),
        Macro(label: "TU 73", message: "TU 73 DE <MYCALL><TX>"),
        Macro(label: "QRZ", message: "QRZ? DE <MYCALL> K<TX>"),
    ]

    var isEmpty: Bool { message.allSatisfy(\.isWhitespace) }
    var sends: Bool { trimmed.uppercased().hasSuffix(Self.tx) }

    private var trimmed: String {
        var text = message
        while text.last?.isWhitespace == true { text.removeLast() }
        return text
    }

    /// The message without a final <TX>.
    private var body: String { sends ? String(trimmed.dropLast(Self.tx.count)) : message }

    private static func fill(_ text: String, _ call: String, _ grid: String) -> String {
        text.replacingOccurrences(of: myCall, with: call, options: .caseInsensitive)
            .replacingOccurrences(of: Self.grid, with: grid, options: .caseInsensitive)
    }

    func expand(call: String, grid: String) -> String { Self.fill(body, call, grid) }

    /// Why it can't be used, or nil.
    func missing(call: String, grid: String) -> String? {
        let text = message.uppercased()
        if text.contains(Self.myCall), call.isEmpty { return "Needs My call" }
        if text.contains(Self.grid), grid.isEmpty { return "Needs grid square" }
        return nil
    }

    /// What is wrong with the message, or nil.
    var problem: String? {
        if body.uppercased().contains(Self.tx) { return "<TX> can only be used once, at the end." }
        let plain = Self.fill(body, "", "")
        if plain.contains("<") || plain.contains(">") { return "Use only <MYCALL>, <GRID> and <TX> in < >." }
        let dropped = WinKeyer.encode(plain).dropped
        return dropped.isEmpty ? nil : "No Morse equivalent: \(dropped)"
    }

    /// Adds macro text after what's in the box, with a space between them if there isn't one.
    static func join(_ box: String, _ addition: String) -> String {
        guard let last = box.last, let first = addition.first,
              !last.isWhitespace, !first.isWhitespace else { return box + addition }
        return box + " " + addition
    }
}

/// Light or dark colors, or whichever the system uses.
enum Appearance: String, CaseIterable {
    case system, light, dark

    var label: String { rawValue.capitalized }
}

/// Everything the user sets, saved as it changes.
@MainActor
@Observable
final class AppSettings {
    @ObservationIgnored private let defaults: UserDefaults

    private(set) var myCall: String
    private(set) var grid: String
    private(set) var macros: [Macro]
    var twoStopBits: Bool { didSet { defaults.set(twoStopBits, forKey: "twoStopBits") } }
    /// The chosen port, kept even while it's unplugged.
    var port: String? { didSet { defaults.set(port, forKey: "port") } }
    var appearance: Appearance { didSet { defaults.set(appearance.rawValue, forKey: "appearance") } }

    init(defaults: UserDefaults = .standard) {
        self.defaults = defaults
        myCall = defaults.string(forKey: "myCall") ?? ""
        grid = defaults.string(forKey: "grid") ?? ""
        twoStopBits = defaults.bool(forKey: "twoStopBits")
        port = defaults.string(forKey: "port")
        appearance = defaults.string(forKey: "appearance").flatMap(Appearance.init) ?? .system
        macros = Macro.starters.enumerated().map { index, starter in
            Macro(label: defaults.string(forKey: "macroLabel\(index)") ?? starter.label,
                  message: defaults.string(forKey: "macroMessage\(index)") ?? starter.message)
        }
    }

    static func isValidCall(_ text: String) -> Bool {
        text.range(of: "^[A-Z0-9]+(/[A-Z0-9]+)*$", options: .regularExpression) != nil
    }

    static func isValidGrid(_ text: String) -> Bool {
        text.range(of: "^[A-R]{2}[0-9]{2}([A-X]{2})?$", options: .regularExpression) != nil
    }

    /// Saves a valid or blank call and returns true, or leaves the old one alone.
    func updateCall(_ text: String) -> Bool {
        let call = text.trimmingCharacters(in: .whitespaces).uppercased()
        guard call.isEmpty || Self.isValidCall(call) else { return false }
        myCall = call
        defaults.set(call, forKey: "myCall")
        return true
    }

    func updateGrid(_ text: String) -> Bool {
        let value = text.trimmingCharacters(in: .whitespaces).uppercased()
        guard value.isEmpty || Self.isValidGrid(value) else { return false }
        grid = value
        defaults.set(value, forKey: "grid")
        return true
    }

    func updateMacro(_ index: Int, _ macro: Macro) {
        macros[index] = macro
        defaults.set(macro.label, forKey: "macroLabel\(index)")
        defaults.set(macro.message, forKey: "macroMessage\(index)")
    }
}

/// Ignores clicks that probably weren't meant for what the button has just become.
@MainActor
final class TapGuard {
    enum Action { case send, stop, ignore }

    static let afterStop = 0.5, doubleTap = 0.3

    private var wasSending = false
    private var stoppedAt = -Double.infinity
    private var sentAt = -Double.infinity
    private var macroAt = -Double.infinity
    private var lastMacro = -1

    /// Call whenever the button's meaning may have changed. Times are in seconds.
    func update(isSending: Bool, now: Double) {
        if wasSending, !isSending { stoppedAt = now }
        wasSending = isSending
    }

    func tap(now: Double) -> Action {
        if now - sentAt < Self.doubleTap { return .ignore }
        if wasSending { return .stop }
        // A click meant for Stop, just too late, must not transmit the next draft.
        if now - stoppedAt < Self.afterStop { return .ignore }
        sentAt = now
        return .send
    }

    /// False for a quick repeat of the same macro.
    func macro(_ index: Int, now: Double) -> Bool {
        if index == lastMacro, now - macroAt < Self.afterStop { return false }
        lastMacro = index
        macroAt = now
        return true
    }
}

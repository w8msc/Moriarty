import SwiftUI
import AppKit

struct ContentView: View {
    @Bindable var keyer: WinKeyer
    var settings: AppSettings
    @State private var draft = ""
    @State private var guardian = TapGuard()
    @FocusState private var inputFocused: Bool

    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            connectionBar
            Divider()
            controls
            sentView
            macroButtons
            inputRow
            if !keyer.droppedText.isEmpty {
                Text("Not sent (no Morse equivalent): \(keyer.droppedText)")
                    .font(.callout)
                    .foregroundStyle(.red)
            }
        }
        .padding()
        .frame(minWidth: 620, minHeight: 400)
        .onAppear { keyer.refreshPorts() }
        .onChange(of: settings.appearance, initial: true) { apply(settings.appearance) }
        .onChange(of: keyer.isConnected) {
            if keyer.isConnected { inputFocused = true }
        }
        .onChange(of: keyer.isSending) {
            guardian.update(isSending: keyer.isSending, now: now)
        }
        .onChange(of: keyer.droppedText) {
            guard !keyer.droppedText.isEmpty else { return }
            AccessibilityNotification.Announcement("Not sent: \(keyer.droppedText)").post()
        }
        .alert("Keyer problem", isPresented: errorShown) {
            Button("OK") {}
        } message: {
            Text(keyer.errorMessage ?? "")
        }
    }

    // MARK: - Connection

    private var connectionBar: some View {
        HStack(spacing: 10) {
            statusLabel

            Button(keyer.isConnected ? "Disconnect" : "Connect") {
                keyer.isConnected ? keyer.disconnect() : connect()
            }
            .keyboardShortcut("k", modifiers: .command)

            Menu {
                SettingsLink { Text("Settings") }
                Button("About Moriarty") { showAboutPanel() }
                Divider()
                Button("Exit") { NSApp.terminate(nil) }
            } label: {
                Image(systemName: "ellipsis.circle")
            }
            .menuStyle(.borderlessButton)
            .menuIndicator(.hidden)
            .fixedSize()
            .help("Menu")
            .accessibilityLabel("Menu")
        }
    }

    /// Connects to the port chosen in Settings, or the first one if none has been.
    private func connect() {
        keyer.refreshPorts()
        guard let port = settings.port ?? keyer.availablePorts.first,
              keyer.availablePorts.contains(port) else {
            keyer.errorMessage = settings.port == nil
                ? "No keyer found. Check the USB cable."
                : "The keyer chosen in Settings isn't connected. Plug it in, or choose another."
            return
        }
        settings.port = port
        keyer.selectedPort = port
        keyer.useTwoStopBits = settings.twoStopBits
        keyer.connect()
    }

    private var statusLabel: some View {
        HStack(spacing: 6) {
            Circle()
                .fill(statusColor)
                .frame(width: 9, height: 9)
            Text(statusText)
                .foregroundStyle(.secondary)
        }
    }

    private var statusText: String {
        if keyer.isConnecting { return "Connecting…" }
        guard keyer.isConnected else { return "Not connected" }
        let version = keyer.firmwareVersion.map { "WinKeyer \($0 / 10).\($0 % 10)" } ?? "WinKeyer"
        return keyer.isBusy ? "\(version), sending" : version
    }

    private var statusColor: Color {
        if keyer.isConnected { return keyer.isBusy ? .orange : .green }
        return keyer.isConnecting ? .yellow : .gray
    }

    // MARK: - Controls

    private var controls: some View {
        HStack(spacing: 20) {
            Stepper(value: $keyer.wpm, in: 5...60) {
                Text("\(keyer.wpm) WPM")
                    .monospacedDigit()
                    .frame(width: 70, alignment: .leading)
            }
            .help("Speed. Option-Up and Option-Down also change it.")

            Picker("Radio", selection: $keyer.radio) {
                Text("1").tag(1)
                Text("2").tag(2)
            }
            .pickerStyle(.segmented)
            .frame(width: 130)

            Spacer()
        }
        .disabled(!keyer.isConnected)
        .background {
            // Invisible buttons that give speed and Stop keyboard shortcuts.
            Group {
                Button("") { keyer.wpm = min(keyer.wpm + 1, 60) }
                    .keyboardShortcut(.upArrow, modifiers: .option)
                Button("") { keyer.wpm = max(keyer.wpm - 1, 5) }
                    .keyboardShortcut(.downArrow, modifiers: .option)
                Button("") { keyer.abort() }
                    .keyboardShortcut(.escape, modifiers: [])
            }
            .opacity(0)
            .accessibilityHidden(true)  // the visible controls already offer these
        }
    }

    // MARK: - Sent text

    private var sentView: some View {
        ScrollViewReader { proxy in
            ScrollView {
                Text(keyer.sentText.isEmpty ? "Sent CW appears here." : keyer.sentText)
                    .font(.system(size: 20, weight: .regular, design: .monospaced))
                    .foregroundStyle(keyer.sentText.isEmpty ? .secondary : .primary)
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .textSelection(.enabled)
                    .padding(10)
                Color.clear.frame(height: 1).id("end")
            }
            .onChange(of: keyer.sentText) {
                proxy.scrollTo("end", anchor: .bottom)
            }
        }
        .background(Color(nsColor: .textBackgroundColor))
        .clipShape(RoundedRectangle(cornerRadius: 6))
        .overlay(
            RoundedRectangle(cornerRadius: 6)
                .stroke(Color(nsColor: .separatorColor))
        )
        .contextMenu {
            Button("Clear") { keyer.clearSentText() }
        }
    }

    // MARK: - Macros

    private var now: Double { ProcessInfo.processInfo.systemUptime }

    /// Two rows of five. Prominent buttons transmit at once; the others only fill the text box.
    private var macroButtons: some View {
        Grid(horizontalSpacing: 8, verticalSpacing: 8) {
            ForEach(0..<2, id: \.self) { row in
                GridRow {
                    ForEach(row * 5..<row * 5 + 5, id: \.self) { macroButton($0) }
                }
            }
        }
    }

    @ViewBuilder
    private func macroButton(_ index: Int) -> some View {
        let macro = settings.macros[index]
        let ready = !macro.isEmpty && macro.missing(call: settings.myCall, grid: settings.grid) == nil
        let key = KeyEquivalent(Character(UnicodeScalar(UInt32(NSF1FunctionKey + index))!))
        let button = Button { use(macro, index) } label: {
            Text(macro.isEmpty ? " " : macro.label).frame(maxWidth: .infinity)
        }
        .keyboardShortcut(key, modifiers: [])
        .disabled(!ready || (macro.sends && !keyer.isConnected))
        .help("F\(index + 1)\(macro.isEmpty ? "" : ": \(macro.message)")")

        if macro.sends { button.buttonStyle(.borderedProminent) } else { button.buttonStyle(.bordered) }
    }

    private func use(_ macro: Macro, _ index: Int) {
        let text = Macro.join(draft, macro.expand(call: settings.myCall, grid: settings.grid))
        if !macro.sends { draft = text }
        else if guardian.macro(index, now: now) { submit(text) }
    }

    // MARK: - Input

    private var inputRow: some View {
        HStack(spacing: 10) {
            TextField("Type text to send and press Return", text: $draft)
                .textFieldStyle(.roundedBorder)
                .font(.system(.body, design: .monospaced))
                .focused($inputFocused)
                .onSubmit { submit(draft) }

            sendButton
        }
    }

    private var canSend: Bool { keyer.isConnected && !draft.allSatisfy(\.isWhitespace) }

    /// Send, or while sending, Stop with the progress behind it.
    private var sendButton: some View {
        Button {
            switch guardian.tap(now: now) {
            case .send: submit(draft)
            case .stop: keyer.abort()
            case .ignore: break
            }
        } label: {
            HStack {
                Text(keyer.isSending ? "Stop" : "Send")
                if keyer.isSending {
                    Spacer()
                    Text("\(keyer.queuedCount) left").monospacedDigit()
                }
            }
            .padding(.horizontal, 10)
            .frame(width: 170, height: 26)
            .background(alignment: .leading) {
                Rectangle().fill(.red.opacity(0.45)).frame(width: 170 * keyer.progress)
            }
            .background(keyer.isSending ? Color.red.opacity(0.2) : Color.secondary.opacity(0.2))
            .clipShape(RoundedRectangle(cornerRadius: 6))
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .opacity(keyer.isSending || canSend ? 1 : 0.5)
        .disabled(!keyer.isSending && !canSend)
        .help("Stops right away while sending (Esc)")
    }

    private func submit(_ text: String) {
        guard keyer.isConnected, !text.allSatisfy(\.isWhitespace) else { return }
        keyer.send(text + " ")
        draft = ""
    }

    private var errorShown: Binding<Bool> {
        Binding(
            get: { keyer.errorMessage != nil },
            set: { if !$0 { keyer.errorMessage = nil } }
        )
    }
}

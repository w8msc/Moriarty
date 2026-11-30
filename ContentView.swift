import SwiftUI

struct ContentView: View {
    @Bindable var keyer: WinKeyer
    @State private var draft = ""
    @FocusState private var inputFocused: Bool

    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            connectionBar
            Divider()
            controls
            sentView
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
        .onChange(of: keyer.isConnected) {
            if keyer.isConnected { inputFocused = true }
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
            Picker("Port", selection: $keyer.selectedPort) {
                if keyer.availablePorts.isEmpty {
                    Text("No keyer found").tag(String?.none)
                }
                ForEach(keyer.availablePorts, id: \.self) { path in
                    Text(path.replacingOccurrences(of: "/dev/", with: ""))
                        .tag(Optional(path))
                }
            }
            .frame(maxWidth: 300)

            Button {
                keyer.refreshPorts()
            } label: {
                Image(systemName: "arrow.clockwise")
            }
            .help("Look for keyers again")
            .accessibilityLabel("Refresh ports")

            Toggle("2 stop bits", isOn: $keyer.useTwoStopBits)
                .help("Leave off for the Mortty. Turn on for a genuine K1EL WinKeyer.")

            Spacer()

            statusLabel

            Button(keyer.isConnected ? "Disconnect" : "Connect") {
                keyer.isConnected ? keyer.disconnect() : keyer.connect()
            }
            .disabled(keyer.selectedPort == nil || keyer.isConnecting)
            .keyboardShortcut("k", modifiers: .command)
        }
        .disabled(keyer.isConnecting)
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
        if keyer.isTuning { return "\(version), key down" }
        return keyer.isBusy ? "\(version), sending" : version
    }

    private var statusColor: Color {
        if keyer.isTuning { return .red }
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

            Toggle("Tune", isOn: Binding(
                get: { keyer.isTuning },
                set: { keyer.tune($0) }
            ))
            .toggleStyle(.button)
            .help("Holds the key down for up to 10 seconds")

            Button("Stop sending") { keyer.abort() }
                .keyboardShortcut(.escape, modifiers: [])
                .help("Stops CW right away (Esc)")
        }
        .disabled(!keyer.isConnected)
        .background {
            // Invisible buttons that give the speed control keyboard shortcuts.
            Group {
                Button("") { keyer.wpm = min(keyer.wpm + 1, 60) }
                    .keyboardShortcut(.upArrow, modifiers: .option)
                Button("") { keyer.wpm = max(keyer.wpm - 1, 5) }
                    .keyboardShortcut(.downArrow, modifiers: .option)
            }
            .opacity(0)
            .accessibilityHidden(true)  // the stepper already offers this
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

    // MARK: - Input

    private var inputRow: some View {
        HStack(spacing: 10) {
            TextField("Type text to send and press Return", text: $draft)
                .textFieldStyle(.roundedBorder)
                .font(.system(.body, design: .monospaced))
                .focused($inputFocused)
                .onSubmit(sendDraft)

            Text("\(keyer.queuedCount) waiting")
                .monospacedDigit()
                .foregroundStyle(.secondary)
                .frame(width: 80, alignment: .trailing)

            Button("Send", action: sendDraft)
                .disabled(draft.isEmpty)
        }
        .disabled(!keyer.isConnected)
    }

    private func sendDraft() {
        guard !draft.isEmpty else { return }
        keyer.send(draft + " ")
        draft = ""
    }

    private var errorShown: Binding<Bool> {
        Binding(
            get: { keyer.errorMessage != nil },
            set: { if !$0 { keyer.errorMessage = nil } }
        )
    }
}

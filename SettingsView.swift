import SwiftUI

struct SettingsView: View {
    @Bindable var settings: AppSettings
    var keyer: WinKeyer

    var body: some View {
        TabView {
            GeneralSettings(settings: settings, keyer: keyer)
                .tabItem { Label("General", systemImage: "gearshape") }
            MacroSettings(settings: settings)
                .tabItem { Label("Macros", systemImage: "square.grid.2x2") }
        }
        .frame(width: 520, height: 420)
    }
}

private struct GeneralSettings: View {
    @Bindable var settings: AppSettings
    var keyer: WinKeyer
    @State private var call = ""
    @State private var grid = ""
    @State private var callValid = true
    @State private var gridValid = true

    private var idle: Bool { !keyer.isConnected && !keyer.isConnecting }

    var body: some View {
        Form {
            Section("My station") {
                TextField("My call", text: $call)
                    .onChange(of: call) { callValid = settings.updateCall(call) }
                if !callValid { problem("Not saved: use letters, digits and /") }
                TextField("Grid square (optional)", text: $grid)
                    .onChange(of: grid) { gridValid = settings.updateGrid(grid) }
                if !gridValid { problem("Not saved: use 4 or 6 characters, like EN82 or EN82AB") }
            }
            Section("Keyer") {
                if !idle { Text("Disconnect to change these.").foregroundStyle(.secondary) }
                Group {
                    Picker("Port", selection: portChoice) {
                        if shownPort == nil { Text("No keyer found").tag(String?.none) }
                        if let port = shownPort, !keyer.availablePorts.contains(port) {
                            Text("\(name(port)) (not found)").tag(Optional(port))
                        }
                        ForEach(keyer.availablePorts, id: \.self) { Text(name($0)).tag(Optional($0)) }
                    }
                    Button("Look for keyers again") { keyer.refreshPorts() }
                    Picker("Stop bits", selection: $settings.twoStopBits) {
                        Text("1 (Mortty)").tag(false)
                        Text("2 (K1EL WinKeyer)").tag(true)
                    }
                    .pickerStyle(.radioGroup)
                }
                .disabled(!idle)
            }
            Section("Appearance") {
                Picker("Colors", selection: $settings.appearance) {
                    ForEach(Appearance.allCases, id: \.self) { Text($0.label).tag($0) }
                }
                .pickerStyle(.segmented)
            }
        }
        .formStyle(.grouped)
        .onAppear {
            call = settings.myCall
            grid = settings.grid
            if idle { keyer.refreshPorts() }
        }
    }

    private var shownPort: String? { settings.port ?? keyer.availablePorts.first }

    private var portChoice: Binding<String?> {
        Binding(get: { shownPort }, set: { settings.port = $0 })
    }

    private func name(_ path: String) -> String { path.replacingOccurrences(of: "/dev/", with: "") }

    private func problem(_ text: String) -> some View {
        Text(text).font(.callout).foregroundStyle(.red)
    }
}

private struct MacroSettings: View {
    var settings: AppSettings
    @State private var editing: EditedMacro?

    private struct EditedMacro: Identifiable { let id: Int }

    var body: some View {
        List {
            ForEach(settings.macros.indices, id: \.self) { index in
                let macro = settings.macros[index]
                HStack {
                    Text("F\(index + 1)").frame(width: 32, alignment: .leading).foregroundStyle(.secondary)
                    Text(macro.isEmpty ? "" : macro.label).frame(width: 64, alignment: .leading)
                    VStack(alignment: .leading) {
                        Text(macro.isEmpty ? "(empty)" : macro.message).lineLimit(1)
                        if let missing = macro.missing(call: settings.myCall, grid: settings.grid) {
                            Text(missing).font(.caption).foregroundStyle(.red)
                        }
                    }
                    Spacer()
                    Button("Edit…") { editing = EditedMacro(id: index) }
                        .accessibilityLabel("Edit macro \(index + 1)")
                }
            }
        }
        .sheet(item: $editing) { MacroEditor(settings: settings, index: $0.id) }
    }
}

private struct MacroEditor: View {
    var settings: AppSettings
    let index: Int
    @Environment(\.dismiss) private var dismiss
    @State private var label: String
    @State private var message: String

    init(settings: AppSettings, index: Int) {
        self.settings = settings
        self.index = index
        _label = State(initialValue: settings.macros[index].label)
        _message = State(initialValue: settings.macros[index].message)
    }

    private var macro: Macro {
        Macro(label: label.trimmingCharacters(in: .whitespaces), message: message)
    }

    private var problem: String? {
        macro.problem ?? (!macro.isEmpty && macro.label.isEmpty ? "Enter a label." : nil)
    }

    private var preview: String {
        if macro.isEmpty { return "Empty: the button does nothing." }
        if let missing = macro.missing(call: settings.myCall, grid: settings.grid) { return missing }
        let text = macro.expand(call: settings.myCall, grid: settings.grid).uppercased()
        return (macro.sends ? "Sends now: " : "Fills the box: ") + text
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            Text("Macro \(index + 1)").font(.headline)
            TextField("Label", text: $label)
                .onChange(of: label) { label = String(label.prefix(Macro.maxLabel)) }
            TextField("Message", text: $message).font(.system(.body, design: .monospaced))
            HStack {
                Text("Add to end:")
                ForEach([Macro.myCall, Macro.grid, Macro.tx], id: \.self) { tag in
                    Button(tag) { message += tag }
                }
            }
            if let problem { Text(problem).foregroundStyle(.red) }
            Text(preview).foregroundStyle(.secondary)
            HStack {
                Spacer()
                Button("Cancel", role: .cancel) { dismiss() }.keyboardShortcut(.cancelAction)
                Button("Save") { settings.updateMacro(index, macro); dismiss() }
                    .keyboardShortcut(.defaultAction)
                    .disabled(problem != nil)
            }
        }
        .textFieldStyle(.roundedBorder)
        .padding()
        .frame(width: 460)
    }
}

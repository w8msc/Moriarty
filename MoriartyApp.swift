import SwiftUI
import AppKit

@main
struct MoriartyApp: App {
    @NSApplicationDelegateAdaptor private var appDelegate: AppDelegate

    var body: some Scene {
        Window("Moriarty", id: "main") {
            ContentView(keyer: appDelegate.keyer, settings: appDelegate.settings)
        }
        .windowResizability(.contentMinSize)
        .commands {
            CommandGroup(replacing: .appInfo) {
                Button("About Moriarty") { showAboutPanel() }
            }
        }

        Settings {
            SettingsView(settings: appDelegate.settings, keyer: appDelegate.keyer)
        }
    }
}

/// Owns the keyer, so that cleanup at quit doesn't depend on a view existing.
@MainActor
final class AppDelegate: NSObject, NSApplicationDelegate {
    let keyer = WinKeyer()
    let settings = AppSettings()

    func applicationDidFinishLaunching(_ notification: Notification) {
        // Started from Terminal rather than as an app bundle, the app would otherwise stay
        // behind Terminal, with Terminal's menu bar showing.
        NSApp.setActivationPolicy(.regular)
        NSApp.activate(ignoringOtherApps: true)
    }

    func applicationWillTerminate(_ notification: Notification) {
        // Stop sending, release the key and send "host close" so the keyer returns to standalone mode.
        keyer.disconnect()
    }
}

/// The app's version, kept in step with versionName in android/app/build.gradle.kts.
let appVersion = "0.1"

/// The standard About box, filled in because a program run outside an app bundle has no
/// Info.plist to supply a name and version.
@MainActor
func showAboutPanel() {
    NSApp.activate(ignoringOtherApps: true)
    NSApp.orderFrontStandardAboutPanel(options: [
        .applicationName: "Moriarty",
        .applicationVersion: appVersion,
        .version: "",
        .credits: NSAttributedString(
            string: "Sends Morse code through a K1EL WinKeyer or a compatible keyer, such as the Mortty.",
            attributes: [.font: NSFont.systemFont(ofSize: NSFont.smallSystemFontSize)]
        ),
    ])
}

/// Sets the colors of every window and menu in the app.
@MainActor
func apply(_ appearance: Appearance) {
    NSApp.appearance = switch appearance {
    case .system: nil
    case .light: NSAppearance(named: .aqua)
    case .dark: NSAppearance(named: .darkAqua)
    }
}

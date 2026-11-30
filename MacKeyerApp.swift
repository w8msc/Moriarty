import SwiftUI
import AppKit

@main
struct MacKeyerApp: App {
    @NSApplicationDelegateAdaptor private var appDelegate: AppDelegate

    var body: some Scene {
        Window("MacKeyer", id: "main") {
            ContentView(keyer: appDelegate.keyer, settings: appDelegate.settings)
        }
        .windowResizability(.contentMinSize)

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

    func applicationWillTerminate(_ notification: Notification) {
        // Release the key and send "host close" so the keyer returns to standalone mode.
        keyer.disconnect()
    }
}

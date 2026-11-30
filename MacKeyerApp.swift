import SwiftUI
import AppKit

@main
struct MacKeyerApp: App {
    @NSApplicationDelegateAdaptor private var appDelegate: AppDelegate

    var body: some Scene {
        Window("MacKeyer", id: "main") {
            ContentView(keyer: appDelegate.keyer)
        }
        .windowResizability(.contentMinSize)
    }
}

/// Owns the keyer, so that cleanup at quit doesn't depend on a view existing.
@MainActor
final class AppDelegate: NSObject, NSApplicationDelegate {
    let keyer = WinKeyer()

    func applicationWillTerminate(_ notification: Notification) {
        // Release the key and send "host close" so the keyer returns to standalone mode.
        let wasTuning = keyer.isTuning
        keyer.disconnect()

        // The window's alert can't appear any more, so show the warning here.
        if wasTuning, let warning = keyer.errorMessage {
            let alert = NSAlert()
            alert.alertStyle = .critical
            alert.messageText = "Keyer problem"
            alert.informativeText = warning
            alert.runModal()
        }
    }
}

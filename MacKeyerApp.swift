import SwiftUI
import AppKit

@main
struct MacKeyerApp: App {
    @State private var keyer = WinKeyer()

    var body: some Scene {
        Window("MacKeyer", id: "main") {
            ContentView(keyer: keyer)
                .onReceive(NotificationCenter.default.publisher(
                    for: NSApplication.willTerminateNotification
                )) { _ in
                    // Send "host close" so the keyer returns to standalone mode.
                    keyer.disconnect()
                }
        }
        .windowResizability(.contentMinSize)
    }
}

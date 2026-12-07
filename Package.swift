// swift-tools-version: 5.9
// Exists so `swift test` can exercise the keyer code without any hardware.
import PackageDescription

let package = Package(
    name: "MacKeyer",
    platforms: [.macOS(.v14)],
    targets: [
        .target(
            name: "MacKeyerCore",
            path: ".",
            exclude: ["Tests", "android", "MacKeyerApp.swift", "ContentView.swift", "SettingsView.swift"],
            sources: ["SerialPort.swift", "WinKeyer.swift", "AppSettings.swift"]
        ),
        .testTarget(
            name: "MacKeyerCoreTests",
            dependencies: ["MacKeyerCore"],
            path: "Tests/MacKeyerCoreTests"
        ),
    ]
)

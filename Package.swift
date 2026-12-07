// swift-tools-version: 5.9
// Exists so `swift test` can exercise the keyer code without any hardware.
import PackageDescription

let package = Package(
    name: "Moriarty",
    platforms: [.macOS(.v14)],
    targets: [
        .target(
            name: "MoriartyCore",
            path: ".",
            exclude: ["Tests", "android", "MoriartyApp.swift", "ContentView.swift", "SettingsView.swift"],
            sources: ["SerialPort.swift", "WinKeyer.swift", "AppSettings.swift"]
        ),
        .testTarget(
            name: "MoriartyCoreTests",
            dependencies: ["MoriartyCore"],
            path: "Tests/MoriartyCoreTests"
        ),
    ]
)

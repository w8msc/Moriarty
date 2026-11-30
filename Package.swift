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
            exclude: ["Tests", "android", "MacKeyerApp.swift", "ContentView.swift"],
            sources: ["SerialPort.swift", "WinKeyer.swift"]
        ),
        .testTarget(
            name: "MacKeyerCoreTests",
            dependencies: ["MacKeyerCore"],
            path: "Tests/MacKeyerCoreTests"
        ),
    ]
)

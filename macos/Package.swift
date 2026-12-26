// swift-tools-version:5.7
// Lo Pro Аудиоклавиатура для macOS. Сборка: macos/build_app.sh (общий разбор текста берётся из windows/src/text.c).
import PackageDescription

let package = Package(
    name: "AudioKeyboard",
    platforms: [.macOS(.v12)],
    targets: [
        .target(name: "Core", path: "Sources/Core", cSettings: [.headerSearchPath("."), .unsafeFlags(["-w"])]),
        .executableTarget(
            name: "AudioKeyboard", dependencies: ["Core"], path: "Sources/AudioKeyboard",
            linkerSettings: [
                .linkedFramework("Carbon"), .linkedFramework("AVFoundation"), .linkedFramework("CoreAudio"),
                .linkedFramework("ApplicationServices"), .linkedFramework("AppKit"), .linkedFramework("SwiftUI"),
                .unsafeFlags(["-Xlinker", "-rpath", "-Xlinker", "@executable_path/../Frameworks"]),
            ]),
    ]
)

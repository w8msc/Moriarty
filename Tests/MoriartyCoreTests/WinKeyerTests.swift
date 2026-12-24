import XCTest
@testable import MoriartyCore

@MainActor
final class WinKeyerTests: XCTestCase {
    private var fakes: [FakeKeyer] = []
    private var keyers: [WinKeyer] = []

    override func tearDown() async throws {
        fakes.forEach { $0.unstall() }
        keyers.forEach { $0.disconnect() }
        await nap(0.05)
        fakes.forEach { $0.stop() }
        fakes = []
        keyers = []
    }

    // MARK: - Helpers

    private func nap(_ seconds: Double) async {
        try? await Task.sleep(for: .seconds(seconds))
    }

    private func wait(_ what: String, timeout: Double = 3, file: StaticString = #filePath,
                      line: UInt = #line, until condition: () -> Bool) async {
        let end = Date().addingTimeInterval(timeout)
        while !condition() {
            guard Date() < end else { return XCTFail("Timed out: \(what)", file: file, line: line) }
            await nap(0.01)
        }
    }

    private func makeFake() -> FakeKeyer {
        let fake = FakeKeyer()
        fakes.append(fake)
        return fake
    }

    private func makeKeyer() -> WinKeyer {
        let keyer = WinKeyer()
        keyers.append(keyer)
        return keyer
    }

    private func start(_ keyer: WinKeyer, _ fake: FakeKeyer) async {
        keyer.selectedPort = fake.path
        keyer.connect()
        await wait("host open") { fake.received == [0x00, 0x02] }
    }

    private func connected() async -> (FakeKeyer, WinKeyer) {
        let fake = makeFake(), keyer = makeKeyer()
        await start(keyer, fake)
        fake.clear()
        fake.send([23])
        await wait("configuration") { fake.received.count == 11 }
        fake.clear()
        return (fake, keyer)
    }

    // MARK: - Connecting

    func testConfiguresWithSerialEchoOnly() async {
        let fake = makeFake(), keyer = makeKeyer()
        await start(keyer, fake)
        fake.clear()
        fake.send([23])
        await wait("configuration") { fake.received.count == 11 }
        XCTAssertEqual(fake.received, [0x0E, 0x04, 0x02, 25, 0x05, 5, 35, 0, 0x09, 0x07, 0x15])
        XCTAssertEqual(keyer.firmwareVersion, 23)
    }

    func testStrayBytesDoNotConnect() async {
        let fake = makeFake(), keyer = makeKeyer()
        await start(keyer, fake)
        for byte: UInt8 in [0xC0, 0x90, 0x41, 0x00, 0xFF] { fake.send([byte]) }
        await nap(0.2)
        XCTAssertFalse(keyer.isConnected)
        fake.send([23])
        await wait("connect") { keyer.isConnected }
    }

    func testTimeoutReportsErrorAndSendsHostClose() async {
        let fake = makeFake(), keyer = makeKeyer()
        await start(keyer, fake)
        fake.clear()
        await wait("timeout") { !keyer.isConnecting }
        await wait("host close") { fake.received == [0x00, 0x03] }
        XCTAssertTrue(keyer.errorMessage?.contains("No WinKeyer") == true)
    }

    func testOldConnectTimeoutLeavesRetryAlone() async {
        let first = makeFake(), second = makeFake(), keyer = makeKeyer()
        await start(keyer, first)
        await nap(1.2)
        keyer.disconnect()
        await start(keyer, second)
        await nap(1.2)
        XCTAssertTrue(keyer.isConnecting)
        XCTAssertNil(keyer.errorMessage)
    }

    // MARK: - Sending

    func testSendsInWindowsPacedByEcho() async {
        let (fake, keyer) = await connected()
        keyer.send("CQ CQ DE TEST")
        await wait("first window") { fake.received.count == 8 }
        await nap(0.1)
        XCTAssertEqual(fake.received.count, 8)
        var echoed = 0
        await wait("drain queue") {
            let received = fake.received
            if echoed < received.count { fake.send([received[echoed]]); echoed += 1 }
            return keyer.queuedCount == 0
        }
        XCTAssertEqual(keyer.sentText, "CQ CQ DE TEST")
    }

    func testBreakInHoldsTextUntilItEnds() async {
        let (fake, keyer) = await connected()
        keyer.send("ABCDEFGHIJKL")
        fake.send([0xC2])
        await wait("queue cleared") { keyer.queuedCount == 0 }
        await nap(0.1)
        fake.clear()
        keyer.send("XY")
        fake.send([0xC6])
        await nap(0.2)
        XCTAssertEqual(fake.received, [])
        XCTAssertEqual(keyer.queuedCount, 2)
        fake.send([0xC0])
        await wait("held text") { fake.received == Array("XY".utf8) }
    }

    func testStopEndsStuckBreakIn() async {
        let (fake, keyer) = await connected()
        fake.send([0xC2])
        await nap(0.1)
        keyer.abort()
        keyer.send("Z")
        await wait("clear, then text") { fake.received == [0x0A, 0x0B, 0, 0x5A] }
    }

    func testTypographicCharactersBecomePlain() async {
        let (fake, keyer) = await connected()
        keyer.send("\u{2018}\u{2019}\u{201C}\u{201D}\u{2013}\u{2014}")
        await wait("plain text") { fake.received == Array("''\"\"--".utf8) }
        XCTAssertEqual(keyer.droppedText, "")
        keyer.abort()
        await wait("clear buffer") { fake.received.suffix(3) == [0x0A, 0x0B, 0] }
        fake.clear()
        keyer.send("A\u{2026}\r\nB\tc")
        await wait("ellipsis and spaces") { fake.received == Array("A... B C".utf8) }
        XCTAssertEqual(keyer.droppedText, "")
    }

    func testReportsDroppedCharactersUntilNextSend() async {
        let (fake, keyer) = await connected()
        keyer.send("a#e\u{301}b#")
        await wait("sendable text") { fake.received == Array("AB".utf8) }
        XCTAssertEqual(keyer.droppedText, "#e\u{301}")
        keyer.send("c")
        XCTAssertEqual(keyer.droppedText, "")
    }

    func testSentTextIsBoundedAndKeepsTheNewest() async {
        let (fake, keyer) = await connected()
        // Send in batches the pseudo-terminal can hold.
        func echo(_ text: String, untilLength length: Int) async {
            fake.send(Array(text.utf8))
            await wait("echoes") { keyer.sentText.count == length }
        }
        let batch = String(repeating: "E", count: 100)
        for n in 1...(WinKeyer.sentTextLimit / 100) { await echo(batch, untilLength: n * 100) }
        await echo("T", untilLength: WinKeyer.sentTextKept)
        XCTAssertTrue(keyer.sentText.hasSuffix("EET"))
        await echo("A", untilLength: WinKeyer.sentTextKept + 1)
    }

    // MARK: - Radio

    func testRadioChangeWhileSendingClearsFirst() async {
        let (fake, keyer) = await connected()
        keyer.send("ABCDEFGHIJKL")
        keyer.radio = 2
        await wait("ordered bytes") { fake.received.suffix(5) == [0x0A, 0x0B, 0, 0x09, 0x0B] }
        XCTAssertEqual(keyer.queuedCount, 0)
    }

    func testSpeedKnobSetsTheSpeed() async {
        let (fake, keyer) = await connected()
        fake.send([0x80])  // fully down
        await wait("lowest") { keyer.wpm == 5 }
        fake.send([0xA3])  // fully up
        await wait("highest") { keyer.wpm == 40 }
        fake.send([0xA3, 0xBF])  // no change, then out of range: nothing to send
        await nap(0.1)
        XCTAssertEqual(keyer.wpm, 40)
        XCTAssertEqual(fake.received, [2, 5, 2, 40])
        XCTAssertEqual(keyer.sentText, "")
        keyer.wpm = 55  // the app can still go past the knob
        XCTAssertEqual(keyer.wpm, 55)
    }

    func testKnobMovesByTheInterval() async {
        let (fake, keyer) = await connected()
        fake.send((5...40).map { 0x80 | UInt8($0 - 5) })
        await wait("steps up") {
            // 1 from an end counts as the end, so there is no 6.
            fake.received == ([5] + stride(from: 8, through: 40, by: 2)).flatMap { [2, UInt8($0)] }
        }
        fake.send([20, 21, 20, 19, 20, 21].map { 0x80 | ($0 - 5) })
        await wait("20") { keyer.wpm == 20 }
        await nap(0.1)
        XCTAssertEqual(keyer.wpm, 20)
        keyer.wpm = 33
        fake.send([0x80 | (19 - 5)])  // a nudge doesn't undo a speed set in the app
        await nap(0.1)
        XCTAssertEqual(keyer.wpm, 33)
        fake.send([0x80 | (22 - 5)])
        await wait("22") { keyer.wpm == 22 }
    }

    // MARK: - Failures

    func testFailedSendDisconnects() async {
        let (fake, keyer) = await connected()
        fake.stallWithFullBuffer()
        keyer.send("TEST")
        XCTAssertFalse(keyer.isConnected)
        XCTAssertNotNil(keyer.errorMessage)
    }

    func testBriefStallRecovers() async {
        let (fake, keyer) = await connected()
        fake.stallWithFullBuffer()
        DispatchQueue.global().asyncAfter(deadline: .now() + 0.08) { fake.unstall() }
        keyer.send("E")
        XCTAssertTrue(keyer.isConnected && keyer.isSending)
    }

    func testDisconnectIsBoundedWhenStalled() async {
        let (fake, keyer) = await connected()
        fake.stall()
        // If close() ever blocks again, free it so the suite fails instead of hanging.
        DispatchQueue.global().asyncAfter(deadline: .now() + 3) { fake.unstall() }
        let start = ContinuousClock.now
        keyer.disconnect()
        XCTAssertLessThan(ContinuousClock.now - start, .seconds(2))
        XCTAssertFalse(keyer.isConnected)
    }

    func testIdleDisconnectSendsTheSame() async {
        let (fake, keyer) = await connected()
        keyer.disconnect()
        await wait("last bytes") { fake.received == [0x0A, 0x0B, 0, 0x00, 0x03] }
        XCTAssertNil(keyer.errorMessage)
    }

    func testDisconnectWhileSendingClearsTheKeyer() async {
        let (fake, keyer) = await connected()
        keyer.send("CQ")
        await wait("text") { fake.received == Array("CQ".utf8) }
        fake.clear()
        keyer.disconnect()
        await wait("last bytes") { fake.received == [0x0A, 0x0B, 0, 0x00, 0x03] }
        XCTAssertFalse(keyer.isSending)
        XCTAssertNil(keyer.errorMessage)
    }

    // MARK: - Progress

    func testProgressFollowsEchoes() async {
        let (fake, keyer) = await connected()
        keyer.send("E0")  // 4 and 22 dits
        XCTAssertTrue(keyer.isSending)
        XCTAssertEqual(keyer.progress, 0, accuracy: 0.001)
        fake.send(Array("E".utf8))
        await wait("first echo") { keyer.queuedCount == 1 }
        XCTAssertEqual(keyer.progress, 4.0 / 26, accuracy: 0.001)
        fake.send([0xC4])
        await wait("busy") { keyer.isBusy }
        fake.send(Array("0".utf8))
        await wait("second echo") { keyer.queuedCount == 0 }
        XCTAssertTrue(keyer.isSending)  // until the last character is keyed
        fake.send([0xC0])
        await wait("idle") { !keyer.isSending }
    }

    func testStopBreakInAndPaddleAreNotSending() async {
        let (fake, keyer) = await connected()
        keyer.send("CQ")
        keyer.abort()
        XCTAssertFalse(keyer.isSending)
        keyer.send("CQ")
        fake.send([0xC6])
        await wait("break-in") { !keyer.isSending }
        XCTAssertTrue(keyer.isBusy)
    }

    // MARK: - Macros and settings

    func testMacros() {
        let macro = Macro(label: "CQ", message: "CQ DE <MYCALL> <grid><TX> ")
        XCTAssertTrue(macro.sends)
        XCTAssertEqual(macro.expand(call: "W1AW", grid: "FN31"), "CQ DE W1AW FN31")
        XCTAssertEqual(macro.missing(call: "", grid: "FN31"), "Needs My call")
        XCTAssertEqual(macro.missing(call: "W1AW", grid: ""), "Needs grid square")
        XCTAssertNil(macro.missing(call: "W1AW", grid: "FN31"))
        for bad in ["<TX> CQ", "<TX><TX>", "<TXX>", "A < B", "CQ#"] {
            XCTAssertNotNil(Macro(label: "A", message: bad).problem, bad)
        }
        for good in ["", "<TX>", "cq <mycall><tx>", "CQ <GRID> "] {
            XCTAssertNil(Macro(label: "A", message: good).problem, good)
        }
        XCTAssertEqual(Macro.starters.count, 10)
        XCTAssertTrue(Macro.starters.allSatisfy { $0.problem == nil && $0.label.count <= Macro.maxLabel })
        XCTAssertEqual(Macro.join("K1ABC", "DE"), "K1ABC DE")
        XCTAssertEqual(Macro.join("K1ABC ", "DE"), "K1ABC DE")
        XCTAssertEqual(Macro.join("", "DE"), "DE")
        XCTAssertEqual(Macro.join("K1ABC", ""), "K1ABC")
    }

    func testSettingsAreCheckedAndSaved() {
        let suite = "MoriartyTests-\(UUID().uuidString)"
        let defaults = UserDefaults(suiteName: suite)!
        defer { defaults.removePersistentDomain(forName: suite) }
        let settings = AppSettings(defaults: defaults)
        XCTAssertTrue(settings.updateCall("ve3/w1aw/p"))
        XCTAssertFalse(settings.updateCall("W1AW/"))
        XCTAssertTrue(settings.updateGrid("fn31pr"))
        XCTAssertFalse(settings.updateGrid("SN31"))
        XCTAssertFalse(settings.updateGrid("FN31P"))
        settings.twoStopBits = true
        settings.port = "/dev/cu.usbmodem1"
        XCTAssertEqual(settings.appearance, .system)
        settings.appearance = .dark
        settings.updateMacro(9, Macro(label: "HI", message: "HI OM"))

        let again = AppSettings(defaults: defaults)
        XCTAssertEqual(again.myCall, "VE3/W1AW/P")
        XCTAssertEqual(again.grid, "FN31PR")
        XCTAssertTrue(again.twoStopBits)
        XCTAssertEqual(again.port, "/dev/cu.usbmodem1")
        XCTAssertEqual(again.appearance, .dark)
        XCTAssertEqual(again.macros[9], Macro(label: "HI", message: "HI OM"))
        XCTAssertEqual(again.macros[0], Macro.starters[0])
    }

    func testTapGuard() {
        let taps = TapGuard()
        XCTAssertEqual(taps.tap(now: 1), .send)
        taps.update(isSending: true, now: 1.01)
        XCTAssertEqual(taps.tap(now: 1.2), .ignore)
        XCTAssertEqual(taps.tap(now: 1.4), .stop)
        taps.update(isSending: false, now: 1.5)
        XCTAssertEqual(taps.tap(now: 1.9), .ignore)
        XCTAssertEqual(taps.tap(now: 2.1), .send)
        XCTAssertTrue(taps.macro(0, now: 1))
        XCTAssertFalse(taps.macro(0, now: 1.3))
        XCTAssertTrue(taps.macro(1, now: 1.35))
    }
}

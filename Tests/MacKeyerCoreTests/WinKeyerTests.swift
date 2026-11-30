import XCTest
@testable import MacKeyerCore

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
        await wait("configuration") { fake.received.count == 7 }
        fake.clear()
        return (fake, keyer)
    }

    // MARK: - Connecting

    func testConfiguresWithSerialEchoOnly() async {
        let fake = makeFake(), keyer = makeKeyer()
        await start(keyer, fake)
        fake.clear()
        fake.send([23])
        await wait("configuration") { fake.received.count == 7 }
        // Pin config value 0x07 is the current Radio 1 mapping, unconfirmed on hardware.
        XCTAssertEqual(fake.received, [0x0E, 0x04, 0x02, 25, 0x09, 0x07, 0x15])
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
        await wait("clear, then text") { fake.received == [0x0A, 0x5A] }
    }

    func testTypographicCharactersBecomePlain() async {
        let (fake, keyer) = await connected()
        keyer.send("\u{2018}\u{2019}\u{201C}\u{201D}\u{2013}\u{2014}")
        await wait("plain text") { fake.received == Array("''\"\"--".utf8) }
        XCTAssertEqual(keyer.droppedText, "")
        keyer.abort()
        await wait("clear buffer") { fake.received.last == 0x0A }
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

    func testRadioChangeWhileTuningKeysUpFirst() async {
        let (fake, keyer) = await connected()
        keyer.tune(true)
        keyer.radio = 2
        await wait("ordered bytes") { fake.received == [0x0B, 1, 0x0A, 0x0B, 0, 0x09, 0x0B] }
        XCTAssertFalse(keyer.isTuning)
    }

    func testRadioChangeWhileSendingClearsFirst() async {
        let (fake, keyer) = await connected()
        keyer.send("ABCDEFGHIJKL")
        keyer.radio = 2
        await wait("ordered bytes") { fake.received.suffix(3) == [0x0A, 0x09, 0x0B] }
        XCTAssertEqual(keyer.queuedCount, 0)
    }

    // MARK: - Tune

    func testOldTuneTimerLeavesNewTuneAlone() async {
        let (fake, keyer) = await connected()
        keyer.tune(true)
        await nap(4)
        keyer.tune(false)
        keyer.tune(true)
        await nap(7)  // past the first timer, before the second
        XCTAssertTrue(keyer.isTuning)
        await wait("automatic key-up", timeout: 5) { !keyer.isTuning }
        await wait("key-up byte") { fake.received == [0x0B, 1, 0x0B, 0, 0x0B, 1, 0x0B, 0] }
    }

    // MARK: - Failures

    func testFailedKeyUpWarns() async {
        let (fake, keyer) = await connected()
        keyer.tune(true)
        fake.stallWithFullBuffer()
        let start = ContinuousClock.now
        keyer.tune(false)
        XCTAssertLessThan(ContinuousClock.now - start, .seconds(1))
        XCTAssertFalse(keyer.isConnected)
        XCTAssertTrue(keyer.errorMessage?.contains("KEYED") == true)
    }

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
        keyer.tune(true)
        XCTAssertTrue(keyer.isConnected && keyer.isTuning)
    }

    func testDisconnectIsBoundedWhenStalledAndWarnsIfTuning() async {
        let (fake, keyer) = await connected()
        keyer.tune(true)
        await wait("key down") { fake.received == [0x0B, 1] }
        fake.stall()
        // If close() ever blocks again, free it so the suite fails instead of hanging.
        DispatchQueue.global().asyncAfter(deadline: .now() + 3) { fake.unstall() }
        let start = ContinuousClock.now
        keyer.disconnect()
        XCTAssertLessThan(ContinuousClock.now - start, .seconds(2))
        XCTAssertTrue(keyer.errorMessage?.contains("KEYED") == true)
    }

    func testCleanDisconnectDeliversKeyUpAndHostClose() async {
        let (fake, keyer) = await connected()
        keyer.tune(true)
        keyer.disconnect()
        await wait("last bytes") { fake.received == [0x0B, 1, 0x0B, 0, 0x00, 0x03] }
        XCTAssertNil(keyer.errorMessage)
    }
}

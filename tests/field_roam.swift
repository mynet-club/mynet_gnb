import XCTest
import Network

private var active: FieldRoam?
final class FieldRoam: XCTestCase {
    private let monitor = NWPathMonitor()
    private var restore = false

    private func path(_ wifi: Bool) -> Bool {
        for _ in 0..<60 {
            let p = monitor.currentPath
            if p.status == .satisfied && p.usesInterfaceType(wifi ? .wifi : .cellular) {
                print("FIELD_PATH", wifi ? "wifi" : "cell", Date().timeIntervalSince1970)
                return true
            }
            Thread.sleep(forTimeInterval: 0.25)
        }
        return false
    }

    private func toggle(_ on: Bool) throws {
        let settings = XCUIApplication(bundleIdentifier: "com.apple.Preferences")
        settings.activate()
        let names = ["Wi-Fi", "Wi‑Fi", "无线局域网", "無線區域網路", "WLAN"]
        let match = NSPredicate(format: "label IN %@", names)
        let button = settings.switches.matching(match).firstMatch
        if !button.waitForExistence(timeout: 1) {
            let row = settings.staticTexts.matching(match).firstMatch
            guard row.waitForExistence(timeout: 4) else { throw Failure.ui }
            row.tap()
        }
        guard button.waitForExistence(timeout: 5),
              let old = button.value as? String, ["0","1"].contains(old) else { throw Failure.ui }
        let wanted = on ? "1" : "0"
        if old != wanted {
            if !on { restore = true }
            let width = button.frame.width
            button.coordinate(withNormalizedOffset: CGVector(dx: width > 110 ? 1-36/width : 0.5,dy: 0.5)).tap()
            for _ in 0..<10 {
                sleep(1)
                if button.value as? String == wanted { break }
            }
        }
        guard button.value as? String == wanted else { throw Failure.ui }
        if on { restore = false }
    }
    enum Failure: Error { case ui, path }

    private func change(_ step: Int32) -> Int32 {
        do {
            let wifi = step == 2
            try toggle(wifi)
            guard path(wifi) else { throw Failure.path }
            return 0
        } catch {
            print("FIELD_FAILURE",error)
            return -1
        }
    }

    func testSwitch() throws {
        continueAfterFailure = true
        monitor.start(queue: DispatchQueue(label:"field.path"))
        active = self
        defer {
            if restore { try? toggle(true) }
            XCTAssertTrue(path(true))
            monitor.cancel()
            active = nil
        }
        guard path(true) else { throw Failure.path }
        let dir = FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString)
        try FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
        defer { try? FileManager.default.removeItem(at: dir) }
        XCTAssertEqual(runRebind(dir.path, { step in active?.change(step) ?? -1 }), 0)
    }
}

import XCTest
import Network
import Foundation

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
    enum Failure: Error { case ui, path, http }

    private func checkHealth(_ wifi: Bool) throws {
        let semaphore = DispatchSemaphore(value: 0)
        var status = 0
        var finishedPathMatches = false
        var elapsed = 0.0
        let start = ProcessInfo.processInfo.systemUptime
        var request = URLRequest(url: URL(string: "https://api.mynet.club/up")!,
                                 cachePolicy: .reloadIgnoringLocalCacheData,
                                 timeoutInterval: 8)
        request.httpMethod = "GET"
        URLSession.shared.dataTask(with: request) { _, response, _ in
            status = (response as? HTTPURLResponse)?.statusCode ?? 0
            finishedPathMatches = self.monitor.currentPath.status == .satisfied &&
                self.monitor.currentPath.usesInterfaceType(wifi ? .wifi : .cellular)
            elapsed = ProcessInfo.processInfo.systemUptime - start
            semaphore.signal()
        }.resume()
        guard semaphore.wait(timeout: .now() + 10) == .success else {
            print("FIELD_HTTP_UP", wifi ? "wifi" : "cell", "timeout")
            throw Failure.http
        }
        print("FIELD_HTTP_UP", wifi ? "wifi" : "cell", status, finishedPathMatches,
              String(format: "%.3f", elapsed))
        guard status == 200 && finishedPathMatches else { throw Failure.http }
    }

    private func probeDefaultHealth() {
        let semaphore = DispatchSemaphore(value: 0)
        var status = 0
        var errorCode = 0
        let start = ProcessInfo.processInfo.systemUptime
        let request = URLRequest(url: URL(string: "https://api.mynet.club/up")!,
                                 cachePolicy: .reloadIgnoringLocalCacheData,
                                 timeoutInterval: 8)
        URLSession.shared.dataTask(with: request) { _, response, error in
            status = (response as? HTTPURLResponse)?.statusCode ?? 0
            errorCode = (error as NSError?)?.code ?? 0
            semaphore.signal()
        }.resume()
        guard semaphore.wait(timeout: .now() + 10) == .success else {
            print("FIELD_DEFAULT_HTTP_UP", "timeout")
            return
        }
        print("FIELD_DEFAULT_HTTP_UP", status, errorCode,
              String(format: "%.3f", ProcessInfo.processInfo.systemUptime - start))
    }

    func testPathState() throws {
        monitor.start(queue: DispatchQueue(label: "field.path.readonly"))
        defer { monitor.cancel() }
        for _ in 0..<40 {
            if monitor.currentPath.status == .satisfied { break }
            Thread.sleep(forTimeInterval: 0.25)
        }
        let path = monitor.currentPath
        let settings = XCUIApplication(bundleIdentifier: "com.apple.Preferences")
        settings.activate()
        let names = ["Wi-Fi", "Wi‑Fi", "无线局域网", "無線區域網路", "WLAN"]
        let match = NSPredicate(format: "label IN %@", names)
        var button = settings.switches.matching(match).firstMatch
        if !button.waitForExistence(timeout: 2) {
            let row = settings.staticTexts.matching(match).firstMatch
            guard row.waitForExistence(timeout: 5) else { throw Failure.ui }
            row.tap()
            button = settings.switches.matching(match).firstMatch
        }
        guard button.waitForExistence(timeout: 5),
              let wifiSwitch = button.value as? String,
              ["0", "1"].contains(wifiSwitch) else { throw Failure.ui }
        print("FIELD_WIFI_SWITCH", wifiSwitch)
        print("FIELD_PATH_STATE", "satisfied=\(path.status == .satisfied)",
              "unsatisfiedReason=\(String(describing: path.unsatisfiedReason))",
              "wifi=\(path.usesInterfaceType(.wifi))",
              "cellular=\(path.usesInterfaceType(.cellular))",
              "wired=\(path.usesInterfaceType(.wiredEthernet))",
              "loopback=\(path.usesInterfaceType(.loopback))",
              "other=\(path.usesInterfaceType(.other))")
        probeDefaultHealth()
    }

    private func change(_ step: Int32) -> Int32 {
        do {
            let wifi = step == 2
            try toggle(wifi)
            guard path(wifi) else { throw Failure.path }
            try checkHealth(wifi)
            return 0
        } catch {
            print("FIELD_FAILURE",error)
            return -1
        }
    }

    private func hostPath(_ app: XCUIApplication, _ wifi: Bool, timeout: TimeInterval = 25) -> Bool {
        let label = app.staticTexts["field.path"]
        let deadline = Date().addingTimeInterval(timeout)
        while Date() < deadline {
            let value = label.exists ? label.label : ""
            let kind = wifi ? "wifi=true,cellular=false" : "wifi=false,cellular=true"
            if value.contains("path.satisfied=true") && value.contains(kind) {
                print("FIELD_HOST_PATH_CONFIRMED", wifi ? "wifi" : "cellular", value)
                return true
            }
            RunLoop.current.run(until: Date().addingTimeInterval(0.25))
        }
        print("FIELD_HOST_PATH_TIMEOUT", wifi ? "wifi" : "cellular", label.exists ? label.label : "missing")
        return false
    }

    private func hostHealth(_ app: XCUIApplication, _ wifi: Bool, timeout: TimeInterval = 15) -> Bool {
        let pathLabel = app.staticTexts["field.path"]
        let label = app.staticTexts["field.http"]
        let expectedPath = wifi ? "wifi=true,cellular=false" : "wifi=false,cellular=true"
        let deadline = Date().addingTimeInterval(timeout)
        while Date() < deadline {
            let pathValue = pathLabel.exists ? pathLabel.label : ""
            let value = label.exists ? label.label : ""
            let generation = pathValue.split(separator: " ").first(where: { $0.hasPrefix("generation=") })?.dropFirst("generation=".count)
            if pathValue.contains("path.satisfied=true") && pathValue.contains(expectedPath),
               let generation, value.contains("http.status=200 generation=\(generation)"),
               value.contains(expectedPath) {
                print("FIELD_HOST_HTTP_CONFIRMED", wifi ? "wifi" : "cellular", value)
                return true
            }
            RunLoop.current.run(until: Date().addingTimeInterval(0.25))
        }
        print("FIELD_HOST_HTTP_TIMEOUT", wifi ? "wifi" : "cellular",
              pathLabel.exists ? pathLabel.label : "missing-path",
              label.exists ? label.label : "missing-http")
        return false
    }

    func testHostSwitch() throws {
        let host = XCUIApplication(bundleIdentifier: "club.mynet.fieldtest1701")
        host.activate()
        let start = host.buttons["field.roam"]
        guard start.waitForExistence(timeout: 8) else { throw Failure.ui }
        guard hostPath(host, true) else { throw Failure.path }
        guard hostHealth(host, true) else { throw Failure.http }
        start.tap()
        Thread.sleep(forTimeInterval: 2)
        if !hostPath(host, true) { throw Failure.path }
        if !hostHealth(host, true) { throw Failure.http }
        do {
            try toggle(false)
            restore = true
            host.activate()
            guard hostPath(host, false, timeout: 30) else { throw Failure.path }
            guard hostHealth(host, false, timeout: 20) else { throw Failure.http }
            try toggle(true)
            restore = false
            host.activate()
            guard hostPath(host, true, timeout: 30) else { throw Failure.path }
            guard hostHealth(host, true, timeout: 20) else { throw Failure.http }
            let result = host.staticTexts["field.rebind"]
            let deadline = Date().addingTimeInterval(15)
            while Date() < deadline && !result.label.contains("rebind.roam.rc=") {
                RunLoop.current.run(until: Date().addingTimeInterval(0.25))
            }
            print("FIELD_HOST_REBIND_RESULT", result.exists ? result.label : "missing")
            XCTAssertTrue(result.label.contains("rebind.roam.rc=0"))
        } catch {
            if restore { try? toggle(true); restore = false }
            throw error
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

import Foundation
import Network
import SwiftUI

@_silgen_name("runRebind") private func runRebind(_ dir: UnsafePointer<CChar>, _ change: UnsafeRawPointer?) -> Int32
@_silgen_name("runRebindRoam") private func runRebindRoam(_ dir: UnsafePointer<CChar>) -> Int32
@_silgen_name("fieldRoamPathUpdate") private func fieldRoamPathUpdate(_ wifi: Int32, _ cellular: Int32)

final class FieldRoamState: ObservableObject {
    @Published var pathText = "path=starting"
    @Published var httpText = "http=waiting"
    @Published var rebindText = "rebind=waiting"
    @Published private var pathGeneration = 0
    @Published private var pathKey = ""
    private let monitor = NWPathMonitor()
    private let monitorQueue = DispatchQueue(label: "field.roam.monitor")
    private let workQueue = DispatchQueue(label: "field.roam.work")
    private let healthQueue = DispatchQueue(label: "field.roam.health", attributes: .concurrent)
    private var started = false
    private var lastSatisfiedPath = ""
    private var nextGeneration = 0
    private var roamStarted = false

    func start() {
        guard !started else { return }
        started = true
        monitor.pathUpdateHandler = { [weak self] path in
            guard let self else { return }
            let key = "wifi=\(path.usesInterfaceType(.wifi)),cellular=\(path.usesInterfaceType(.cellular)),other=\(path.usesInterfaceType(.other))"
            let state = "path.satisfied=\(path.status == .satisfied) unsatisfied=\(String(describing: path.unsatisfiedReason)) \(key)"
            guard path.status == .satisfied else {
                DispatchQueue.main.async {
                    self.pathText = state
                    self.httpText = "http=waiting path=unsatisfied"
                }
                print("FIELD_HOST_PATH", state)
                return
            }
            fieldRoamPathUpdate(path.usesInterfaceType(.wifi) ? 1 : 0, path.usesInterfaceType(.cellular) ? 1 : 0)
            print("FIELD_HOST_PATH", state)
            guard key != self.lastSatisfiedPath else {
                let generation = self.nextGeneration
                DispatchQueue.main.async { self.pathText = "\(state) generation=\(generation)" }
                return
            }
            self.lastSatisfiedPath = key
            self.nextGeneration += 1
            let generation = self.nextGeneration
            DispatchQueue.main.async {
                self.pathGeneration = generation
                self.pathKey = key
                self.pathText = "\(state) generation=\(generation)"
                self.httpText = "http=waiting generation=\(generation) \(key)"
            }
            self.healthQueue.async { self.checkHealth(generation: generation, pathKey: key) }
        }
        monitor.start(queue: monitorQueue)
    }

    func becameActive() {
        let path = monitor.currentPath
        guard path.status == .satisfied else { return }
        let key = "wifi=\(path.usesInterfaceType(.wifi)),cellular=\(path.usesInterfaceType(.cellular)),other=\(path.usesInterfaceType(.other))"
        DispatchQueue.main.async { [weak self] in
            guard let self else { return }
            let generation = self.pathGeneration
            self.healthQueue.async { self.checkHealth(generation: generation, pathKey: key) }
        }
    }

    func probe() {
        workQueue.async { [weak self] in
            guard let self else { return }
            let dir = FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString)
            do { try FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true) }
            catch { DispatchQueue.main.async { self.rebindText = "rebind=directory-error" }; return }
            let rc = dir.path.withCString { runRebind($0, nil) }
            try? FileManager.default.removeItem(at: dir)
            DispatchQueue.main.async { self.rebindText = "rebind.rc=\(rc)" }
            print("FIELD_HOST_REBIND", rc)
            self.becameActive()
        }
    }

    func startRoamCheck() {
        guard !roamStarted else { return }
        roamStarted = true
        workQueue.async { [weak self] in
            guard let self else { return }
            let dir = FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString)
            do { try FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true) }
            catch { DispatchQueue.main.async { self.rebindText = "rebind=directory-error" }; return }
            let rc = dir.path.withCString { runRebindRoam($0) }
            try? FileManager.default.removeItem(at: dir)
            DispatchQueue.main.async { self.rebindText = "rebind.roam.rc=\(rc)" }
            print("FIELD_HOST_REBIND_ROAM", rc)
            self.becameActive()
        }
    }

    private func checkHealth(generation: Int, pathKey: String) {
        let start = ProcessInfo.processInfo.systemUptime
        var request = URLRequest(url: URL(string: "https://api.mynet.club/up")!,
                                 cachePolicy: .reloadIgnoringLocalCacheData,
                                 timeoutInterval: 8)
        request.httpMethod = "GET"
        URLSession.shared.dataTask(with: request) { [weak self] _, response, error in
            let status = (response as? HTTPURLResponse)?.statusCode ?? 0
            let errorCode = (error as NSError?)?.code ?? 0
            let duration = ProcessInfo.processInfo.systemUptime - start
            print("FIELD_HOST_HTTP_UP", "generation=\(generation)", pathKey, "status=\(status)", "error=\(errorCode)", String(format: "%.3f", duration))
            DispatchQueue.main.async {
                guard let self, self.pathGeneration == generation, self.pathKey == pathKey else { return }
                self.httpText = "http.status=\(status) generation=\(generation) \(pathKey) error=\(errorCode) seconds=\(String(format: "%.3f", duration))"
            }
        }.resume()
    }
}

struct FieldRoamView: View {
    @ObservedObject var state: FieldRoamState
    var body: some View {
        VStack(alignment: .leading, spacing: 18) {
            Text("Temporary MyNet field check").font(.title2)
            Text(state.pathText).accessibilityIdentifier("field.path")
            Text(state.httpText).accessibilityIdentifier("field.http")
            Text(state.rebindText).accessibilityIdentifier("field.rebind")
            Button("Probe /up and rebind") { state.probe() }
                .accessibilityIdentifier("field.probe")
            Button("Start continuous Wi-Fi → cellular → Wi-Fi check") { state.startRoamCheck() }
                .accessibilityIdentifier("field.roam")
        }
        .padding(24)
    }
}

@main struct FieldRoamHostApp: App {
    @StateObject private var state = FieldRoamState()
    @Environment(\.scenePhase) private var scenePhase
    var body: some Scene {
        WindowGroup {
            FieldRoamView(state: state)
                .onAppear { state.start() }
                .onChange(of: scenePhase) { phase in
                    if phase == .active { state.becameActive() }
                }
        }
    }
}

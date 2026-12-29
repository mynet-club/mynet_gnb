import XCTest
import Network

private final class Trial {
    private let queue = DispatchQueue(label:"lab.http")
    private let done = DispatchSemaphore(value:0)
    private var result = false
    private var finished = false
    private var response = Data()

    func run(_ type: NWInterface.InterfaceType) -> Int32 {
        let params = NWParameters.tls
        params.requiredInterfaceType = type
        let conn = NWConnection(host:"api.mynet.club", port:443, using:params)
        let start = ProcessInfo.processInfo.systemUptime
        func finish(_ ok: Bool) {
            if finished { return }
            finished = true
            result = ok
            conn.cancel()
            done.signal()
        }
        func receive() {
            conn.receive(minimumIncompleteLength:1,maximumLength:1024) { data,_,end,error in
                if let data { self.response.append(data) }
                let line = String(decoding:self.response,as:UTF8.self)
                if line.contains("\r\n") {
                    let status = line.split(separator:" ").dropFirst().first.flatMap{ Int($0) } ?? 0
                    let actual = conn.currentPath?.usesInterfaceType(type) == true
                    print("FIELD_HTTP", type, status, actual, ProcessInfo.processInfo.systemUptime-start)
                    finish(actual && (200..<300).contains(status))
                } else if end || error != nil || self.response.count>4096 { finish(false) }
                else { receive() }
            }
        }
        conn.stateUpdateHandler = { state in
            switch state {
            case .ready:
                let request = Data("GET /up HTTP/1.1\r\nHost: api.mynet.club\r\nConnection: close\r\n\r\n".utf8)
                conn.send(content:request,completion:.contentProcessed { error in
                    if error != nil { finish(false) } else { receive() }
                })
            case .failed(let err), .waiting(let err):
                print("FIELD_NET", type, err)
                if case .failed = state { finish(false) }
            default: break
            }
        }
        conn.start(queue:queue)
        if done.wait(timeout:.now()+15) == .timedOut {
            print("FIELD_TIMEOUT",type)
            conn.cancel()
            return -1
        }
        return result ? 0 : -1
    }
}

func checkInterfaces(_ path: String) {
    XCTAssertEqual(Trial().run(.wifi),0)
    XCTAssertEqual(runRebind(path, { step in Trial().run(step == 1 ? .cellular : .wifi) }),0)
}

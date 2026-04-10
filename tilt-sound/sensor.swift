import CoreMotion
import Foundation

let manager = CMMotionManager()

guard manager.isAccelerometerAvailable else {
    FileHandle.standardError.write("Accelerometer not available\n".data(using: .utf8)!)
    exit(1)
}

manager.accelerometerUpdateInterval = 1.0 / 20.0  // 20Hz

manager.startAccelerometerUpdates(to: OperationQueue()) { data, error in
    guard let d = data else { return }
    let line = String(format: "%.4f,%.4f,%.4f\n",
                      d.acceleration.x, d.acceleration.y, d.acceleration.z)
    FileHandle.standardOutput.write(line.data(using: .utf8)!)
}

// Keep running
RunLoop.main.run()

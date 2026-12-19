// Only list audio devices already paired in macOS. The server never gets a MAC.
import Foundation
import IOBluetooth
import CryptoKit

let peers = (IOBluetoothDevice.pairedDevices() as? [IOBluetoothDevice] ?? [])
    .filter { $0.isPaired() && $0.deviceClassMajor == 4 }
func tag(_ d: IOBluetoothDevice) -> String {
    let address = (d.addressString ?? "").lowercased()
    return SHA256.hash(data: Data(address.utf8)).prefix(5).map { String(format: "%02x", $0) }.joined()
}
if CommandLine.arguments.count == 2 {
    let id = CommandLine.arguments[1]
    guard let device = peers.first(where: { tag($0) == id }) else { exit(2) }
    exit(device.isConnected() || device.openConnection() == kIOReturnSuccess ? 0 : 3)
} else {
    let rows: [[String: Any]] = peers.map {
        ["id": tag($0), "name": $0.name ?? "Bluetooth", "connected": $0.isConnected()]
    }
    print(String(data: try JSONSerialization.data(withJSONObject: rows), encoding: .utf8)!)
}

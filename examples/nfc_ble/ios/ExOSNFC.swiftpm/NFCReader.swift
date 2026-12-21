import CoreBluetooth
import Foundation

/// A tag as the firmware reports it (see examples/nfc_ble/nfc_ble.h).
struct NFCTag: Equatable {
    let sak: UInt8
    let atqa: UInt16
    let id: [UInt8]
    /// An iPhone / Apple Watch that accepted the selection of its Wallet
    /// passes application (only a reader built with NFC_READER_VAS says so).
    var wallet = false

    var idText: String {
        id.map { String(format: "%02X", $0) }.joined(separator: ":")
    }

    var typeText: String {
        if wallet { return "iPhone / Apple Watch (Wallet)" }
        switch sak {
        case 0x00: return "MIFARE Ultralight / NTAG"
        case 0x08: return "MIFARE Classic 1K"
        case 0x09: return "MIFARE Mini"
        case 0x18: return "MIFARE Classic 4K"
        default:
            return (sak & 0x20) != 0 ? "ISO 14443-4 (DESFire, bank card, phone…)" : "Unknown type"
        }
    }

    /// Value of the "tag" characteristic: state, SAK, ATQA (2), id length, id,
    /// flags (bit 0: Wallet; older firmware does not send them).
    /// Returns nil for "no tag" and for anything malformed.
    static func decode(_ data: Data) -> NFCTag? {
        let bytes = [UInt8](data)
        guard bytes.count >= 5, bytes[0] == 1 else { return nil }
        let length = Int(bytes[4])
        guard length > 0, bytes.count >= 5 + length else { return nil }
        return NFCTag(sak: bytes[1],
                      atqa: UInt16(bytes[2]) << 8 | UInt16(bytes[3]),
                      id: Array(bytes[5..<(5 + length)]),
                      wallet: bytes.count > 5 + length && (bytes[5 + length] & 1) != 0)
    }
}

struct TagReading: Identifiable {
    let id = UUID()
    let tag: NFCTag
    let date: Date
}

/// Finds the reader, connects to it and follows its "tag" characteristic.
final class NFCReader: NSObject, ObservableObject {
    static let serviceUUID = CBUUID(string: "7A3E0001-5C1B-4F0A-9D2E-6B8C4E1F2A90")
    static let tagUUID = CBUUID(string: "7A3E0002-5C1B-4F0A-9D2E-6B8C4E1F2A90")

    enum State: Equatable {
        case bluetoothOff
        case unauthorized
        case unsupported
        case scanning
        case connecting(String)
        case connected(String)

        var text: String {
            switch self {
            case .bluetoothOff: return "Bluetooth is off"
            case .unauthorized: return "Bluetooth is not allowed for this app (Settings › Privacy › Bluetooth)"
            case .unsupported: return "This device has no Bluetooth LE"
            case .scanning: return "Looking for the reader…"
            case .connecting(let name): return "Connecting to \(name)…"
            case .connected(let name): return "Connected to \(name)"
            }
        }

        var isConnected: Bool {
            if case .connected = self { return true }
            return false
        }
    }

    @Published private(set) var state: State = .scanning
    @Published private(set) var currentTag: NFCTag?
    @Published private(set) var history: [TagReading] = []

    private var central: CBCentralManager!
    private var peripheral: CBPeripheral?

    override init() {
        super.init()
        central = CBCentralManager(delegate: self, queue: .main)
    }

    func clearHistory() {
        history.removeAll()
    }

    private func scan() {
        guard central.state == .poweredOn else { return }
        peripheral = nil
        currentTag = nil
        state = .scanning
        central.scanForPeripherals(withServices: [Self.serviceUUID])
    }

    private func name(of peripheral: CBPeripheral) -> String {
        peripheral.name ?? "the reader"
    }
}

extension NFCReader: CBCentralManagerDelegate {
    func centralManagerDidUpdateState(_ central: CBCentralManager) {
        switch central.state {
        case .poweredOn: scan()
        case .unauthorized: state = .unauthorized
        case .unsupported: state = .unsupported
        default:
            peripheral = nil
            currentTag = nil
            state = .bluetoothOff
        }
    }

    func centralManager(_ central: CBCentralManager, didDiscover peripheral: CBPeripheral,
                        advertisementData: [String: Any], rssi RSSI: NSNumber) {
        // the first reader found
        guard self.peripheral == nil else { return }
        self.peripheral = peripheral
        peripheral.delegate = self
        central.stopScan()
        state = .connecting(name(of: peripheral))
        central.connect(peripheral)
    }

    func centralManager(_ central: CBCentralManager, didConnect peripheral: CBPeripheral) {
        peripheral.discoverServices([Self.serviceUUID])
    }

    func centralManager(_ central: CBCentralManager, didFailToConnect peripheral: CBPeripheral, error: Error?) {
        scan()
    }

    func centralManager(_ central: CBCentralManager, didDisconnectPeripheral peripheral: CBPeripheral, error: Error?) {
        scan()
    }
}

extension NFCReader: CBPeripheralDelegate {
    func peripheral(_ peripheral: CBPeripheral, didDiscoverServices error: Error?) {
        guard let service = peripheral.services?.first(where: { $0.uuid == Self.serviceUUID }) else {
            central.cancelPeripheralConnection(peripheral)
            return
        }
        peripheral.discoverCharacteristics([Self.tagUUID], for: service)
    }

    func peripheral(_ peripheral: CBPeripheral, didDiscoverCharacteristicsFor service: CBService, error: Error?) {
        guard let tag = service.characteristics?.first(where: { $0.uuid == Self.tagUUID }) else {
            central.cancelPeripheralConnection(peripheral)
            return
        }
        state = .connected(name(of: peripheral))
        // the tag that may already be on the reader, then every change
        peripheral.readValue(for: tag)
        peripheral.setNotifyValue(true, for: tag)
    }

    func peripheral(_ peripheral: CBPeripheral, didUpdateValueFor characteristic: CBCharacteristic, error: Error?) {
        guard characteristic.uuid == Self.tagUUID, let data = characteristic.value else { return }
        let tag = NFCTag.decode(data)
        if let tag, tag != currentTag {
            history.insert(TagReading(tag: tag, date: Date()), at: 0)
        }
        currentTag = tag
    }
}

import SwiftUI

struct ContentView: View {
    @StateObject private var reader = NFCReader()

    var body: some View {
        NavigationStack {
            List {
                Section {
                    Label(reader.state.text,
                          systemImage: reader.state.isConnected ? "antenna.radiowaves.left.and.right" : "magnifyingglass")
                        .foregroundStyle(reader.state.isConnected ? .primary : .secondary)
                }

                Section("On the reader") {
                    if let tag = reader.currentTag {
                        TagRow(tag: tag, date: nil)
                    } else {
                        Text(reader.state.isConnected ? "No tag. Hold a card or a tag over the antenna." : "—")
                            .foregroundStyle(.secondary)
                    }
                }

                Section("History") {
                    if reader.history.isEmpty {
                        Text("Nothing read yet").foregroundStyle(.secondary)
                    }
                    ForEach(reader.history) { reading in
                        TagRow(tag: reading.tag, date: reading.date)
                    }
                }
            }
            .navigationTitle("ExOS NFC")
            .toolbar {
                Button("Clear") { reader.clearHistory() }
                    .disabled(reader.history.isEmpty)
            }
        }
    }
}

private struct TagRow: View {
    let tag: NFCTag
    let date: Date?

    var body: some View {
        VStack(alignment: .leading, spacing: 4) {
            Text(tag.idText)
                .font(.system(.title3, design: .monospaced))
                .textSelection(.enabled)
            HStack {
                Text(tag.typeText)
                Spacer()
                if let date {
                    Text(date, style: .time)
                }
            }
            .font(.subheadline)
            .foregroundStyle(.secondary)
        }
        .padding(.vertical, 2)
    }
}

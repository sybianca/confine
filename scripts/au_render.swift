// SPDX-License-Identifier: AGPL-3.0-only
// CONF-40: a minimal offline host for installed Audio Units (macOS system frameworks only).
//
//   au_render list TYPE SUBTYPE MANUFACTURER [preset.aupreset] [name=value...]
//   au_render render TYPE SUBTYPE MANUFACTURER in.wav out.wav [name=value...]
//   au_render preset TYPE SUBTYPE MANUFACTURER out.aupreset name=value...
//
// Parameters are addressed by their published names: name=value in the unit's own range, or
// name:=text in the unit's own words ("Size:=600 ms"), if the unit can read them.

import AVFoundation

func fail(_ message: String) -> Never {
    FileHandle.standardError.write((message + "\n").data(using: .utf8)!)
    exit(1)
}

func code(_ text: String) -> OSType {
    text.utf8.reduce(0) { ($0 << 8) | OSType($1) }
}

var arguments = Array(CommandLine.arguments.dropFirst())
if arguments.count < 4 { fail("usage: au_render list|render|preset TYPE SUBTYPE MANUFACTURER ...") }
let command = arguments.removeFirst()
let description = AudioComponentDescription(
    componentType: code(arguments.removeFirst()), componentSubType: code(arguments.removeFirst()),
    componentManufacturer: code(arguments.removeFirst()), componentFlags: 0, componentFlagsMask: 0)

var loaded: AVAudioUnit?
var loadError: Error?
AVAudioUnit.instantiate(with: description, options: []) { unit, error in
    loaded = unit
    loadError = error
}
let deadline = Date().addingTimeInterval(60)
while loaded == nil && loadError == nil && Date() < deadline {
    RunLoop.current.run(until: Date().addingTimeInterval(0.01))
}
guard let unit = loaded else { fail("cannot load the unit: \(loadError?.localizedDescription ?? "timeout")") }
let parameters = unit.auAudioUnit.parameterTree?.allParameters ?? []

var files: [String] = []
var settings: [(AUParameter, AUValue)] = []
for argument in arguments {
    let parts = argument.split(separator: "=", maxSplits: 1).map(String.init)
    if parts.count == 2 {
        let asText = parts[0].hasSuffix(":")
        let name = asText ? String(parts[0].dropLast()) : parts[0]
        guard let parameter = parameters.first(where: { $0.displayName == name }),
              let value = asText ? parameter.value(from: parts[1]) : AUValue(parts[1])
        else { fail("unknown parameter or value: \(argument)") }
        settings.append((parameter, value))
    } else {
        files.append(argument)
    }
}

func apply() {
    for (parameter, value) in settings { parameter.setValue(value, originator: nil) }
    RunLoop.current.run(until: Date().addingTimeInterval(0.1))
}

switch command {
case "list": // an .aupreset given here is loaded first, to check what it holds
    if let file = files.first {
        guard let data = FileManager.default.contents(atPath: file),
              let state = try? PropertyListSerialization.propertyList(from: data, format: nil) as? [String: Any]
        else { fail("cannot read \(file)") }
        unit.auAudioUnit.fullStateForDocument = state
    }
    apply()
    for p in parameters {
        var value = p.value
        print("\(p.displayName)\t\(p.minValue)\t\(p.maxValue)\t\(p.value)\t\(p.string(fromValue: &value))")
    }
case "preset":
    apply()
    guard files.count == 1, var state = unit.auAudioUnit.fullStateForDocument else { fail("no state to save") }
    let url = URL(fileURLWithPath: files[0])
    if FileManager.default.fileExists(atPath: url.path) { fail("\(url.path) exists: not overwritten") }
    state["name"] = url.deletingPathExtension().lastPathComponent
    do {
        try FileManager.default.createDirectory(at: url.deletingLastPathComponent(), withIntermediateDirectories: true)
        try PropertyListSerialization.data(fromPropertyList: state, format: .xml, options: 0).write(to: url)
    } catch { fail("cannot write the preset: \(error)") }
case "render":
    guard files.count == 2 else { fail("render needs an input and an output file") }
    do {
        let input = try AVAudioFile(forReading: URL(fileURLWithPath: files[0]))
        let format = input.processingFormat
        let engine = AVAudioEngine()
        let player = AVAudioPlayerNode()
        engine.attach(player)
        engine.attach(unit)
        engine.connect(player, to: unit, format: format)
        engine.connect(unit, to: engine.mainMixerNode, format: format)
        try engine.enableManualRenderingMode(.offline, format: format, maximumFrameCount: 512)
        apply()
        try engine.start()
        // Silence first, thrown away: units glide from their defaults to the values just set.
        let preRoll = AVAudioFramePosition(2 * format.sampleRate)
        let silence = AVAudioPCMBuffer(pcmFormat: format, frameCapacity: AVAudioFrameCount(preRoll))!
        silence.frameLength = silence.frameCapacity
        for channel in 0..<Int(format.channelCount) {
            silence.floatChannelData![channel].initialize(repeating: 0, count: Int(preRoll))
        }
        player.scheduleBuffer(silence, at: nil)
        player.scheduleFile(input, at: nil)
        player.play()
        let settingsOfFile: [String: Any] = [
            AVFormatIDKey: kAudioFormatLinearPCM, AVSampleRateKey: format.sampleRate,
            AVNumberOfChannelsKey: format.channelCount, AVLinearPCMBitDepthKey: 32, AVLinearPCMIsFloatKey: true,
        ]
        let output = try AVAudioFile(forWriting: URL(fileURLWithPath: files[1]), settings: settingsOfFile)
        let buffer = AVAudioPCMBuffer(pcmFormat: engine.manualRenderingFormat, frameCapacity: 512)!
        let end = preRoll + input.length
        while engine.manualRenderingSampleTime < end {
            let position = engine.manualRenderingSampleTime
            let limit = position < preRoll ? preRoll : end // a block never straddles the pre-roll
            let count = AVAudioFrameCount(min(512, limit - position))
            guard try engine.renderOffline(count, to: buffer) == .success else { fail("render failed") }
            if position >= preRoll { try output.write(from: buffer) }
        }
    } catch { fail("render: \(error)") }
default:
    fail("unknown command \(command)")
}

import AVFoundation
import UIKit

/// Plays the synth through the phone, and keeps it playing through calls,
/// headphones being pulled out and the screen being locked.
final class Player {
    private let synth: OpaquePointer = dimmaCreate()
    private var engine = AVAudioEngine()
    private var wanted = true

    init() {
        let center = NotificationCenter.default
        center.addObserver(forName: .AVAudioEngineConfigurationChange, object: nil, queue: .main) { [weak self] note in
            guard let self, note.object as? AVAudioEngine === self.engine else { return }
            self.restart()
        }
        center.addObserver(forName: AVAudioSession.mediaServicesWereResetNotification, object: nil, queue: .main) { [weak self] _ in self?.restart() }
        center.addObserver(forName: AVAudioSession.interruptionNotification, object: nil, queue: .main) { [weak self] note in
            if note.userInfo?[AVAudioSessionInterruptionTypeKey] as? UInt == AVAudioSession.InterruptionType.ended.rawValue { self?.restart() }
        }
        // Silent in the background: let the phone sleep. A held chord plays on.
        center.addObserver(forName: UIApplication.didEnterBackgroundNotification, object: nil, queue: .main) { [weak self] _ in
            guard let self, self.state()[1] < 0 else { return }
            self.wanted = false
            self.engine.stop()
            try? AVAudioSession.sharedInstance().setActive(false, options: .notifyOthersOnDeactivation)
        }
        center.addObserver(forName: UIApplication.willEnterForegroundNotification, object: nil, queue: .main) { [weak self] _ in
            guard let self, !self.wanted || !self.engine.isRunning else { return }
            self.wanted = true
            self.restart()
        }
        restart()
    }

    /// The sample rate may have changed, so the engine is always built anew.
    private func restart() {
        guard wanted else { return }
        engine.stop()
        let session = AVAudioSession.sharedInstance()
        do {
            try session.setCategory(.playback, options: .mixWithOthers)
            try session.setPreferredIOBufferDuration(0.005)
            try session.setActive(true)
            let rate = session.sampleRate
            guard let format = AVAudioFormat(standardFormatWithSampleRate: rate, channels: 2) else { return }
            dimmaPrepare(synth, rate, 4096)

            let synth = synth
            let source = AVAudioSourceNode(format: format) { _, _, frames, list in
                let sides = UnsafeMutableAudioBufferListPointer(list)
                guard sides.count == 2,
                      let left = sides[0].mData?.assumingMemoryBound(to: Float.self),
                      let right = sides[1].mData?.assumingMemoryBound(to: Float.self) else { return noErr }
                dimmaRender(synth, left, right, Int32(frames))
                return noErr
            }
            engine = AVAudioEngine()
            engine.attach(source)
            engine.connect(source, to: engine.mainMixerNode, format: format)
            try engine.start()
        } catch {
            print("Dimma could not start the sound:", error)
        }
    }

    var rate: Double { AVAudioSession.sharedInstance().sampleRate }

    func set(values: [Float], steps: [Int32]) {
        guard values.count == Int(dimmaNumValues), steps.count == 16 || steps.count == Int(dimmaMaxSteps) else { return }
        dimmaSet(synth, values, steps, Int32(steps.count))
    }

    func note(_ note: Int32, velocity: Int32) { dimmaNote(synth, note, velocity) }
    func panic() { dimmaPanic(synth) }

    /// Step, root, then the sounding notes as four masks.
    func state() -> [Int32] {
        var six = [Int32](repeating: 0, count: 6)
        dimmaState(synth, &six)
        return six
    }

    func wave() -> Data {
        var samples = [Int16](repeating: 0, count: Int(dimmaWaveLength))
        dimmaWave(synth, &samples)
        return samples.withUnsafeBytes { Data($0) }
    }
}

/// Rolling plays every candidate silently first, so it has an engine of its
/// own and stays off the main thread.
actor Dice {
    private let synth: OpaquePointer = dimmaCreate()

    func roll(_ values: [Float], module: Int32, seed: UInt32) -> [Float] {
        guard values.count == Int(dimmaNumValues) else { return values }
        var values = values
        dimmaRoll(synth, &values, module, seed)
        return values
    }

    func pattern(length: Int32, seed: UInt32) -> [Int32] {
        var steps = [Int32](repeating: 0, count: Int(dimmaMaxSteps))
        dimmaPattern(synth, &steps, length, seed)
        return Array(steps.prefix(length > 16 ? 32 : 16))
    }
}

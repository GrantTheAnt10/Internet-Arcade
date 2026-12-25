import AVFoundation
import UIKit

/// The sounds are synthesised off the main thread the first time they are needed, so launch does not wait for them.
/// Everything after `play` runs on `queue`.
private final class Sounds {
    private let queue = DispatchQueue(label: "sound", qos: .userInitiated)
    private let engine = AVAudioEngine()
    private var players: [AVAudioPlayerNode] = [], next = 0, ready = false
    private(set) var boom: AVAudioPCMBuffer?, zap: AVAudioPCMBuffer?, win: AVAudioPCMBuffer?, done: AVAudioPCMBuffer?, pop: AVAudioPCMBuffer?

    private func start() {
        if ready { if !engine.isRunning { try? engine.start() }; return }
        ready = true
        try? AVAudioSession.sharedInstance().setCategory(.ambient)
        let format = AVAudioFormat(standardFormatWithSampleRate: 22050, channels: 1)!
        func make(_ seconds: Double, _ f: (Double) -> Float) -> AVAudioPCMBuffer? {
            let n = Int(seconds * 22050)
            guard let b = AVAudioPCMBuffer(pcmFormat: format, frameCapacity: AVAudioFrameCount(n)), let out = b.floatChannelData?[0] else { return nil }
            b.frameLength = AVAudioFrameCount(n)
            for i in 0 ..< n { out[i] = f(Double(i) / 22050) }
            return b
        }
        var low = 0.0
        boom = make(1.3) { t in                 // muffled noise over a falling sub-bass tone
            let noise = Double.random(in: -1 ... 1), open: Double = 0.03 + 0.25 * exp(-t * 9)
            low += (noise - low) * open
            let phase: Double = 38 * t + 14 * (1 - exp(-t * 8))
            let tone: Double = sin(2 * Double.pi * phase) * 0.6
            return Float((low * 1.6 + tone) * exp(-t * 3.6))
        }
        zap = make(0.22) { t in                 // crackle: noise chopped by a wobbling square wave
            let wobble: Double = sin(t * 700 + 30 * sin(t * 190))
            let level: Double = (wobble > 0 ? 0.5 : 0.08) * exp(-t * 14)
            return Float(Double.random(in: -1 ... 1) * level)
        }
        let notes: [Double] = [523.25, 659.25, 783.99, 1046.5]
        win = make(0.9) { t in
            let k = min(3, Int(t / 0.11)), local = t - Double(k) * 0.11
            return Float(sin(2 * Double.pi * notes[k] * t) * exp(-local * 5) * 0.35)
        }
        done = make(0.45) { t in                // a building is finished: two bell notes
            let second = t > 0.09, local: Double = second ? t - 0.09 : t, pitch: Double = second ? 987.77 : 659.25
            return Float(sin(2 * Double.pi * pitch * t) * exp(-local * 11) * 0.3)
        }
        pop = make(0.09) { t in                 // a child is born: a quick upward blip
            let phase: Double = 420 * t + 3200 * t * t
            return Float(sin(2 * Double.pi * phase) * exp(-t * 32) * 0.35)
        }
        for _ in 0 ..< 6 { let p = AVAudioPlayerNode(); engine.attach(p); engine.connect(p, to: engine.mainMixerNode, format: format); players.append(p) }
        try? engine.start()
    }
    func play(_ pick: @escaping (Sounds) -> AVAudioPCMBuffer?, _ volume: Float) {
        guard !Feedback.muted else { return }
        queue.async { [self] in
            start()
            guard engine.isRunning, let buffer = pick(self) else { return }
            let p = players[next]; next = (next + 1) % players.count
            p.volume = volume; p.scheduleBuffer(buffer, at: nil, options: .interrupts); p.play()
        }
    }

}

/// Sound and haptics.
@MainActor final class Feedback {
    nonisolated static var muted: Bool {
        get { UserDefaults.standard.bool(forKey: "muted") }
        set { UserDefaults.standard.set(newValue, forKey: "muted") }
    }
    private let sounds = Sounds()
    private let heavy = UIImpactFeedbackGenerator(style: .heavy), light = UIImpactFeedbackGenerator(style: .light)
    private var lastBoom = 0.0

    func handle(_ e: SandEvents) {
        let now = CACurrentMediaTime()
        if e.boom > 5, now - lastBoom > 0.07 {
            lastBoom = now
            heavy.impactOccurred(intensity: CGFloat(min(1, 0.3 + e.boom / 60)))
            sounds.play({ $0.boom }, min(1, 0.25 + e.boom / 70))
        }
        town(e)
        if e.zaps > 0 { light.impactOccurred(); sounds.play({ $0.zap }, 0.5) }
    }
    /// Kept apart, because a big city finishes something every few seconds.
    private var lastTown = 0.0
    func town(_ e: SandEvents) {
        let now = CACurrentMediaTime()
        guard e.built + e.born > 0, now - lastTown > 0.6 else { return }
        lastTown = now
        if e.built > 0 { light.impactOccurred(); sounds.play({ $0.done }, 0.4) } else { sounds.play({ $0.pop }, 0.25) }
    }
    func won() { UINotificationFeedbackGenerator().notificationOccurred(.success); sounds.play({ $0.win }, 0.7) }
}

import AVFoundation
import UIKit

/// Sound and haptics. The sounds are synthesised off the main thread the first time they are needed, so launch does not wait for them.
final class Feedback {
    static var muted: Bool {
        get { UserDefaults.standard.bool(forKey: "muted") }
        set { UserDefaults.standard.set(newValue, forKey: "muted") }
    }
    private let queue = DispatchQueue(label: "sound", qos: .userInitiated)
    private let engine = AVAudioEngine()
    private var players: [AVAudioPlayerNode] = [], next = 0, ready = false
    private var boom: AVAudioPCMBuffer?, zap: AVAudioPCMBuffer?, win: AVAudioPCMBuffer?
    private let heavy = UIImpactFeedbackGenerator(style: .heavy), light = UIImpactFeedbackGenerator(style: .light)
    private var lastBoom = 0.0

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
        var low: Float = 0
        boom = make(1.3) { t in
            low += (Float.random(in: -1 ... 1) - low) * Float(0.03 + 0.25 * exp(-t * 9))
            return (low * 1.6 + Float(sin(2 * .pi * (38 * t + 14 * (1 - exp(-t * 8))))) * 0.6) * Float(exp(-t * 3.6))
        }
        zap = make(0.22) { t in Float.random(in: -1 ... 1) * (sin(t * 700 + 30 * sin(t * 190)) > 0 ? 0.5 : 0.08) * Float(exp(-t * 14)) }
        win = make(0.9) { t in
            let notes = [523.25, 659.25, 783.99, 1046.5], k = min(3, Int(t / 0.11)), local = t - Double(k) * 0.11
            return Float(sin(2 * .pi * notes[k] * t) * exp(-local * 5)) * 0.35
        }
        for _ in 0 ..< 6 { let p = AVAudioPlayerNode(); engine.attach(p); engine.connect(p, to: engine.mainMixerNode, format: format); players.append(p) }
        try? engine.start()
    }
    private func play(_ pick: @escaping (Feedback) -> AVAudioPCMBuffer?, _ volume: Float) {
        guard !Feedback.muted else { return }
        queue.async { [self] in
            start()
            guard engine.isRunning, let buffer = pick(self) else { return }
            let p = players[next]; next = (next + 1) % players.count
            p.volume = volume; p.scheduleBuffer(buffer, at: nil, options: .interrupts); p.play()
        }
    }

    func handle(_ e: SandEvents) {
        let now = CACurrentMediaTime()
        if e.boom > 5, now - lastBoom > 0.07 {
            lastBoom = now
            heavy.impactOccurred(intensity: CGFloat(min(1, 0.3 + e.boom / 60)))
            play({ $0.boom }, min(1, 0.25 + e.boom / 70))
        }
        if e.zaps > 0 { light.impactOccurred(); play({ $0.zap }, 0.5) }
    }
    func won() { UINotificationFeedbackGenerator().notificationOccurred(.success); play({ $0.win }, 0.7) }
}

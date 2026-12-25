import AVFoundation
import UIKit

/// The sounds are synthesised off the main thread the first time they are needed, so launch does not wait for them.
/// Everything after `play` runs on `queue`.
private final class Sounds {
    private let queue = DispatchQueue(label: "sound", qos: .userInitiated)
    private let engine = AVAudioEngine()
    private var players: [AVAudioPlayerNode] = [], next = 0, ready = false
    private(set) var boom: AVAudioPCMBuffer?, zap: AVAudioPCMBuffer?, win: AVAudioPCMBuffer?, done: AVAudioPCMBuffer?, pop: AVAudioPCMBuffer?,
                     hit: AVAudioPCMBuffer?, shot: AVAudioPCMBuffer?, horn: AVAudioPCMBuffer?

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
        var dull = 0.0
        hit = make(0.12) { t in                 // a blow: a knock with a bit of cloth in it
            dull += (Double.random(in: -1 ... 1) - dull) * 0.35
            let knock: Double = sin(2 * Double.pi * (90 * t + 3 * (1 - exp(-t * 60))))
            let mix: Double = dull * 0.5 + knock * 0.7
            return Float(mix * exp(-t * 38))
        }
        var last = 0.0
        shot = make(0.16) { t in                // a snap, then something whistling away
            let noise = Double.random(in: -1 ... 1), hiss = noise - last; last = noise
            let phase: Double = 1500 * t - 2600 * t * t
            let snap: Double = hiss * 0.45 * exp(-t * 90), whistle: Double = sin(2 * Double.pi * phase) * 0.1 * exp(-t * 22)
            return Float(snap + whistle)
        }
        horn = make(1.7) { t in                 // a war horn: two notes, brassy, swelling in and out
            let second = t > 0.55, local: Double = second ? t - 0.55 : t, long: Double = second ? 1.15 : 0.55
            let pitch: Double = second ? 146.8 : 110, phase: Double = 2 * Double.pi * pitch * t + 0.12 * sin(t * 31)
            var tone = 0.0
            for k in 1 ... 6 { tone += sin(phase * Double(k)) / Double(k) * (k % 2 == 0 ? 0.7 : 1) }
            let swell: Double = min(1, local * 14) * min(1, max(0, long - local) * 9)
            return Float(tone * swell * 0.22)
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
    private var lastBoom = 0.0, lastZap = 0.0, lastHit = 0.0, lastShot = 0.0, lastHorn = -100.0

    /// Fast-forward packs seconds of events into every frame, so the gaps between sounds grow with the speed.
    func handle(_ e: SandEvents, speed: Double) {
        let now = CACurrentMediaTime(), calm = min(4, max(1, speed.squareRoot()))
        if e.boom > 5, now - lastBoom > 0.07 * calm {
            lastBoom = now
            heavy.impactOccurred(intensity: CGFloat(min(1, 0.3 + e.boom / 60)))
            sounds.play({ $0.boom }, min(1, 0.25 + e.boom / 70))
        }
        town(e, calm)
        if e.zaps > 0, now - lastZap > 0.06 * calm { lastZap = now; light.impactOccurred(); sounds.play({ $0.zap }, 0.5) }
        if e.hits > 0, now - lastHit > 0.13 * calm { lastHit = now; sounds.play({ $0.hit }, min(0.55, 0.3 + Float(e.hits) * 0.05) * Float.random(in: 0.7 ... 1)) }
        if e.shots > 0, now - lastShot > 0.11 * calm { lastShot = now; sounds.play({ $0.shot }, min(0.5, 0.25 + Float(e.shots) * 0.05) * Float.random(in: 0.7 ... 1)) }
    }
    /// Kept apart, because a big city finishes something every few seconds.
    private var lastTown = 0.0
    private func town(_ e: SandEvents, _ calm: Double) {
        let now = CACurrentMediaTime()
        guard e.built + e.born > 0, now - lastTown > 0.6 * calm else { return }
        lastTown = now
        if e.built > 0 { light.impactOccurred(); sounds.play({ $0.done }, 0.4) } else { sounds.play({ $0.pop }, 0.25) }
    }
    func war() {
        let now = CACurrentMediaTime()
        guard now - lastHorn > 8 else { return }
        lastHorn = now; heavy.impactOccurred(intensity: 0.7); sounds.play({ $0.horn }, 0.5)
    }
    func won() { UINotificationFeedbackGenerator().notificationOccurred(.success); sounds.play({ $0.win }, 0.7) }
}

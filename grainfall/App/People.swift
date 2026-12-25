import UIKit

/// Text out of one of the engine's fixed-size name fields.
func text<T>(_ field: T) -> String { withUnsafeBytes(of: field) { String(decoding: $0.prefix { $0 != 0 }, as: UTF8.self) } }
func count(_ n: Int, _ one: String, _ many: String? = nil) -> String { "\(n) \(n == 1 ? one : many ?? one + "s")" }

extension Theme {
    /// A clan's colour, lifted if it would be hard to read on the dark panels.
    static func clan(_ r: UInt8, _ g: UInt8, _ b: UInt8) -> UIColor {
        let c = [r, g, b].map { CGFloat($0) / 255 }, light = 0.3 * c[0] + 0.59 * c[1] + 0.11 * c[2], lift = max(0, 0.42 - light) / (1 - light)
        return UIColor(red: c[0] + (1 - c[0]) * lift, green: c[1] + (1 - c[1]) * lift, blue: c[2] + (1 - c[2]) * lift, alpha: 1)
    }
}

/// An icon on a round patch of colour.
final class Badge: UIView {
    private let picture = UIImageView()
    override init(frame: CGRect) { super.init(frame: frame); picture.contentMode = .center; picture.tintColor = Theme.color(0x10121F); addSubview(picture) }
    required init?(coder: NSCoder) { fatalError() }
    func show(_ icon: String, _ tint: UIColor, _ size: CGFloat) { picture.image = Theme.icon(icon, size, fallback: "circle.fill"); backgroundColor = tint }
    override func layoutSubviews() { super.layoutSubviews(); picture.frame = bounds; layer.cornerRadius = bounds.height / 2 }
}

/// What the people are up to, a line at a time under the top bar. Never takes a touch.
final class NewsTicker: UIView {
    static let gap = 2.5, hurry = 1.0, stay = 4.5, room = 4
    private let badge = Badge(), line = Theme.label(13, .semibold)
    private var queue: [(icon: String, tint: UIColor, text: String, weight: Int)] = [], since = -100.0, showing = false, weight = 0

    override init(frame: CGRect) {
        super.init(frame: frame)
        backgroundColor = Theme.color(0x171A2B, 0.94); layer.cornerCurve = .continuous; layer.cornerRadius = 17; layer.borderWidth = 1; layer.borderColor = Theme.line.cgColor
        line.numberOfLines = 3; addSubview(badge); addSubview(line)
        isUserInteractionEnabled = false; isHidden = true
    }
    required init?(coder: NSCoder) { fatalError() }

    static func icon(_ kind: Int) -> String {
        switch kind {
        case NEWS_AGE: return "arrow.up.circle.fill"
        case NEWS_FIGHT: return "bolt.fill"
        case NEWS_WAR: return "shield.fill"
        case NEWS_PEACE: return "heart.fill"
        default: return "house.fill"
        }
    }
    /// War and peace come before a new age, and that before small talk.
    static func weight(_ kind: Int) -> Int { kind == NEWS_WAR || kind == NEWS_PEACE ? 2 : kind == NEWS_AGE ? 1 : 0 }
    /// Heavier lines go ahead of lighter ones. When there are too many, the oldest of the lightest goes.
    func push(_ icon: String, _ tint: UIColor, _ text: String, weight: Int = 2) {
        guard !text.isEmpty, !queue.contains(where: { $0.text == text }) else { return }
        queue.insert((icon, tint, text, weight), at: queue.firstIndex { $0.weight < weight } ?? queue.count)
        if queue.count > NewsTicker.room, let least = queue.last?.weight, let i = queue.firstIndex(where: { $0.weight == least }) { queue.remove(at: i) }
    }
    func clear() { queue = []; showing = false; isHidden = true }
    func tick(_ now: Double) {
        if let first = queue.first, now - since > (showing && weight < 2 && first.weight == 2 ? NewsTicker.hurry : NewsTicker.gap) {
            let next = queue.removeFirst(); since = now; showing = true; weight = next.weight
            badge.show(next.icon, next.tint, 11); line.text = next.text
            UIAccessibility.post(notification: .announcement, argument: next.text)
            isHidden = false; alpha = 0; setNeedsLayout()
            UIView.animate(withDuration: 0.25) { self.alpha = 1 }
        } else if showing, now - since > NewsTicker.stay {
            showing = false
            UIView.animate(withDuration: 0.4) { self.alpha = 0 }
        }
    }
    /// Centred on `x`, as wide as the text needs.
    func place(x: CGFloat, top: CGFloat, room: CGFloat) {
        let most = min(room, 440) - 46, one = line.sizeThatFits(CGSize(width: 2000, height: 40)).width.rounded(.up) + 2
        let w = min(most, one), h = max(18, line.sizeThatFits(CGSize(width: w, height: 80)).height.rounded(.up))
        bounds = CGRect(x: 0, y: 0, width: w + 46, height: h + 16); center = CGPoint(x: x, y: top + (h + 16) / 2)
        badge.frame = CGRect(x: 7, y: 7, width: 20, height: 20); line.frame = CGRect(x: 35, y: 8, width: w, height: h)
    }
}

/// Who that is: one person's life, kept up to date while the card is open.
final class PersonCard: UIView {
    static let height: CGFloat = 112
    private let badge = Badge(), name = Theme.label(17, .bold), clan = Theme.label(12, .bold), about = Theme.label(12, .medium, Theme.soft), doing = Theme.label(13, .semibold)
    private let heart = UIImageView(), bar = UIView(), fill = UIView(), kills = Theme.label(11, .bold, Theme.soft)
    private let followButton: RoundButton, closeButton: RoundButton
    private var health: CGFloat = 1, shown = ""
    private(set) var isGone = false
    var following = false { didSet { followButton.isOn = following } }

    init(follow: @escaping () -> Void, close: @escaping () -> Void) {
        followButton = RoundButton("scope", "Follow with the camera", fallback: "eye.fill", follow); closeButton = RoundButton("xmark", "Close", close)
        super.init(frame: .zero)
        backgroundColor = Theme.color(0x171A2B, 0.96); layer.cornerCurve = .continuous; layer.cornerRadius = 22; layer.borderWidth = 1; layer.borderColor = Theme.line.cgColor
        for l in [name, clan, about, doing] { l.adjustsFontSizeToFitWidth = true; l.minimumScaleFactor = 0.75 }
        heart.contentMode = .center; heart.image = Theme.icon("heart.fill", 11); heart.tintColor = Theme.bad; kills.textAlignment = .right
        bar.backgroundColor = Theme.raised; bar.layer.cornerRadius = 3; fill.layer.cornerRadius = 3
        for v in [badge, name, clan, about, doing, heart, bar, fill, kills, followButton, closeButton] as [UIView] { addSubview(v) }
        isHidden = true
    }
    required init?(coder: NSCoder) { fatalError() }

    func show(_ p: SandPerson) {
        isGone = false
        let tint = Theme.clan(p.r, p.g, p.b), years = Int(p.years), slain = Int(p.kills), mood = text(p.mood).lowercased(), trait = text(p.trait)
        health = min(1, max(0, CGFloat(p.health) / 100)); setNeedsLayout()
        fill.backgroundColor = health > 0.6 ? Theme.good : health > 0.3 ? Theme.accent : Theme.bad
        let key = "\(text(p.name))\(text(p.clan))\(years)\(slain)\(mood)\(trait)\(text(p.doing))"
        guard key != shown else { return }
        shown = key; badge.show("person.fill", tint, 18)
        name.text = text(p.name); clan.text = text(p.clan); clan.textColor = tint
        about.text = [count(years, "year") + " old", trait, mood].filter { !$0.isEmpty }.joined(separator: ", ")
        doing.text = text(p.doing); kills.text = slain == 0 ? "" : count(slain, "kill")
        followButton.isHidden = false
    }
    func showGone() {
        isGone = true; shown = ""; health = 0; setNeedsLayout()
        badge.show("heart.slash.fill", Theme.soft, 16); about.text = "Is no longer with us"; doing.text = "Rest in peace"; followButton.isHidden = true
        UIAccessibility.post(notification: .announcement, argument: (name.text ?? "") + " has died")
    }
    override func layoutSubviews() {
        super.layoutSubviews()
        let w = bounds.width
        badge.frame = CGRect(x: 12, y: 12, width: 38, height: 38)
        closeButton.frame = CGRect(x: w - 44, y: 10, width: 34, height: 34); followButton.frame = CGRect(x: w - 84, y: 10, width: 34, height: 34)
        name.frame = CGRect(x: 60, y: 9, width: w - 150, height: 21); clan.frame = CGRect(x: 60, y: 30, width: w - 150, height: 16)
        about.frame = CGRect(x: 60, y: 48, width: w - 74, height: 16); doing.frame = CGRect(x: 60, y: 66, width: w - 74, height: 17)
        heart.frame = CGRect(x: 40, y: 88, width: 18, height: 14)
        let side: CGFloat = (kills.text ?? "").isEmpty ? 0 : 58
        bar.frame = CGRect(x: 60, y: 92, width: w - 76 - side, height: 6); fill.frame = CGRect(x: 60, y: 92, width: (w - 76 - side) * health, height: 6)
        kills.frame = CGRect(x: w - 74, y: 87, width: 58, height: 16)
    }
}

/// One clan in the list behind the status pill.
final class ClanRow: UIView {
    static let height: CGFloat = 72
    private let badge = Badge(), name = Theme.label(16, .bold), about = Theme.label(12, .medium, Theme.soft), stance = Theme.label(12, .bold), age = Theme.label(12, .bold, Theme.accent)

    init(_ c: SandClan, enemy: String?) {
        super.init(frame: .zero)
        backgroundColor = Theme.raised; layer.cornerRadius = 16; layer.cornerCurve = .continuous
        badge.show("person.2.fill", Theme.clan(c.r, c.g, c.b), 15)
        name.text = text(c.name); age.text = String(cString: sand_age_name(c.age)); age.textAlignment = .right
        about.text = [count(Int(c.people), "person", "people"), count(Int(c.fighters), "fighter"), count(Int(c.buildings), "building")].joined(separator: ", ")
        stance.text = (enemy.map { "At war with the \($0)" } ?? "At peace") + (c.kills > 0 ? ", " + count(Int(c.kills), "kill") : ""); stance.textColor = enemy == nil ? Theme.good : Theme.bad
        for l in [name, about, stance, age] { l.adjustsFontSizeToFitWidth = true; l.minimumScaleFactor = 0.7; addSubview(l) }
        addSubview(badge)
        isAccessibilityElement = true; accessibilityLabel = [name.text, age.text, about.text, stance.text].compactMap { $0 }.joined(separator: ". ")
    }
    required init?(coder: NSCoder) { fatalError() }
    override func layoutSubviews() {
        super.layoutSubviews()
        let w = bounds.width
        badge.frame = CGRect(x: 12, y: 17, width: 38, height: 38)
        name.frame = CGRect(x: 60, y: 9, width: w - 142, height: 20); age.frame = CGRect(x: w - 80, y: 9, width: 68, height: 20)
        about.frame = CGRect(x: 60, y: 30, width: w - 72, height: 16); stance.frame = CGRect(x: 60, y: 47, width: w - 72, height: 16)
    }
}

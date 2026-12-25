import UIKit

/// Picture, title and a line of text, with a badge in the corner.
final class CardCell: UICollectionViewCell {
    let picture = UIImageView(), title = Theme.label(15, .bold), detail = Theme.label(12, .medium, Theme.soft), badge = UIImageView(), more = UIButton(type: .system)

    override init(frame: CGRect) {
        super.init(frame: frame)
        contentView.backgroundColor = Theme.panel; contentView.layer.cornerRadius = 18; contentView.layer.cornerCurve = .continuous; contentView.clipsToBounds = true
        contentView.layer.borderWidth = 1; contentView.layer.borderColor = Theme.line.cgColor
        picture.contentMode = .scaleAspectFill; picture.clipsToBounds = true; picture.layer.magnificationFilter = .nearest; picture.backgroundColor = Theme.back
        detail.numberOfLines = 2; badge.contentMode = .center
        more.setImage(Theme.icon("ellipsis.circle.fill", 20), for: .normal); more.tintColor = Theme.text; more.showsMenuAsPrimaryAction = true; more.accessibilityLabel = "Share or delete"
        for v in [picture, title, detail, badge, more] as [UIView] { contentView.addSubview(v) }
    }
    required init?(coder: NSCoder) { fatalError() }
    override var isHighlighted: Bool { didSet { alpha = isHighlighted ? 0.6 : 1 } }
    override func layoutSubviews() {
        super.layoutSubviews()
        let w = contentView.bounds.width, h = contentView.bounds.height
        picture.frame = CGRect(x: 0, y: 0, width: w, height: h - 66)
        title.frame = CGRect(x: 12, y: h - 60, width: w - 20, height: 20); detail.frame = CGRect(x: 12, y: h - 40, width: w - 20, height: 32)
        badge.frame = CGRect(x: w - 38, y: 8, width: 30, height: 30); more.frame = CGRect(x: w - 44, y: 0, width: 44, height: 44)
    }
}

class CardGrid: UICollectionViewController {
    private let flow = UICollectionViewFlowLayout()
    init(title: String) { super.init(collectionViewLayout: flow); self.title = title }
    required init?(coder: NSCoder) { fatalError() }
    override func viewDidLoad() {
        super.viewDidLoad()
        collectionView.backgroundColor = Theme.back; collectionView.alwaysBounceVertical = true
        collectionView.register(CardCell.self, forCellWithReuseIdentifier: "card")
        navigationItem.rightBarButtonItem = UIBarButtonItem(systemItem: .done, primaryAction: UIAction { [weak self] _ in self?.dismiss(animated: true) })
    }
    override func viewDidLayoutSubviews() {
        super.viewDidLayoutSubviews()
        let w = collectionView.bounds.width - 32, columns = max(2, (w / 200).rounded(.down)), side = ((w - 12 * (columns - 1)) / columns).rounded(.down)
        guard w > 0, flow.itemSize.width != side else { return }
        flow.sectionInset = UIEdgeInsets(top: 14, left: 16, bottom: 24, right: 16); flow.minimumInteritemSpacing = 12; flow.minimumLineSpacing = 12
        flow.itemSize = CGSize(width: side, height: 206)
    }
    func card(_ i: IndexPath) -> CardCell { collectionView.dequeueReusableCell(withReuseIdentifier: "card", for: i) as! CardCell }
}

final class LevelList: CardGrid {
    var onPick: ((Int) -> Void)?
    private let beaten = Progress.beaten
    // You can always play the first three unbeaten levels, so one hard puzzle never blocks the campaign.
    private lazy var open: Set<Int> = beaten.union((0 ..< Int(sand_level_count())).filter { !beaten.contains($0) }.prefix(3))
    private var pictures: [Int: UIImage] = [:]

    static func picture(_ level: Int) -> UIImage? {
        let w = World(width: Int(LEVEL_W), height: Int(LEVEL_H)); sand_level_start(w.sim, Int32(level)); return w.image()
    }
    override func collectionView(_ c: UICollectionView, numberOfItemsInSection s: Int) -> Int { Int(sand_level_count()) }
    override func collectionView(_ c: UICollectionView, cellForItemAt i: IndexPath) -> UICollectionViewCell {
        let info = sand_level_info(Int32(i.item))!.pointee, isOpen = open.contains(i.item), done = beaten.contains(i.item), cell = card(i)
        if pictures[i.item] == nil { pictures[i.item] = LevelList.picture(i.item) }
        cell.picture.image = pictures[i.item]; cell.picture.contentMode = .scaleAspectFit; cell.picture.alpha = isOpen ? 1 : 0.35
        cell.title.text = "\(i.item + 1). \(String(cString: info.title))"; cell.title.textColor = isOpen ? Theme.text : Theme.soft
        cell.detail.text = String(cString: info.goal); cell.more.isHidden = true
        cell.badge.image = done ? Theme.icon("checkmark.circle.fill", 20) : isOpen ? nil : Theme.icon("lock.fill", 15); cell.badge.tintColor = done ? Theme.good : Theme.soft
        cell.isAccessibilityElement = true; cell.accessibilityLabel = "\(cell.title.text ?? ""). \(cell.detail.text ?? "")\(done ? ". Solved" : isOpen ? "" : ". Locked")"
        return cell
    }
    override func collectionView(_ c: UICollectionView, didSelectItemAt i: IndexPath) {
        guard open.contains(i.item) else { return }
        dismiss(animated: true) { [onPick] in onPick?(i.item) }
    }
}

final class SceneList: CardGrid {
    var onPick: ((URL) -> Void)?, onImport: (() -> Void)?
    private var scenes = SceneStore.all()
    private let empty = Theme.label(16, .medium, Theme.soft)

    override func viewDidLoad() {
        super.viewDidLoad()
        navigationItem.leftBarButtonItem = UIBarButtonItem(title: "Import", primaryAction: UIAction { [weak self] _ in self?.dismiss(animated: true) { self?.onImport?() } })
        empty.text = "Nothing saved yet.\nUse Save scene in the menu."; empty.numberOfLines = 0; empty.textAlignment = .center
        collectionView.backgroundView = empty; empty.isHidden = !scenes.isEmpty
    }
    override func collectionView(_ c: UICollectionView, numberOfItemsInSection s: Int) -> Int { scenes.count }
    override func collectionView(_ c: UICollectionView, cellForItemAt i: IndexPath) -> UICollectionViewCell {
        let u = scenes[i.item], cell = card(i)
        cell.picture.image = UIImage(contentsOfFile: SceneStore.thumbnail(u).path)
        cell.title.text = u.deletingPathExtension().lastPathComponent; cell.detail.text = SceneStore.age(u); cell.badge.image = nil
        cell.more.menu = UIMenu(children: [
            UIAction(title: "Share", image: UIImage(systemName: "square.and.arrow.up")) { [weak self, weak cell] _ in
                let sheet = UIActivityViewController(activityItems: [u], applicationActivities: nil)
                sheet.popoverPresentationController?.sourceView = cell
                self?.present(sheet, animated: true)
            },
            UIAction(title: "Delete", image: UIImage(systemName: "trash"), attributes: .destructive) { [weak self] _ in
                guard let self else { return }
                SceneStore.delete(u); scenes = SceneStore.all(); collectionView.reloadData(); empty.isHidden = !scenes.isEmpty
            },
        ])
        return cell
    }
    override func collectionView(_ c: UICollectionView, didSelectItemAt i: IndexPath) {
        let u = scenes[i.item]; dismiss(animated: true) { [onPick] in onPick?(u) }
    }
}

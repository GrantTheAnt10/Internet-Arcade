import UIKit

class ListController: UITableViewController {
    init(title: String) { super.init(style: .insetGrouped); self.title = title }
    required init?(coder: NSCoder) { fatalError() }
    override func viewDidLoad() {
        super.viewDidLoad()
        navigationItem.rightBarButtonItem = UIBarButtonItem(systemItem: .done, primaryAction: UIAction { [weak self] _ in self?.dismiss(animated: true) })
    }
    func cell(_ text: String, _ detail: String?, _ image: UIImage?) -> UITableViewCell {
        let c = UITableViewCell(style: .subtitle, reuseIdentifier: nil)
        c.textLabel?.text = text; c.detailTextLabel?.text = detail; c.detailTextLabel?.numberOfLines = 0
        c.detailTextLabel?.textColor = .secondaryLabel; c.imageView?.image = image
        return c
    }
}

final class LevelList: ListController {
    var onPick: ((Int) -> Void)?
    private let beaten = Progress.beaten
    // You can always play the first three unbeaten levels, so one hard puzzle never blocks the campaign.
    private lazy var open: Set<Int> = beaten.union((0 ..< Int(sand_level_count())).filter { !beaten.contains($0) }.prefix(3))

    override func tableView(_ t: UITableView, numberOfRowsInSection s: Int) -> Int { Int(sand_level_count()) }
    override func tableView(_ t: UITableView, cellForRowAt i: IndexPath) -> UITableViewCell {
        let info = sand_level_info(Int32(i.row))!.pointee, isOpen = open.contains(i.row), done = beaten.contains(i.row)
        let c = cell("\(i.row + 1). \(String(cString: info.title))", String(cString: info.goal), UIImage(systemName: done ? "checkmark.circle.fill" : isOpen ? "circle" : "lock.fill"))
        c.imageView?.tintColor = done ? .systemGreen : .secondaryLabel
        c.textLabel?.isEnabled = isOpen; c.selectionStyle = isOpen ? .default : .none
        return c
    }
    override func tableView(_ t: UITableView, didSelectRowAt i: IndexPath) {
        guard open.contains(i.row) else { t.deselectRow(at: i, animated: false); return }
        dismiss(animated: true) { [onPick] in onPick?(i.row) }
    }
}

final class SceneList: ListController {
    var onPick: ((URL) -> Void)?, onImport: (() -> Void)?
    private var scenes = SceneStore.all()

    override func viewDidLoad() {
        super.viewDidLoad()
        navigationItem.leftBarButtonItem = UIBarButtonItem(title: "Import", primaryAction: UIAction { [weak self] _ in self?.dismiss(animated: true) { self?.onImport?() } })
    }
    override func tableView(_ t: UITableView, numberOfRowsInSection s: Int) -> Int { max(1, scenes.count) }
    override func tableView(_ t: UITableView, titleForFooterInSection s: Int) -> String? { scenes.isEmpty ? nil : "Swipe a scene left to share or delete it." }
    override func tableView(_ t: UITableView, cellForRowAt i: IndexPath) -> UITableViewCell {
        guard !scenes.isEmpty else { let c = cell("Nothing saved yet", "Use Save scene in the menu.", nil); c.selectionStyle = .none; return c }
        let u = scenes[i.row], c = cell(u.deletingPathExtension().lastPathComponent, nil, UIImage(contentsOfFile: SceneStore.thumbnail(u).path)?.preparingThumbnail(of: CGSize(width: 40, height: 64)))
        c.imageView?.layer.cornerRadius = 5; c.imageView?.clipsToBounds = true
        return c
    }
    override func tableView(_ t: UITableView, didSelectRowAt i: IndexPath) {
        guard !scenes.isEmpty else { return }
        let u = scenes[i.row]; dismiss(animated: true) { [onPick] in onPick?(u) }
    }
    override func tableView(_ t: UITableView, trailingSwipeActionsConfigurationForRowAt i: IndexPath) -> UISwipeActionsConfiguration? {
        guard !scenes.isEmpty else { return nil }
        let u = scenes[i.row]
        let share = UIContextualAction(style: .normal, title: "Share") { [weak self] _, view, done in
            let sheet = UIActivityViewController(activityItems: [u], applicationActivities: nil)
            sheet.popoverPresentationController?.sourceView = view
            self?.present(sheet, animated: true); done(true)
        }
        share.backgroundColor = .systemBlue
        let delete = UIContextualAction(style: .destructive, title: "Delete") { [weak self] _, _, done in
            SceneStore.delete(u); self?.scenes = SceneStore.all(); t.reloadData(); done(true)
        }
        return UISwipeActionsConfiguration(actions: [delete, share])
    }
}

#include "dexorgan/core.h"
#include "dexorgan/platform.h"

namespace dex {
fs::path Organizer::root() const {
    const auto custom = db_.setting("organize_root");
    return custom.empty() ? desktop_ / "DexOrgan" : from_utf8(custom);
}

fs::path Organizer::folder_for(const std::string& id) const {
    const auto cat = db_.category(id);
    if (!cat) throw std::runtime_error("Unknown category: " + id);
    if (!cat->destination.empty()) return from_utf8(cat->destination);
    const auto base = cat->parent.empty() ? root() : folder_for(cat->parent);
    return base / from_utf8(safe_name(cat->name));
}

std::vector<PlanItem> Organizer::plan(std::stop_token stop) const {
    const auto rules = db_.rules();
    std::vector<PlanItem> items;
    std::set<fs::path> taken;
    for (auto& entry : scan(desktop_, stop)) {
        const auto category = classify(rules, entry);
        PlanItem item;
        item.entry = std::move(entry);
        if (category) set_category(item, *category, taken);
        items.push_back(std::move(item));
    }
    return items;
}

void Organizer::set_category(PlanItem& item, const std::string& id, std::set<fs::path>& taken) const {
    item.category = id;
    set_destination(item, folder_for(id), taken);
}

void Organizer::set_destination(PlanItem& item, const fs::path& folder, std::set<fs::path>& taken) const {
    if (!is_allowed_destination(folder)) {
        item.destination.clear();
        item.selected = false;
        item.status = PlanStatus::InvalidDestination;
        return;
    }
    const auto wanted = folder / item.entry.path.filename();
    item.destination = unique_path(wanted, taken);
    taken.insert(item.destination);
    item.selected = true;
    item.status = item.destination == wanted ? PlanStatus::Ready : PlanStatus::Renamed;
}

Result Organizer::execute(std::vector<PlanItem>& items, std::stop_token stop, const Progress& progress) {
    Result result;
    std::size_t total = 0, seen = 0;
    for (const auto& i : items) total += i.selected && !i.destination.empty();
    if (!total) return result;
    const auto tx = db_.new_transaction();
    for (auto& item : items) {
        if (stop.stop_requested()) break;
        if (!item.selected || item.destination.empty()) continue;
        ++seen;
        const auto& from = item.entry.path;
        std::error_code a, b;
        const bool unchanged = fs::file_size(from, a) == item.entry.size &&
                               fs::last_write_time(from, b) == item.entry.modified && !a && !b;
        if (!unchanged || platform::is_locked(from)) {
            item.status = PlanStatus::Skipped;
            result.errors.push_back(to_utf8(from.filename()) + ": changed, missing or in use");
            continue;
        }
        const auto to = unique_path(item.destination);
        const auto op = db_.begin_operation(tx, from, to);
        try {
            move_file(from, to);
        } catch (const std::exception& e) {
            db_.finish_operation(op, "failed", e.what());
            item.status = PlanStatus::Failed;
            item.detail = e.what();
            result.errors.push_back(to_utf8(from.filename()) + ": " + e.what());
            break;  // stop safely at the first unexpected error
        }
        db_.finish_operation(op, "done");
        item.destination = to;
        item.status = PlanStatus::Moved;
        item.selected = false;
        ++result.moved;
        if (progress) progress(seen, total);
    }
    return result;
}

fs::path Organizer::undo(std::int64_t id) {
    const auto op = db_.operation(id);
    if (!op || op->status != "done") throw std::runtime_error("This operation cannot be undone");
    const auto target = unique_path(op->source);  // never overwrite
    move_file(op->destination, target);
    db_.finish_operation(id, "undone", "Restored to " + to_utf8(target));
    return target;
}

Result Organizer::undo_last() {
    Result result;
    for (const auto& op : db_.last_transaction()) {
        try {
            undo(op.id);
            ++result.moved;
        } catch (const std::exception& e) {
            result.errors.push_back(to_utf8(op.source.filename()) + ": " + e.what());
        }
    }
    return result;
}

std::vector<std::string> Organizer::recover() {
    std::vector<std::string> review;
    for (const auto& op : db_.operations_with_status("pending")) {
        std::error_code ec;
        const bool src = fs::exists(op.source, ec), dst = fs::exists(op.destination, ec);
        if (dst && !src) db_.finish_operation(op.id, "done", "Recovered");
        else if (src && !dst) db_.finish_operation(op.id, "failed", "Interrupted");
        else {
            db_.finish_operation(op.id, "review", "Check both paths manually");
            review.push_back(to_utf8(op.source) + " | " + to_utf8(op.destination));
        }
    }
    return review;
}
}  // namespace dex

# Architecture
    src/ui (Qt Widgets)  ->  dexcore (C++20, no Qt)  ->  SQLite
                                   |
                             platform/{windows,posix}

- `dexcore` has no Qt dependency, so it builds and tests anywhere.
- `posix` exists only for testing on non-Windows machines.
- One worker thread (`QThreadPool`, max 1). Navigation is disabled while it runs; cancel uses `std::stop_token` between files.
- One serialized SQLite connection (FULLMUTEX). Painting uses cached settings.
- Pages are created on demand and destroyed on leave. No timers; animations run only on events.
- Each move is journalled as `pending` before it starts. After a crash, ambiguous cases are marked `review` and nothing is deleted.
- Same volume: `MoveFileExW` without replace. Other volume: copy to a temporary file, flush, byte comparison, rename, delete source.
- Subcategories are rows in `categories` with a `parent` key. Services are folded into `Organizer` until there is a reason to split them.

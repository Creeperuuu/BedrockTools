#pragma once

// PC implementation of pl::input: a Win32 low-level mouse hook feeding the
// registered callbacks (same contract as the launcher's input bridge).

namespace pl::input {

struct MouseEvent {
    int button = 0; // 0 = left, 1 = right, 2 = middle
    bool isDown = false;
};

using MouseCallback = bool (*)(const MouseEvent&);
using MouseHandler = bool (*)(void* userData, const MouseEvent&);

// Register a handler; return true from the callback to consume the click.
void registerMouseCallback(MouseHandler handler, void* userData = nullptr);

template <typename Callback>
void registerMouseCallback(Callback callback) {
    static Callback stored = callback;
    registerMouseCallback(
        [](void*, const MouseEvent& event) -> bool { return stored(event); },
        nullptr
    );
}

} // namespace pl::input

#include <unistd.h>

#include <any>
#include <format>
#include <hyprutils/string/VarList2.hpp>
#include <sstream>

#include "src/SharedDefs.hpp"

#define private public
#include <hyprland/src/managers/PointerManager.hpp>
#include <hyprland/src/managers/input/InputManager.hpp>
#undef private

#include <hyprutils/string/VarList.hpp>
#include <hyprutils/utils/ScopeGuard.hpp>
using namespace Hyprutils::Utils;
using namespace Hyprutils::String;

#include "globals.hpp"

// Do NOT change this function.
APICALL EXPORT std::string PLUGIN_API_VERSION() {
    return HYPRLAND_API_VERSION;
}

class HyprAutoKeyboard: public IKeyboard {
  public:
    static SP<HyprAutoKeyboard> create() {
        auto kb = makeShared<HyprAutoKeyboard>();
        kb->m_self = kb;
        return kb;
    }

    virtual bool isVirtual() {
        return false;
    }

    virtual SP<Aquamarine::IKeyboard> aq() {
        return nullptr;
    }

    void sendKey(uint32_t key, bool pressed) {
        auto event = IKeyboard::SKeyEvent {
            .timeMs = sc<uint32_t>(Time::millis(Time::steadyNow())),
            .keycode = key,
            .state = pressed ? WL_KEYBOARD_KEY_STATE_PRESSED : WL_KEYBOARD_KEY_STATE_RELEASED,
        };
        updatePressed(event.keycode, pressed);
        m_keyboardEvents.key.emit(event);
    }

    void destroy() {
        m_events.destroy.emit();
    }
};

class HyprAutoMouse: public IPointer {
  public:
    static SP<HyprAutoMouse> create() {
        auto m = makeShared<HyprAutoMouse>();
        m->m_self = m;
        m->m_deviceName = "hyprautomation-mouse";
        m->m_hlName = "hyprautomation-mouse";
        return m;
    }

    virtual bool isVirtual() {
        return false;
    }

    virtual SP<Aquamarine::IPointer> aq() {
        return nullptr;
    }

    void destroy() {
        m_events.destroy.emit();
    }
};

SP<HyprAutoMouse> g_mouse;
SP<HyprAutoKeyboard> g_keyboard;

static SDispatchResult scroll(std::string in) {
    double by;
    try {
        by = std::stod(in);
    } catch (...) {
        return SDispatchResult {.success = false, .error = "invalid input"};
    }

    g_mouse->m_pointerEvents.axis.emit(IPointer::SAxisEvent {
        .delta = by,
        .deltaDiscrete = 120,
        .mouse = true,
    });

    return {};
}

static SDispatchResult button_pressed(std::string in) {
    CVarList2 data(std::move(in));

    uint32_t button;
    try {
        button = std::stoul(std::string {data[0]});
    } catch (...) {
        return {.success = false, .error = "invalid input"};
    }

    const bool down = std::find(
                          g_pInputManager->m_currentlyHeldButtons.begin(),
                          g_pInputManager->m_currentlyHeldButtons.end(),
                          button
                      )
        != g_pInputManager->m_currentlyHeldButtons.end();

    return SDispatchResult {
        .success = false,
        .error = down ? "1" : "0",
    };
}

static SDispatchResult cursor_pos(std::string in) {
    const auto pos = g_pInputManager->getMouseCoordsInternal();

    return SDispatchResult {
        .success = false,
        .error = std::format("{} {}", (int)pos.x, (int)pos.y),
    };
}

static SDispatchResult click(std::string in) {
    CVarList2 data(std::move(in));

    uint32_t button;
    bool pressed;
    try {
        button = std::stoul(std::string {data[0]});
        pressed = std::stoul(std::string {data[1]}) == 1;
    } catch (...) {
        return {.success = false, .error = "invalid input"};
    }

    g_mouse->m_pointerEvents.button.emit(IPointer::SButtonEvent {
        .timeMs = sc<uint32_t>(Time::millis(Time::steadyNow())),
        .button = button,
        .state = pressed ? WL_POINTER_BUTTON_STATE_PRESSED : WL_POINTER_BUTTON_STATE_RELEASED,
        .mouse = true,
    });

    return {};
}

static SDispatchResult keybind(std::string in) {
    CVarList2 data(std::move(in));
    // 0 = release, 1 = press
    bool press;
    // See src/devices/IKeyboard.hpp : eKeyboardModifiers for modifier bitmasks
    // 0 = none, eKeyboardModifiers is shifted to start at 1
    uint32_t modifier;
    // keycode
    uint32_t key;
    try {
        press = std::stoul(std::string {data[0]}) == 1;
        modifier = std::stoul(std::string {data[1]});
        key = std::stoul(std::string {data[2]}) - 8; // xkb offset
    } catch (...) {
        return {.success = false, .error = "invalid input"};
    }

    uint32_t modifierMask = 0;
    if (modifier > 0)
        modifierMask = 1 << (modifier - 1);
    g_pInputManager->m_lastMods = modifierMask;
    g_keyboard->sendKey(key, press);

    return {};
}

APICALL EXPORT PLUGIN_DESCRIPTION_INFO PLUGIN_INIT(HANDLE handle) {
    PHANDLE = handle;

    HyprlandAPI::addDispatcherV2(PHANDLE, "plugin:hyprautomation:scroll", scroll);
    HyprlandAPI::addDispatcherV2(PHANDLE, "plugin:hyprautomation:click", click);
    HyprlandAPI::addDispatcherV2(PHANDLE, "plugin:hyprautomation:keybind", keybind);
    HyprlandAPI::addDispatcherV2(PHANDLE, "plugin:hyprautomation:button_pressed", button_pressed);
    HyprlandAPI::addDispatcherV2(PHANDLE, "plugin:hyprautomation:cursor_pos", cursor_pos);

    g_mouse = HyprAutoMouse::create();
    g_pInputManager->newMouse(g_mouse);

    g_keyboard = HyprAutoKeyboard::create();
    g_pInputManager->newKeyboard(g_keyboard);

    return {"hyprautomation", "A Hyprland automation plugin.", "raybbian", "1.0"};
}

APICALL EXPORT void PLUGIN_EXIT() {
    g_mouse->destroy();
    g_mouse.reset();
    g_keyboard->destroy();
    g_keyboard.reset();
}

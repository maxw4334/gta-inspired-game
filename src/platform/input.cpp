#include "platform/input.h"
#include "platform/driving_input.h"
#include "render/ui.h"
#include <cstring>

static vec2 radialDeadzone(vec2 v, float dz = 0.15f) {
    float l = glm::length(v);
    if (l < dz) return vec2(0);
    float m = std::min(1.f, (l - dz) / (1.f - dz));
    return v / l * m;
}

void Input::init() {
    // Buttons for touch: centers in normalized coords; negative x means "from the right edge".
    footButtons = {
        {"JUMP",   {-0.09f, 0.78f}, 0.085f}, {"SPRINT", {-0.22f, 0.86f}, 0.075f},
        {"ENTER",  {-0.09f, 0.55f}, 0.07f},  {"CAM",    {-0.06f, 0.10f}, 0.05f},
        {"MAP",    {-0.15f, 0.10f}, 0.05f},  {"PAUSE",  {0.05f, 0.08f}, 0.045f},
        {"FIRE",   {-0.24f, 0.62f}, 0.085f}, {"AIM",    {-0.19f, 0.40f}, 0.06f},
        {"GUN",    {-0.33f, 0.88f}, 0.055f}, {"RELOAD", {-0.36f, 0.69f}, 0.06f},
        {"COVER",  {-0.31f, 0.46f}, 0.06f},
        {"OPT1",   {-0.50f, 0.66f}, 0.07f},  {"OPT2",   {-0.50f, 0.86f}, 0.07f},
    };
    carButtons = {
        {"GAS",    {-0.08f, 0.78f}, 0.10f},  {"BRAKE",  {-0.23f, 0.84f}, 0.08f},
        {"HBRAKE", {-0.10f, 0.52f}, 0.07f},  {"EXIT",   {-0.06f, 0.30f}, 0.055f},
        {"RADIO",  {-0.35f, 0.46f}, 0.057f},
        {"REAR",   {-0.21f, 0.42f}, 0.06f},
        {"HORN",   {-0.24f, 0.60f}, 0.055f}, {"CAM",    {-0.06f, 0.10f}, 0.05f},
        {"MAP",    {-0.15f, 0.10f}, 0.05f},  {"PAUSE",  {0.05f, 0.08f}, 0.045f},
        {"OPT1",   {-0.50f, 0.48f}, 0.07f},  {"OPT2",   {-0.50f, 0.68f}, 0.07f},
    };
    planeButtons = {
        {"POWER",  {-0.08f, 0.78f}, 0.10f},  {"SLOW",   {-0.23f, 0.84f}, 0.08f},
        {"YAW L",  {-0.24f, 0.60f}, 0.06f},  {"YAW R",  {-0.11f, 0.54f}, 0.06f},
        {"GEAR",   {-0.19f, 0.38f}, 0.055f}, {"EXIT",   {-0.06f, 0.30f}, 0.055f},
        {"REAR",   {-0.35f, 0.46f}, 0.05f},
        {"CAM",    {-0.06f, 0.10f}, 0.05f},  {"MAP",    {-0.15f, 0.10f}, 0.05f},  {"PAUSE",  {0.05f, 0.08f}, 0.045f},
    };
#ifdef SDL_PLATFORM_ANDROID
    touchEnabled = true;
    lastDevice = InputDevice::Touch;
#endif
}

void Input::setRelativeMouse(SDL_Window* w, bool on) {
#ifndef SDL_PLATFORM_ANDROID
    if (handsOff) on = false;
    SDL_SetWindowRelativeMouseMode(w, on);
    relativeMouse = on;
#endif
}

vec2 Input::buttonPos(const TouchButton& b, float w, float h) const {
    float x = b.center.x < 0 ? w + b.center.x * h * 1.6f : b.center.x * h * 1.6f;
    return {x, b.center.y * h};
}

// The two buttons for whatever is on offer: null for any other button, else what it says (empty: not there now).
const std::string* Input::optionOf(const TouchButton& b) const { return !strcmp(b.label, "OPT1") ? &choices[0] : !strcmp(b.label, "OPT2") ? &choices[1] : nullptr; }

TouchButton* Input::findButton(const char* label) {
    for (auto& b : buttons()) if (!strcmp(b.label, label)) return &b;
    return nullptr;
}

void Input::clearTouch() {
    stickActive = lookActive = touchAim = tapped = false;
    touchLookDelta = vec2(0);
    for (auto* list : {&footButtons, &carButtons, &planeButtons})
        for (auto& b : *list) b.held = b.pressed = false;
}

void Input::setTouchContext(TouchContext c) {
    if (touchCtx != c) clearTouch();
    touchCtx = c;
}

void Input::beginFrame() {
    // Retain a down edge even if its matching release arrives before finalize.
    memset(keyEdges, 0, sizeof(keyEdges));
    memset(padEdges, 0, sizeof(padEdges));
    mouseDelta = vec2(0);
    touchLookDelta = vec2(0);
    mouseClicked = false; tapped = false; wheel = 0;
    for (auto* list : {&footButtons, &carButtons, &planeButtons}) for (auto& b : *list) b.pressed = false;
}

void Input::handleEvent(const SDL_Event& e, int sw, int sh) {
    switch (e.type) {
    case SDL_EVENT_WINDOW_FOCUS_LOST:
    case SDL_EVENT_WILL_ENTER_BACKGROUND:
        consoleOpen = false; consoleLine.clear(); consoleCommand.clear();
        memset(keys, 0, sizeof(keys));
        memset(padBtn, 0, sizeof(padBtn));
        mouseL = mouseR = prevFire = false;
        menuStickCooldown = 0;
        clearTouch();
        beginFrame();
        a = Actions{};
        break;
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        if (e.key.scancode < SDL_SCANCODE_COUNT) {
            auto k = e.key.scancode;
            bool down = e.type == SDL_EVENT_KEY_DOWN;
            if (down && !e.key.repeat && k == SDL_SCANCODE_F5) {
                consoleOpen = !consoleOpen;
                consoleLine.clear();
                memset(keys, 0, sizeof(keys));
                memset(keyEdges, 0, sizeof(keyEdges));
                break;
            }
            if (down && !e.key.repeat && k == SDL_SCANCODE_F6 && !consoleOpen) { devPressed = true; break; }
            // Small ASCII command set. Keep pad events flowing and ignore repeats after closing.
            if (consoleOpen && down) {
                if (k == SDL_SCANCODE_BACKSPACE) {
                    if (!consoleLine.empty()) consoleLine.pop_back();
                } else if (!e.key.repeat) {
                    if (k == SDL_SCANCODE_RETURN || k == SDL_SCANCODE_KP_ENTER) {
                        consoleCommand = consoleLine;
                        consoleLine.clear();
                        consoleOpen = false;
                    } else if (k == SDL_SCANCODE_ESCAPE) {
                        consoleOpen = false;
                        consoleLine.clear();
                    } else if (consoleLine.size() < 32) {
                        auto ch = e.key.key;
                        if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
                        if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '.' || ch == ' ')
                            consoleLine += static_cast<char>(ch);
                    }
                }
                break;
            }
            if (down && e.key.repeat && !keys[k]) break;
            if (down && !e.key.repeat && !keys[k]) keyEdges[k] = true;
            keys[k] = down;
        }
        if (e.type == SDL_EVENT_KEY_DOWN) lastDevice = InputDevice::KeyboardMouse;
        break;
    case SDL_EVENT_MOUSE_MOTION:
        if (e.motion.which == SDL_TOUCH_MOUSEID) break;
        if (relativeMouse) mouseDelta += vec2(e.motion.xrel, e.motion.yrel);
        mousePos = vec2(e.motion.x, e.motion.y);
        if (std::fabs(e.motion.xrel) + std::fabs(e.motion.yrel) > 2) lastDevice = InputDevice::KeyboardMouse;
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (e.button.which == SDL_TOUCH_MOUSEID) break;
        if (e.button.button == SDL_BUTTON_LEFT) mouseL = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
        if (e.button.button == SDL_BUTTON_LEFT && e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
            mouseClicked = true;
            float sx = 1, sy = 1; SDL_Window* win = SDL_GetWindowFromID(e.button.windowID);
            if (win) { int ww, wh, pw, ph; SDL_GetWindowSize(win, &ww, &wh); SDL_GetWindowSizeInPixels(win, &pw, &ph); if (ww > 0 && wh > 0) { sx = (float)pw / ww; sy = (float)ph / wh; } }
            mousePos = vec2(e.button.x * sx, e.button.y * sy);
        }
        if (e.button.button == SDL_BUTTON_RIGHT) mouseR = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
        lastDevice = InputDevice::KeyboardMouse;
        break;
    case SDL_EVENT_MOUSE_WHEEL:
        wheel += e.wheel.y;
        lastDevice = InputDevice::KeyboardMouse;
        break;
    case SDL_EVENT_GAMEPAD_ADDED:
        if (!pad) {
            pad = SDL_OpenGamepad(e.gdevice.which);
            if (pad) { gamepadName = SDL_GetGamepadName(pad) ? SDL_GetGamepadName(pad) : "Gamepad"; LOGI("Gamepad connected: %s", gamepadName.c_str()); }
        }
        break;
    case SDL_EVENT_GAMEPAD_REMOVED:
        if (pad && SDL_GetGamepadID(pad) == e.gdevice.which) {
            SDL_CloseGamepad(pad); pad = nullptr;
            memset(padBtn, 0, sizeof(padBtn));
            memset(padEdges, 0, sizeof(padEdges));
            gamepadName.clear();
            lastDevice = touchEnabled ? InputDevice::Touch : InputDevice::KeyboardMouse;
        }
        break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
        if (!pad || SDL_GetGamepadID(pad) != e.gbutton.which) break;
        if (e.gbutton.button < SDL_GAMEPAD_BUTTON_COUNT) {
            auto b = e.gbutton.button;
            bool down = e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
            if (down && !padBtn[b]) padEdges[b] = true;
            padBtn[b] = down;
        }
        lastDevice = InputDevice::Gamepad;
        break;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        if (!pad || SDL_GetGamepadID(pad) != e.gaxis.which) break;
        if (std::fabs(e.gaxis.value / 32767.f) > 0.3f) lastDevice = InputDevice::Gamepad;
        break;
    case SDL_EVENT_FINGER_DOWN: {
        touchEnabled = true; lastDevice = InputDevice::Touch;
        touchHeight = float(std::max(1, sh));
        vec2 p(e.tfinger.x * sw, e.tfinger.y * sh);
        tapped = true; tapPos = p;
        if (touchCtx == TouchContext::Menu) {
            // only the pause button stays active while a menu is up
            for (auto& b : footButtons) if (!strcmp(b.label, "PAUSE") && glm::length(p - buttonPos(b, (float)sw, (float)sh)) < b.radius * sh * 1.25f) { b.pressed = true; }
            return;
        }
        for (auto& b : buttons()) {
            if (const std::string* o = optionOf(b); o && o->empty()) continue;
            vec2 c = buttonPos(b, (float)sw, (float)sh);
            if (glm::length(p - c) < b.radius * sh * 1.25f && !b.held) { b.held = true; b.pressed = true; b.finger = e.tfinger.fingerID; b.last = p; b.looks = false; return; }
        }
        if (p.x < sw * 0.42f && !stickActive) { stickActive = true; stickFinger = e.tfinger.fingerID; stickOrigin = stickPos = p; }
        else if (!lookActive) { lookActive = true; lookFinger = e.tfinger.fingerID; lookLast = p; }
        break;
    }
    case SDL_EVENT_FINGER_MOTION: {
        touchHeight = float(std::max(1, sh));
        vec2 p(e.tfinger.x * sw, e.tfinger.y * sh);
        if (stickActive && e.tfinger.fingerID == stickFinger) {
            stickPos = p;
            float maxR = sh * 0.12f;
            vec2 d = stickPos - stickOrigin;
            // floating stick: drag the origin along if the thumb goes far past the rim
            if (glm::length(d) > maxR * 1.3f) stickOrigin = stickPos - glm::normalize(d) * maxR * 1.3f;
        }
        if (lookActive && e.tfinger.fingerID == lookFinger) { touchLookDelta += p - lookLast; lookLast = p; }
        if (touchCtx == TouchContext::OnFoot) for (auto& b : footButtons) if (b.held && b.finger == e.tfinger.fingerID) {
            if (!b.looks && glm::length(p - b.last) > sh * 0.018f) { b.looks = true; b.last = p; } // a press is never quite still
            if (b.looks) { touchLookDelta += p - b.last; b.last = p; }
        }
        break;
    }
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED:
        if (stickActive && e.tfinger.fingerID == stickFinger) stickActive = false;
        if (lookActive && e.tfinger.fingerID == lookFinger) lookActive = false;
        for (auto* list : {&footButtons, &carButtons, &planeButtons}) for (auto& b : *list) if (b.held && b.finger == e.tfinger.fingerID) b.held = false;
        break;
    default: break;
    }
}

void Input::finalize(float dt) {
    Actions n;
    // Keyboard / mouse
    vec2 km(0);
    if (keys[SDL_SCANCODE_W] || keys[SDL_SCANCODE_UP]) km.y += 1;
    if (keys[SDL_SCANCODE_S] || keys[SDL_SCANCODE_DOWN]) km.y -= 1;
    const float keysSteer = driving_input::keyboardSteer(
        keys[SDL_SCANCODE_A] || keys[SDL_SCANCODE_LEFT],
        keys[SDL_SCANCODE_D] || keys[SDL_SCANCODE_RIGHT]);
    km.x = keysSteer;
    if (glm::length(km) > 1) km = glm::normalize(km);
    n.move = km;
    n.throttle = km.y > 0 ? 1.f : 0.f;
    n.brake = km.y < 0 ? 1.f : 0.f;
    n.steer = keysSteer; // full lock is available while accelerating or braking
    n.sprint = keys[SDL_SCANCODE_LSHIFT];
    n.handbrake = keys[SDL_SCANCODE_SPACE];
    n.horn = keys[SDL_SCANCODE_H];
    bool driving = touchCtx == TouchContext::Vehicle;
    n.radioPressed = driving && pressedKey(SDL_SCANCODE_J); n.radioHeld = keys[SDL_SCANCODE_J]; // on foot: the card of the car beside him
    n.lookBehind = driving && keys[SDL_SCANCODE_C];
    n.signalLeft = driving && pressedKey(SDL_SCANCODE_Z); n.signalRight = driving && pressedKey(SDL_SCANCODE_X);
    n.fire = mouseL || mouseClicked; n.aim = mouseR; if (driving) { n.leanOut = mouseR; n.leanFire = mouseL || mouseClicked; n.leanFirePressed = mouseClicked; }
    n.jumpPressed = pressedKey(SDL_SCANCODE_SPACE);
    n.enterExitPressed = pressedKey(SDL_SCANCODE_F) || pressedKey(SDL_SCANCODE_E) || pressedKey(SDL_SCANCODE_RETURN);
    n.cameraPressed = pressedKey(SDL_SCANCODE_V); n.cineNext = driving && pressedKey(SDL_SCANCODE_C);
    n.pausePressed = pressedKey(SDL_SCANCODE_ESCAPE) || pressedKey(SDL_SCANCODE_P);
    // Tab, LB and the GUN button: a tap does what it always did, held down they open the loadout wheel (on foot)
    static float tabFor = 0, lbFor = 0, gunFor = 0; auto heldOr = [&](bool down, float& t) { const bool tap = !down && t > 0 && t < 0.17f; t = down ? t + dt : 0.f; if (down && t >= 0.17f) n.wheelHeld = true; return tap; };
    n.mapPressed = pressedKey(SDL_SCANCODE_M) || (driving || mapOpen ? pressedKey(SDL_SCANCODE_TAB) : heldOr(keys[SDL_SCANCODE_TAB], tabFor)); if (driving || mapOpen) tabFor = 1;
    n.quickUse = pressedKey(SDL_SCANCODE_7) ? 1 : pressedKey(SDL_SCANCODE_8) ? 2 : 0; n.wheelTab = n.wheelHeld && pressedKey(SDL_SCANCODE_Q);
    n.fpsTogglePressed = pressedKey(SDL_SCANCODE_F3);
    n.timeSkip = keys[SDL_SCANCODE_T];
    n.resetVehiclePressed = pressedKey(SDL_SCANCODE_R);
    n.lookDelta = mouseDelta * mouseSensitivity;
    n.weaponNext = wheel < -0.1f;
    n.weaponPrev = wheel > 0.1f;
    n.reloadPressed = pressedKey(SDL_SCANCODE_R);
    n.coverPressed = !driving && pressedKey(SDL_SCANCODE_Q);
    const bool offered = !choices[0].empty() || !choices[1].empty();
    n.choiceA = !choices[0].empty() && pressedKey(SDL_SCANCODE_G); n.choiceB = !choices[1].empty() && pressedKey(SDL_SCANCODE_B);
    for (int i = 0; i < 6; i++) if (pressedKey((SDL_Scancode)(SDL_SCANCODE_1 + i))) n.weaponSlot = i;

    // debug: a pad that is not there. "second:what:how long:how far,..." with what = a button by SDL's number, or lt, rt, lx, ly
    if (static const char* plan = getenv("BK_PAD"); plan) {
        static SDL_Joystick* fake = nullptr; static int frame = 0;
        if (!fake) { SDL_VirtualJoystickDesc d; SDL_INIT_INTERFACE(&d); d.type = SDL_JOYSTICK_TYPE_GAMEPAD; d.naxes = SDL_GAMEPAD_AXIS_COUNT; d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT; d.name = getenv("BK_PADNAME") ? getenv("BK_PADNAME") : "Test pad"; fake = SDL_OpenJoystick(SDL_AttachVirtualJoystick(&d)); }
        const float t = frame++ / 60.f; float axis[SDL_GAMEPAD_AXIS_COUNT] = {0, 0, 0, 0, -1, -1}; bool button[SDL_GAMEPAD_BUTTON_COUNT] = {};
        for (const char* q = plan; q && *q; q = strchr(q, ','), q = q ? q + 1 : q) { float at = 0, dur = 0, much = 1; char what[8] = ""; if (sscanf(q, "%f:%7[^:]:%f:%f", &at, what, &dur, &much) < 3 || t < at || t >= at + dur) continue;
            const std::string w = what; if (w == "lt") axis[4] = much * 2 - 1; else if (w == "rt") axis[5] = much * 2 - 1; else if (w == "lx") axis[0] = much; else if (w == "ly") axis[1] = much; else if (const int b = atoi(what); b >= 0 && b < SDL_GAMEPAD_BUTTON_COUNT) button[b] = true; }
        if (fake) { for (int k = 0; k < SDL_GAMEPAD_AXIS_COUNT; k++) SDL_SetJoystickVirtualAxis(fake, k, (Sint16)(axis[k] * 32767)); for (int k = 0; k < SDL_GAMEPAD_BUTTON_COUNT; k++) SDL_SetJoystickVirtualButton(fake, k, button[k]); }
    }
    // Gamepad (XInput layout: A jump/handbrake, X sprint, Y enter/exit, View camera, Start pause)
    if (pad) {
        auto ax = [&](SDL_GamepadAxis a) { return SDL_GetGamepadAxis(pad, a) / 32767.f; };
        vec2 ls = radialDeadzone(vec2(ax(SDL_GAMEPAD_AXIS_LEFTX), -ax(SDL_GAMEPAD_AXIS_LEFTY)));
        vec2 rs = radialDeadzone(vec2(ax(SDL_GAMEPAD_AXIS_RIGHTX), ax(SDL_GAMEPAD_AXIS_RIGHTY)));
        const float triggerDead = driving ? 0.03f : 0.05f;
        float rt = driving_input::trigger(ax(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER), triggerDead);
        float lt = driving_input::trigger(ax(SDL_GAMEPAD_AXIS_LEFT_TRIGGER), triggerDead);
        if (glm::length(ls) > glm::length(n.move)) n.move = ls;
        const float padSteer = driving ? driving_input::stick(ax(SDL_GAMEPAD_AXIS_LEFTX)) : ls.x;
        if (std::fabs(padSteer) > std::fabs(n.steer)) n.steer = padSteer;
        n.lookStick = rs;
        n.throttle = std::max(n.throttle, rt);
        n.brake = std::max(n.brake, lt);
        n.aim = n.aim || lt > 0.4f;
        n.fire = n.fire || rt > 0.4f;
        n.sprint = n.sprint || padBtn[SDL_GAMEPAD_BUTTON_WEST] || padBtn[SDL_GAMEPAD_BUTTON_LEFT_STICK];
        if (mapOpen) southTaken = true; else if (!padBtn[SDL_GAMEPAD_BUTTON_SOUTH]) southTaken = false; // on the map this button picks a place, and stays off the brake until let go
        n.handbrake = n.handbrake || (padBtn[SDL_GAMEPAD_BUTTON_SOUTH] && !southTaken) || (padBtn[SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER] && !(driving && padBtn[SDL_GAMEPAD_BUTTON_LEFT_SHOULDER])); // with a gun out of the window that one is its trigger
        n.horn = n.horn || padBtn[SDL_GAMEPAD_BUTTON_LEFT_STICK];
        n.jumpPressed = n.jumpPressed || pressedPad(SDL_GAMEPAD_BUTTON_SOUTH);
        n.enterExitPressed = n.enterExitPressed || pressedPad(SDL_GAMEPAD_BUTTON_NORTH);
        n.cameraPressed = n.cameraPressed || pressedPad(SDL_GAMEPAD_BUTTON_BACK); if (!driving) rearHeld = false; else if (pressedPad(SDL_GAMEPAD_BUTTON_RIGHT_STICK)) rearHeld = !rearHeld; n.cineNext |= driving && pressedPad(SDL_GAMEPAD_BUTTON_RIGHT_STICK);
        n.pausePressed = n.pausePressed || pressedPad(SDL_GAMEPAD_BUTTON_START);
        n.mapPressed = n.mapPressed || pressedPad(SDL_GAMEPAD_BUTTON_DPAD_DOWN) || pressedPad(SDL_GAMEPAD_BUTTON_TOUCHPAD);
        if (offered) { n.choiceA |= !choices[0].empty() && pressedPad(SDL_GAMEPAD_BUTTON_DPAD_RIGHT); n.choiceB |= !choices[1].empty() && pressedPad(SDL_GAMEPAD_BUTTON_DPAD_LEFT); }
        else if (driving) { n.signalLeft |= pressedPad(SDL_GAMEPAD_BUTTON_DPAD_LEFT); n.signalRight |= pressedPad(SDL_GAMEPAD_BUTTON_DPAD_RIGHT); }
        else n.timeSkip = n.timeSkip || padBtn[SDL_GAMEPAD_BUTTON_DPAD_RIGHT];
        n.resetVehiclePressed = n.resetVehiclePressed || pressedPad(SDL_GAMEPAD_BUTTON_DPAD_UP);
        n.fpsTogglePressed = n.fpsTogglePressed || (!driving && !offered && pressedPad(SDL_GAMEPAD_BUTTON_DPAD_LEFT));
        n.coverPressed |= !driving && pressedPad(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
        if (driving) { n.lookBehind |= rearHeld; n.leanOut |= padBtn[SDL_GAMEPAD_BUTTON_LEFT_SHOULDER]; if (n.leanOut) { n.leanFire |= padBtn[SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER]; n.leanFirePressed |= pressedPad(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER); } }
        else { n.weaponPrev |= heldOr(padBtn[SDL_GAMEPAD_BUTTON_LEFT_SHOULDER], lbFor); if (lbFor >= 0.17f) { n.wheelTab |= pressedPad(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER); n.wheelNext |= pressedPad(SDL_GAMEPAD_BUTTON_DPAD_RIGHT); n.wheelPrev |= pressedPad(SDL_GAMEPAD_BUTTON_DPAD_LEFT); if (pressedPad(SDL_GAMEPAD_BUTTON_WEST)) n.quickUse = 1; if (pressedPad(SDL_GAMEPAD_BUTTON_NORTH)) n.quickUse = 2; } } if (driving) lbFor = 1; // let go first
        n.radioHeld |= !mapOpen && padBtn[SDL_GAMEPAD_BUTTON_EAST];
        if (driving) n.radioPressed |= !mapOpen && pressedPad(SDL_GAMEPAD_BUTTON_EAST); // on the map this button goes back
        else n.reloadPressed |= pressedPad(SDL_GAMEPAD_BUTTON_EAST);
    }

    // Touch
    bool touchShot = false;
    if (touchEnabled) {
        if (stickActive) {
            float maxR = touchHeight * 0.12f;
            vec2 d = (stickPos - stickOrigin) / maxR;
            if (glm::length(d) > 1) d = glm::normalize(d);
            vec2 mv(d.x, -d.y);
            mv = radialDeadzone(mv, 0.08f);
            if (touchCtx == TouchContext::OnFoot) { // a slow walk near the middle, a jog from two thirds out
                const float l = glm::length(mv); if (l > 1e-3f) mv *= std::min(1.f, l * 1.5f) / l;
            }
            n.move = mv;
            if (touchCtx == TouchContext::Vehicle)
                n.steer = driving_input::stick((stickPos.x - stickOrigin.x) / maxR);
            // pushing the stick to the outer rim sprints
            if (touchCtx == TouchContext::OnFoot && glm::length(stickPos - stickOrigin) > maxR * 1.12f) n.sprint = true;
        }
        n.lookDelta += touchLookDelta * (0.0045f * 1080.f / touchHeight);
        auto held = [&](const char* l) { auto* b = findButton(l); return b && b->held; };
        auto pr = [&](const char* l) { auto* b = findButton(l); return b && b->pressed; };
        n.choiceA |= !choices[0].empty() && pr("OPT1"); n.choiceB |= !choices[1].empty() && pr("OPT2");
        if (touchCtx == TouchContext::OnFoot) {
            n.jumpPressed |= pr("JUMP");
            n.sprint |= held("SPRINT");
            n.enterExitPressed |= pr("ENTER");
            touchShot = pr("FIRE");
            n.fire |= held("FIRE") || touchShot;
            n.reloadPressed |= pr("RELOAD");
            n.coverPressed |= pr("COVER");
            if (pr("AIM")) touchAim = !touchAim;
            n.aim |= touchAim;
            n.weaponNext |= heldOr(held("GUN"), gunFor);
        } else if (touchCtx == TouchContext::Vehicle) {
            if (flying) { if (held("POWER")) n.throttle = 1; if (held("SLOW")) n.brake = 1; n.rudder += (held("YAW R") ? 1.f : 0.f) - (held("YAW L") ? 1.f : 0.f); n.gearPressed |= pr("GEAR"); if (stickActive) { n.flyPitch = -n.move.y; n.flyRoll = n.move.x; } }
            if (held("GAS")) n.throttle = 1;
            if (held("BRAKE")) n.brake = 1;
            n.handbrake |= held("HBRAKE");
            n.horn |= held("HORN");
            n.lookBehind |= held("REAR");
            n.radioPressed |= pr("RADIO"); n.radioHeld |= held("RADIO");
            n.enterExitPressed |= pr("EXIT");
        }
        n.cameraPressed |= pr("CAM");
        n.mapPressed |= pr("MAP");
        n.pausePressed |= pr("PAUSE");
    }

    if (flying && touchCtx == TouchContext::Vehicle) { // the same keys and buttons, another meaning
        const bool typing = consoleOpen; auto k = [&](SDL_Scancode c) { return !typing && keys[c] ? 1.f : 0.f; };
        n.flyPitch += k(SDL_SCANCODE_DOWN) - k(SDL_SCANCODE_UP) + k(SDL_SCANCODE_KP_5) - k(SDL_SCANCODE_KP_8); n.flyRoll += k(SDL_SCANCODE_D) - k(SDL_SCANCODE_A) + k(SDL_SCANCODE_RIGHT) - k(SDL_SCANCODE_LEFT) + k(SDL_SCANCODE_KP_6) - k(SDL_SCANCODE_KP_4); n.rudder += k(SDL_SCANCODE_E) - k(SDL_SCANCODE_Q);
        if (lastDevice == InputDevice::KeyboardMouse) { n.throttle = k(SDL_SCANCODE_W); n.brake = k(SDL_SCANCODE_S); n.enterExitPressed = pressedKey(SDL_SCANCODE_F) || pressedKey(SDL_SCANCODE_RETURN); }
        n.gearPressed |= pressedKey(SDL_SCANCODE_G);
        if (pad) { const vec2 st = radialDeadzone(vec2(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX), SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY)) / 32767.f); n.flyRoll += st.x; n.flyPitch += st.y; n.rudder += (padBtn[SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER] ? 1.f : 0.f) - (padBtn[SDL_GAMEPAD_BUTTON_LEFT_SHOULDER] ? 1.f : 0.f); n.gearPressed |= pressedPad(SDL_GAMEPAD_BUTTON_LEFT_STICK); }
        n.flyPitch = clampf(n.flyPitch, -1.f, 1.f); n.flyRoll = clampf(n.flyRoll, -1.f, 1.f); n.rudder = clampf(n.rudder, -1.f, 1.f);
        n.leanOut = n.leanFire = n.leanFirePressed = n.horn = n.handbrake = n.signalLeft = n.signalRight = n.resetVehiclePressed = n.fire = n.aim = n.choiceA = n.choiceB = n.cineNext = false;
    }

    // menu navigation
    n.tabPrev = pressedKey(SDL_SCANCODE_Q) || pressedPad(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER); n.tabNext = pressedKey(SDL_SCANCODE_E) || pressedPad(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
    n.menuUp = pressedKey(SDL_SCANCODE_UP) || pressedKey(SDL_SCANCODE_W) || pressedPad(SDL_GAMEPAD_BUTTON_DPAD_UP);
    n.menuDown = pressedKey(SDL_SCANCODE_DOWN) || pressedKey(SDL_SCANCODE_S) || pressedPad(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
    n.menuLeft = pressedKey(SDL_SCANCODE_LEFT) || pressedKey(SDL_SCANCODE_A) || pressedPad(SDL_GAMEPAD_BUTTON_DPAD_LEFT);
    n.menuRight = pressedKey(SDL_SCANCODE_RIGHT) || pressedKey(SDL_SCANCODE_D) || pressedPad(SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
    menuStickCooldown -= dt;
    if (pad && menuStickCooldown <= 0) {
        float lx = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX) / 32767.f;
        if (lx < -0.6f) { n.menuLeft = true; menuStickCooldown = 0.25f; }
        if (lx > 0.6f) { n.menuRight = true; menuStickCooldown = 0.25f; }
        float ly = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY) / 32767.f;
        if (ly < -0.6f) { n.menuUp = true; menuStickCooldown = 0.25f; }
        if (ly > 0.6f) { n.menuDown = true; menuStickCooldown = 0.25f; }
    }
    n.confirm = pressedKey(SDL_SCANCODE_RETURN) || pressedKey(SDL_SCANCODE_SPACE) || pressedPad(SDL_GAMEPAD_BUTTON_SOUTH);
    n.back = pressedKey(SDL_SCANCODE_ESCAPE) || pressedPad(SDL_GAMEPAD_BUTTON_EAST);
    if (mouseClicked && !relativeMouse) { n.pointerPressed = true; n.pointerPos = mousePos; }
    if (tapped) { n.pointerPressed = true; n.pointerPos = tapPos; }
    if (touchCtx == TouchContext::Menu) {
        for (auto& b : footButtons) if (!strcmp(b.label, "PAUSE") && b.pressed) n.pausePressed = true;
    }
    n.anyPressed = n.jumpPressed || n.enterExitPressed || n.pausePressed || pressedKey(SDL_SCANCODE_RETURN) || pressedPad(SDL_GAMEPAD_BUTTON_SOUTH) || pressedPad(SDL_GAMEPAD_BUTTON_START);
    n.firePressed = mouseClicked || touchShot || (n.fire && !prevFire);
    prevFire = n.fire;
    (void)dt;
    a = n;
}

void Input::rumble(float low, float high, int ms) {
    if (pad) SDL_RumbleGamepad(pad, (Uint16)(saturate(low) * 65535), (Uint16)(saturate(high) * 65535), ms);
}

void Input::drawTouchOverlay(float w, float h) {
    if (!touchEnabled || lastDevice != InputDevice::Touch || touchCtx == TouchContext::Menu) return;
    float stickR = h * 0.12f;
    if (stickActive) {
        ui::circle(stickOrigin.x, stickOrigin.y, stickR, vec4(0, 0, 0, 0.25f));
        ui::ring(stickOrigin.x, stickOrigin.y, stickR, vec4(1, 1, 1, 0.35f));
        vec2 d = stickPos - stickOrigin;
        if (touchCtx == TouchContext::Vehicle && !flying) d = vec2(clampf(d.x, -stickR, stickR), 0);
        else if (glm::length(d) > stickR) d = glm::normalize(d) * stickR;
        ui::circle(stickOrigin.x + d.x, stickOrigin.y + d.y, stickR * 0.42f, vec4(1, 1, 1, 0.45f));
    } else {
        vec2 c(h * 0.26f, h * 0.74f);
        ui::ring(c.x, c.y, stickR, vec4(1, 1, 1, 0.18f));
        ui::circle(c.x, c.y, stickR * 0.42f, vec4(1, 1, 1, 0.15f));
    }
    for (auto& b : buttons()) {
        const std::string* o = optionOf(b); if (o && o->empty()) continue;
        vec2 c = buttonPos(b, w, h);
        float r = b.radius * h;
        ui::circle(c.x, c.y, r, b.held ? vec4(1, 1, 1, 0.35f) : vec4(0, 0, 0, 0.3f));
        ui::ring(c.x, c.y, r, vec4(1, 1, 1, 0.5f));
        if (o) { ui::text(c.x, c.y - r * 0.15f, o->c_str(), r * std::min(0.32f, 2.6f / std::max<size_t>(o->size(), 1)), vec4(1, 0.93f, 0.75f, 1), 1, false); continue; }
        ui::text(c.x, c.y - r * 0.18f, b.label, r * 0.32f, vec4(1, 1, 1, 0.85f), 1, false);
    }
}

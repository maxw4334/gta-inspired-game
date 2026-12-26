// Link with platform/input.cpp and the game's SDL3, UI and logging dependencies.
#include "platform/input.h"
#include <cassert>
#include <cmath>

static float swipe(int h) {
    Input input;
    input.init();
    input.beginFrame();
    SDL_Event e{};
    e.type = SDL_EVENT_FINGER_DOWN;
    e.tfinger.fingerID = 1;
    e.tfinger.x = 0.5f;
    e.tfinger.y = 0.5f;
    input.handleEvent(e, h * 2, h);
    e.type = SDL_EVENT_FINGER_MOTION;
    e.tfinger.x += 0.1f;
    input.handleEvent(e, h * 2, h);
    input.finalize(1.f/60);
    return input.a.lookDelta.x;
}

int main() {
    Input in;
    in.init();
    auto frame = [&] { in.finalize(1.f / 60); };
    auto send = [&](SDL_Event e) { in.handleEvent(e, 2160, 1080); };
    auto finger = [&](float right, float y, bool release) {
        SDL_Event e{};
        e.type = SDL_EVENT_FINGER_DOWN;
        e.tfinger.fingerID = 2;
        e.tfinger.x = 1.f - right * 0.8f;
        e.tfinger.y = y;
        send(e);
        if (release) { e.type = SDL_EVENT_FINGER_UP; send(e); }
    };
    for (int i = 0; i < 2; ++i) {
        in.beginFrame();
        finger(.24f, .62f, true);
        frame();
        assert(in.a.fire && in.a.firePressed);
    }
    in.beginFrame(); frame();
    assert(!in.a.fire && !in.a.firePressed);
    in.beginFrame(); finger(.36f, .69f, true); frame();
    assert(in.a.reloadPressed && !in.a.fire);
    in.beginFrame(); finger(.19f, .40f, true); frame();
    assert(in.a.aim);
    in.setTouchContext(TouchContext::Vehicle);
    in.beginFrame(); finger(.08f, .78f, false); frame();
    assert(in.a.throttle == 1 && !in.a.aim);
    SDL_Event e{};
    e.type = SDL_EVENT_WILL_ENTER_BACKGROUND; send(e); frame();
    assert(in.a.throttle == 0);
    in.beginFrame();
    finger(.08f, .78f, false);
    e = {}; e.type = SDL_EVENT_FINGER_DOWN; e.tfinger.fingerID = 3;
    e.tfinger.x = 1.f - .21f * .8f; e.tfinger.y = .42f;
    send(e); frame();
    assert(in.a.lookBehind && in.a.throttle == 1);
    in.beginFrame(); e.type = SDL_EVENT_FINGER_UP; send(e); frame();
    assert(!in.a.lookBehind && in.a.throttle == 1);
    in.beginFrame(); e = {}; e.type = SDL_EVENT_KEY_DOWN; e.key.scancode = SDL_SCANCODE_C;
    send(e); frame(); assert(in.a.lookBehind);
    in.beginFrame(); frame(); assert(in.a.lookBehind);
    e.type = SDL_EVENT_KEY_UP; send(e); frame(); assert(!in.a.lookBehind);
    in.setTouchContext(TouchContext::OnFoot);
    in.beginFrame(); frame();
    assert(!in.a.aim);
    e = {}; e.type = SDL_EVENT_KEY_DOWN; e.key.scancode = SDL_SCANCODE_F; send(e);
    e.type = SDL_EVENT_KEY_UP; send(e); frame();
    assert(in.a.enterExitPressed);
    in.beginFrame(); frame(); assert(!in.a.enterExitPressed);
    e = {}; e.type = SDL_EVENT_MOUSE_BUTTON_DOWN; e.button.button = SDL_BUTTON_LEFT; send(e);
    e.type = SDL_EVENT_MOUSE_BUTTON_UP; send(e); frame();
    assert(in.a.firePressed);
    e = {}; e.type = SDL_EVENT_WINDOW_FOCUS_LOST; send(e); frame();
    assert(!in.a.fire && !in.a.firePressed);
    { // a simulated pad: A picks a place on the map without braking, even while it is held after the map has closed
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
        SDL_InitSubSystem(SDL_INIT_GAMEPAD);
        SDL_VirtualJoystickDesc d; SDL_INIT_INTERFACE(&d);
        d.type = SDL_JOYSTICK_TYPE_GAMEPAD; d.naxes = SDL_GAMEPAD_AXIS_COUNT; d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        SDL_JoystickID id = SDL_AttachVirtualJoystick(&d);
        SDL_Joystick* j = SDL_OpenJoystick(id);
        assert(j);
        auto step = [&](SDL_GamepadButton b, bool down) {
            SDL_SetJoystickVirtualButton(j, b, down); SDL_UpdateJoysticks();
            in.beginFrame(); SDL_Event ev; while (SDL_PollEvent(&ev)) send(ev); frame();
        };
        const auto A = SDL_GAMEPAD_BUTTON_SOUTH, RB = SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER;
        step(A, false); step(A, true); assert(in.a.handbrake);          // driving: A brakes
        step(A, false); assert(!in.a.handbrake);
        in.mapOpen = true; step(A, false);
        step(A, true); assert(in.a.confirm && !in.a.handbrake);         // on the map: only picks
        step(RB, true); assert(in.a.handbrake); step(RB, false); assert(!in.a.handbrake); // the shoulder still brakes
        in.mapOpen = false; step(A, true); assert(!in.a.handbrake);     // map closed with A still down
        step(A, false); step(A, true); assert(in.a.handbrake);          // pressed afresh: brakes again
        step(A, false);
        // left on the d-pad: indicators at the wheel, the frame counter on foot
        const auto L = SDL_GAMEPAD_BUTTON_DPAD_LEFT;
        step(L, true); assert(in.a.signalLeft && !in.a.signalRight && !in.a.fpsTogglePressed); step(L, false);
        in.setTouchContext(TouchContext::OnFoot); step(L, true); assert(!in.a.signalLeft && in.a.fpsTogglePressed); step(L, false);
        in.setTouchContext(TouchContext::Vehicle);
        // the F4 console takes the keyboard and leaves the pad to the car
        auto key = [&](SDL_Scancode k, SDL_Keycode c) { SDL_Event k1{}; k1.type = SDL_EVENT_KEY_DOWN; k1.key.scancode = k; k1.key.key = c; send(k1); k1.type = SDL_EVENT_KEY_UP; send(k1); };
        in.beginFrame(); key(SDL_SCANCODE_F4, SDLK_F4); assert(in.consoleOpen);
        SDL_SetJoystickVirtualAxis(j, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 32767); SDL_SetJoystickVirtualButton(j, RB, true); SDL_UpdateJoysticks();
        in.beginFrame(); { SDL_Event ev; while (SDL_PollEvent(&ev)) send(ev); }
        SDL_Event w{}; w.type = SDL_EVENT_KEY_DOWN; w.key.scancode = SDL_SCANCODE_S; w.key.key = SDLK_S; send(w); frame();
        assert(in.a.throttle > 0.9f && in.a.handbrake && in.a.brake == 0 && in.consoleLine == "s"); // S is a letter here, not the brake
        key(SDL_SCANCODE_RETURN, SDLK_RETURN); assert(!in.consoleOpen && in.consoleCommand == "s");
        in.consoleCommand.clear();
        SDL_SetJoystickVirtualAxis(j, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, -32768); step(RB, false);
    }
    assert(swipe(720) > 0 && std::abs(swipe(720) - swipe(1440)) < 0.0001f);
}

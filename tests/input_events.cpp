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
    assert(swipe(720) > 0 && std::abs(swipe(720) - swipe(1440)) < 0.0001f);
}

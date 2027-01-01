#pragma once
// Unified input: keyboard+mouse, gamepads (XInput / DualSense via SDL) and touch.
#include "core/common.h"
#include <SDL3/SDL.h>

enum class InputDevice { KeyboardMouse, Gamepad, Touch };
enum class TouchContext { OnFoot, Vehicle, Menu };

struct Actions {
    vec2 move{0};        // x right, y forward (-1..1)
    vec2 lookDelta{0};   // radians this frame from mouse/touch drag
    vec2 lookStick{0};   // right stick (-1..1), rate-based
    float throttle = 0, brake = 0;  // 0..1
    float steer = 0;     // -1..1
    bool sprint = false, handbrake = false, horn = false, fire = false, aim = false;
    bool radioPressed = false, radioHeld = false;
    bool signalLeft = false, signalRight = false; // indicators
    bool leanOut = false, leanFire = false, leanFirePressed = false; // a gun out of the car window: held; its trigger
    bool lookBehind = false; // held while driving
    bool jumpPressed = false, enterExitPressed = false, cameraPressed = false, cineNext = false /* the next angle while the car drives itself */, pausePressed = false;
    bool mapPressed = false, fpsTogglePressed = false, timeSkip = false, resetVehiclePressed = false;
    bool anyPressed = false;
    bool tabPrev = false, tabNext = false; // pages of the developer menu
    bool menuUp = false, menuDown = false, menuLeft = false, menuRight = false, confirm = false, back = false;
    bool pointerPressed = false; vec2 pointerPos{0};
    // weapons (on foot)
    bool coverPressed = false;
    bool firePressed = false, weaponNext = false, weaponPrev = false, reloadPressed = false;
    bool choiceA = false, choiceB = false; // the two things Game::offer has put up
    float flyPitch = 0, flyRoll = 0, rudder = 0; bool gearPressed = false; // in a plane: + = nose up, right wing down, nose right
    int weaponSlot = -1; // number keys 1..6 -> 0..5
    bool wheelHeld = false, wheelTab = false, wheelNext = false, wheelPrev = false; int quickUse = 0; // the loadout wheel: held open; its other page; the next of a kind. quickUse: 1 or 2
};

struct TouchButton {
    const char* label;
    vec2 center;  // normalized screen coords (0..1, y down) – x measured from right edge if negative
    float radius; // fraction of screen height
    bool held = false, pressed = false;
    SDL_FingerID finger = 0;
    vec2 last{0}; bool looks = false; // a thumb that slides off its button turns the view
};

class Input {
public:
    void init();
    void beginFrame();                 // clears per-frame edges
    void handleEvent(const SDL_Event& e, int screenW, int screenH);
    void finalize(float dt);           // combine devices into actions
    void setTouchContext(TouchContext c);
    void rumble(float low, float high, int ms);
    void drawTouchOverlay(float screenW, float screenH);
    void setRelativeMouse(SDL_Window* w, bool on);

    bool consoleOpen = false;
    bool devPressed = false; // F6
    vec2 pointer() const { return mousePos; } bool pointerHeld() const { return mouseL; }
    std::string choices[2]; // what is on offer right now (empty: nothing); takes over two buttons while it is there
    std::string consoleLine, consoleCommand;
    Actions a;
    InputDevice lastDevice = InputDevice::KeyboardMouse;
    bool touchEnabled = false;
    bool handsOff = false;   // the World Builder has the mouse
    bool flying = false;     // set by the game: at the controls of a plane
    bool mapOpen = false;    // set by the game: the big map has the pad's A button
    bool rearHeld = false; // the look back, until the stick is clicked again
    bool southTaken = false; // ...and keeps it until it is let go, so that picking a place never brakes
    float mouseSensitivity = 0.0025f;
    float stickLookSpeed = 2.8f; // rad/s at full deflection
    bool relativeMouse = false;
    std::string gamepadName;

private:
    SDL_Gamepad* pad = nullptr;
    bool keys[SDL_SCANCODE_COUNT]{};
    bool keyEdges[SDL_SCANCODE_COUNT]{};
    bool padBtn[SDL_GAMEPAD_BUTTON_COUNT]{};
    bool padEdges[SDL_GAMEPAD_BUTTON_COUNT]{};
    vec2 mouseDelta{0};
    bool mouseL = false, mouseR = false, mouseClicked = false, prevFire = false;
    float wheel = 0;
    void clearTouch();
    float touchHeight = 1080.f;
    bool touchAim = false;
    vec2 mousePos{0};
    bool tapped = false; vec2 tapPos{0};
    float menuStickCooldown = 0;
    TouchContext touchCtx = TouchContext::OnFoot;
    // touch state
    SDL_FingerID stickFinger = 0; bool stickActive = false; vec2 stickOrigin{0}, stickPos{0};
    SDL_FingerID lookFinger = 0; bool lookActive = false; vec2 lookLast{0};
    vec2 touchLookDelta{0};
    std::vector<TouchButton> footButtons, carButtons, planeButtons;
    std::vector<TouchButton>& buttons() { return touchCtx == TouchContext::Vehicle ? flying ? planeButtons : carButtons : footButtons; }
    vec2 buttonPos(const TouchButton& b, float w, float h) const;
    bool pressedKey(SDL_Scancode s) const { return keyEdges[s]; }
    bool pressedPad(SDL_GamepadButton b) const { return padEdges[b]; }
    TouchButton* findButton(const char* label);
    const std::string* optionOf(const TouchButton& b) const;
};

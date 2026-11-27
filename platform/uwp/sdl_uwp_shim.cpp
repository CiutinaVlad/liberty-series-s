// Liberty Series S: stand-in for the few SDL3 functions the app layer still calls in
// UWP builds, where SDL3 (desktop windowing, RawInput/HID, WASAPI desktop audio) is
// not available. Everything reports "unavailable" so callers take their fallback
// paths: no SDL gamepads (XInput supplies controllers), no file dialogs (data is
// prepared in advance), no voice chat audio.
#include <SDL3/SDL.h>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdlib>

extern "C" {

static const char* g_error = "SDL is not available in the UWP build";

const char* SDLCALL SDL_GetError(void) { return g_error; }
void SDLCALL SDL_free(void* mem) { std::free(mem); }
Uint64 SDLCALL SDL_GetTicks(void) { return GetTickCount64(); }
Uint64 SDLCALL SDL_GetTicksNS(void) { return GetTickCount64() * 1000000ull; }

bool SDLCALL SDL_SetHint(const char*, const char*) { return false; }
bool SDLCALL SDL_InitSubSystem(SDL_InitFlags) { return false; }
void SDLCALL SDL_QuitSubSystem(SDL_InitFlags) {}
SDL_InitFlags SDLCALL SDL_WasInit(SDL_InitFlags) { return 0; }
bool SDLCALL SDL_AddEventWatch(SDL_EventFilter, void*) { return false; }
void SDLCALL SDL_RemoveEventWatch(SDL_EventFilter, void*) {}

// Gamepads: none through SDL.
void SDLCALL SDL_UpdateGamepads(void) {}
SDL_JoystickID* SDLCALL SDL_GetGamepads(int* count) {
  if (count) *count = 0;
  return nullptr;
}
const char* SDLCALL SDL_GetGamepadNameForID(SDL_JoystickID) { return nullptr; }
SDL_GamepadType SDLCALL SDL_GetGamepadTypeForID(SDL_JoystickID) {
  return SDL_GAMEPAD_TYPE_UNKNOWN;
}

// File dialogs: report cancellation.
void SDLCALL SDL_ShowOpenFileDialog(SDL_DialogFileCallback callback, void* userdata,
                                    SDL_Window*, const SDL_DialogFileFilter*, int, const char*,
                                    bool) {
  if (callback) callback(userdata, nullptr, -1);
}
void SDLCALL SDL_ShowOpenFolderDialog(SDL_DialogFileCallback callback, void* userdata,
                                      SDL_Window*, const char*, bool) {
  if (callback) callback(userdata, nullptr, -1);
}

// Audio streams (voice chat): no devices.
SDL_AudioDeviceID* SDLCALL SDL_GetAudioPlaybackDevices(int* count) {
  if (count) *count = 0;
  return nullptr;
}
SDL_AudioDeviceID* SDLCALL SDL_GetAudioRecordingDevices(int* count) {
  if (count) *count = 0;
  return nullptr;
}
SDL_AudioStream* SDLCALL SDL_OpenAudioDeviceStream(SDL_AudioDeviceID, const SDL_AudioSpec*,
                                                   SDL_AudioStreamCallback, void*) {
  return nullptr;
}
void SDLCALL SDL_DestroyAudioStream(SDL_AudioStream*) {}
bool SDLCALL SDL_ResumeAudioStreamDevice(SDL_AudioStream*) { return false; }
bool SDLCALL SDL_PutAudioStreamData(SDL_AudioStream*, const void*, int) { return false; }
int SDLCALL SDL_GetAudioStreamData(SDL_AudioStream*, void*, int) { return -1; }
int SDLCALL SDL_GetAudioStreamAvailable(SDL_AudioStream*) { return 0; }

}  // extern "C"

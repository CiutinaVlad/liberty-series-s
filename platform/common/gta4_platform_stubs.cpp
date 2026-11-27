// Windows/UWP stand-ins for gta4-recomp's macOS-only pieces (.mm files):
// Game Center achievements, AVFoundation user music, and the microphone prompt.
// Each is a no-op that reports "unavailable" so the game falls back to its own
// behaviour (radio keeps playing, voice chat stays off).
#include "achievement_bridge_gc.h"
#include "input/user_music_player.h"
#include "network/community_multiplayer.h"
#include "network/gta4_microphone_permission.h"

namespace gta4::game_center {
void Initialize() {}
void SubmitAchievement(uint32_t) {}
}  // namespace gta4::game_center

namespace gta4::input {
struct UserMusicPlayer::Impl {};
UserMusicPlayer::UserMusicPlayer(std::filesystem::path) {}
UserMusicPlayer::~UserMusicPlayer() = default;
bool UserMusicPlayer::Next() { return false; }
bool UserMusicPlayer::Previous() { return false; }
bool UserMusicPlayer::Stop() { return false; }
bool UserMusicPlayer::HasTracks() const { return false; }

void PublishUserMusicPlayer(UserMusicPlayer*) {}
bool IsUserMusicAvailable() { return false; }
bool RequestUserMusicNext() { return false; }
bool RequestUserMusicPrevious() { return false; }
bool RequestUserMusicStop() { return false; }
}  // namespace gta4::input

// Community (third-party) online multiplayer needs OpenSSL and is out of scope for
// the console port: no backend services, so the game stays offline/LAN.
namespace LibertyRecomp::Network {
rex::system::xam::LiveBackendServices CreateCommunityMultiplayerBackend(
    const rex::system::xam::LiveConfig&, const rex::system::xam::LiveIdentity&) {
  return {};
}
}  // namespace LibertyRecomp::Network

namespace gta4::voice {
MicrophonePermissionStatus GetMicrophonePermissionStatus() noexcept {
  return MicrophonePermissionStatus::kDenied;
}
void RequestMicrophonePermission(std::function<void()> completion) {
  if (completion) completion();
}
}  // namespace gta4::voice

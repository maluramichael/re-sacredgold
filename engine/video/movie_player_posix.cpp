// Stub for builds outside Windows without the FFmpeg libraries (movie_player_libav.cpp has the real player,
// engine/CMakeLists.txt picks one of the two). open reports the reason and the caller skips the movie, as it does on
// Windows without DirectShow. docs/macos.md, "Filme".
#include "video/movie_player.h"

namespace sacred {

struct MoviePlayer::Impl {
    MovieInfo info;
    std::string error;
};

MoviePlayer::MoviePlayer() : impl_(new Impl) {}
MoviePlayer::~MoviePlayer() = default;

bool MoviePlayer::open(const std::string&, const MovieOpenOptions&, std::string* error) {
    impl_->error = "ohne FFmpeg gebaut, WMV3 fehlt";
    if (error) *error = impl_->error;
    return false;
}

void MoviePlayer::close() {}
bool MoviePlayer::is_open() const {
    return false;
}
const MovieInfo& MoviePlayer::info() const {
    return impl_->info;
}

MovieSoundStats MoviePlayer::sound_stats() const {
    return {};
}
bool MoviePlayer::play() {
    return false;
}
bool MoviePlayer::pause() {
    return false;
}
bool MoviePlayer::seek(double) {
    return false;
}
double MoviePlayer::position() const {
    return 0;
}
bool MoviePlayer::finished() {
    return true;
}
const std::string& MoviePlayer::error() const {
    return impl_->error;
}
bool MoviePlayer::take_frame(Image&, double*) {
    return false;
}
bool MoviePlayer::grab_frame_at(double, Image&, double*, std::string* error, int) {
    if (error) *error = impl_->error;
    return false;
}

bool movies_available(std::string* why) {
    if (why) *why = "ohne FFmpeg gebaut (Pakete: README.md, Abschnitt Building, dann neu bauen)";
    return false;
}

}  // namespace sacred

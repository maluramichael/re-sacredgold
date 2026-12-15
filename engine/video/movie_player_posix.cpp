// Filmwiedergabe auf macOS: noch nicht umgesetzt (Gegenstück zu movie_player.cpp, DirectShow). Die Filme des Spiels
// sind Windows Media Video 9 (WMV3) in ASF, dafür gibt es auf macOS keinen Systemdecoder. open meldet das, der Aufrufer
// überspringt den Film (wie bei fehlendem DirectShow unter Windows). docs/macos.md "Offen".
#include "video/movie_player.h"

namespace sacred {

struct MoviePlayer::Impl {
    MovieInfo info;
    std::string error;
};

MoviePlayer::MoviePlayer() : impl_(new Impl) {}
MoviePlayer::~MoviePlayer() = default;

bool MoviePlayer::open(const std::string&, const MovieOpenOptions&, std::string* error) {
    impl_->error = "Filme (WMV3) werden auf macOS noch nicht abgespielt";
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

bool directshow_available(std::string* why) {
    if (why) *why = "DirectShow gibt es nur unter Windows";
    return false;
}

}  // namespace sacred

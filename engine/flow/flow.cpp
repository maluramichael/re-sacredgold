#include "flow/flow.h"

namespace sacred::flow {

const char* state_name(State s) {
    switch (s) {
        case State::Logos:
            return "logos";
        case State::Startup:
            return "startup";
        case State::Menu:
            return "menu";
        case State::Loading:
            return "loading";
        case State::Movie:
            return "movie";
        case State::Playing:
            return "game";
        case State::GameMenu:
            return "gamemenu";
        case State::Quit:
            return "quit";
    }
    return "?";
}

bool parse_state(const std::string& s, State* out) {
    for (State st : {State::Logos, State::Startup, State::Menu, State::Loading, State::Movie, State::Playing,
                     State::GameMenu, State::Quit})
        if (s == state_name(st)) {
            *out = st;
            return true;
        }
    return false;
}

int intro_cue(bool underworld) {
    return underworld ? 12 : 1;
}

std::vector<FlowRequest> SessionFlow::take_requests() {
    std::vector<FlowRequest> r;
    r.swap(requests_);
    return r;
}

void SessionFlow::start(bool logos) {
    have_game_ = false;
    if (logos) {
        state_ = State::Logos;
        FlowRequest r;
        r.kind = FlowRequest::Kind::PlayMovies;
        r.cues = {13};  // MovieCue::Startup
        request(r);
    } else {
        state_ = State::Menu;
    }
}

void SessionFlow::movies_finished() {
    if (state_ == State::Logos) {
        state_ = State::Startup;
    } else if (state_ == State::Movie) {
        state_ = have_game_ ? State::Playing : State::Menu;
        if (have_game_) {
            FlowRequest r;
            r.kind = FlowRequest::Kind::EnterGame;
            request(r);
        }
    }
}

void SessionFlow::startup_done() {
    if (state_ == State::Startup) state_ = State::Menu;
}

void SessionFlow::start_game(const game::HeroChoice& h) {
    if (state_ != State::Menu) return;
    hero_ = h;
    state_ = State::Loading;
    FlowRequest r;
    r.kind = FlowRequest::Kind::StartLoading;
    r.hero = h;
    request(r);
}

void SessionFlow::loading_done(const std::vector<int>& cues, bool play_intro) {
    if (state_ != State::Loading) return;
    have_game_ = true;
    std::vector<int> films = cues;
    if (films.empty() && play_intro) films.push_back(intro_cue(hero_.underworld));
    if (!play_intro) films.clear();
    if (films.empty()) {
        state_ = State::Playing;
        FlowRequest r;
        r.kind = FlowRequest::Kind::EnterGame;
        request(r);
        return;
    }
    state_ = State::Movie;
    FlowRequest r;
    r.kind = FlowRequest::Kind::PlayMovies;
    r.cues = films;
    request(r);
}

void SessionFlow::loading_failed() {
    if (state_ != State::Loading) return;
    have_game_ = false;
    state_ = State::Menu;
    FlowRequest r;
    r.kind = FlowRequest::Kind::LeaveGame;
    request(r);
}

void SessionFlow::escape() {
    if (state_ == State::Playing)
        state_ = State::GameMenu;
    else if (state_ == State::GameMenu)
        state_ = State::Playing;
}

void SessionFlow::resume() {
    if (state_ == State::GameMenu) state_ = State::Playing;
}

void SessionFlow::main_menu() {
    if (state_ != State::GameMenu && state_ != State::Playing) return;
    have_game_ = false;
    state_ = State::Menu;
    FlowRequest r;
    r.kind = FlowRequest::Kind::LeaveGame;
    request(r);
}

void SessionFlow::quit() {
    if (state_ == State::Quit) return;
    state_ = State::Quit;
    FlowRequest r;
    r.kind = FlowRequest::Kind::Quit;
    request(r);
}

void SessionFlow::game_movies(const std::vector<int>& cues) {
    if ((state_ != State::Playing && state_ != State::Menu) || cues.empty()) return;
    state_ = State::Movie;
    FlowRequest r;
    r.kind = FlowRequest::Kind::PlayMovies;
    r.cues = cues;
    request(r);
}

}  // namespace sacred::flow

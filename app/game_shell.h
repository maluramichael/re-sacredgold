#pragma once
// Die Spielsitzung von sacred.exe ohne -preview (Paket flow, docs/module-flow.md): Logo-Filme, Hauptmenü,
// Heldenwahl, Ladebildschirm, Intro, Spiel, Esc-Menü.
//   sacred.exe [-script "..."] [-no-logos] [-no-intro] [-class <1..9>] [-uw] [-look sacred|uw] [-mute]
//              [-realtime] [-script-input] [-zoom z] [-ini <datei>] [-res WxH] [-renderer ...] [-vsync 0|1]
// Mehrspieler (app/net_play.h, docs/module-net.md):
//              [-host [-session NAME] [-max-players N] [-difficulty D]] [-join HOST[:PORT]] [-master HOST[:PORT]]
//              [-name NAME] [-port N] [-bind IP]
namespace sacred {

struct Options;
class Vfs;

int run_game_shell(const Options& opt, const Vfs& vfs);

}  // namespace sacred

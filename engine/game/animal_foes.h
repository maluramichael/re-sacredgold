#pragma once
// Effect 864 of an item ("Enables the Attacking of Animals", 0x57A9AD): while the hero wears it, animals are his foes.

namespace sacred::game {

class GameSession;

// Makes the animals of the world foes of the hero or, with wanted false, friends again. Only creatures of class 6
// that follow nobody (0x42370C); horses are class 4. The original asks this per pair of creatures, here the hero of
// this session decides for everybody in it.
void update_animal_foes(GameSession& s, bool wanted);

}  // namespace sacred::game

#include <console>

namespace Game {
	const BASE_HP = 100;

	namespace Player {
		stock GetMaxHP() {
			return BASE_HP + 50;
		}
	}
}

namespace Game::Enemy {
	stock GetHP() {
		return BASE_HP - 20;
	}
}

namespace Util {
	const VAL_A = 1;
	const VAL_B = 2;
	stock Double(x) { return x * 2; }
}

using namespace Util;

main() {
	new hp = Game::BASE_HP;
	assert(hp == 100);
	assert(Game::Player::GetMaxHP() == 150);
	assert(Game::Enemy::GetHP() == 80);
	assert(Double(7) == 14);

	new res = 0;
	new v = Util::VAL_B;
	switch (v) {
		case Util::VAL_A: res = 10;
		case Util::VAL_B: res = 20;
	}
	assert(res == 20);

	print("Namespace nested OK\n");
}

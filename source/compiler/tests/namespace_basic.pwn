#include <console>

namespace Math {
	const PI = 3;
	new gCount = 0;
	new gArr[3] = {10, 20, 30};

	forward Mul(a, b);

	stock Add(a, b) {
		gCount++;
		return a + b;
	}

	stock Mul(a, b) {
		return a * b;
	}

	stock Square(x) {
		return Mul(x, x);
	}
}

namespace Math {
	stock Sub(a, b) {
		return a - b;
	}
}

namespace Color {
	enum {
		RED = 1,
		GREEN = 2,
		BLUE = 3
	};
}

namespace A {
	stock Get() { return 100; }
}

namespace B {
	stock Get() { return 200; }
}

stock Get() { return 300; }

stock FuncWithExactly63CharactersLongNameForTestingNamespaceAndLimits() {
	return 63;
}

main() {
	new pi = Math::PI;
	assert(pi == 3);
	assert(Math::Add(4, 5) == 9);
	assert(Math::gCount == 1);
	assert(Math::gArr[1] == 20);
	Math::gArr[1] = 99;
	assert(Math::gArr[1] == 99);
	assert(Math::Square(6) == 36);
	assert(Math::Sub(10, 3) == 7);

	new r = Color::RED, g = Color::GREEN, b = Color::BLUE;
	assert(r == 1);
	assert(g == 2);
	assert(b == 3);

	assert(A::Get() == 100);
	assert(B::Get() == 200);
	assert(Get() == 300);
	assert(FuncWithExactly63CharactersLongNameForTestingNamespaceAndLimits() == 63);

	print("Namespace basic OK\n");
}

#include <console>

main() {
	new x = 100;

	__inline Outer(delta = 10) {
		new y = 50;
		__inline Inner(extra = 5) {
			x += delta;
			y += extra;
			return x + y;
		}
		return Inner() + Inner(15);
	}

	new res = Outer();
	assert(res == 355);
	assert(x == 120);

	print("Inline nested OK\n");
}

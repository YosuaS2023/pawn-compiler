#include <console>

main() {
	new count = 0;

	__inline Factorial(n) {
		count++;
		if (n <= 1) return 1;
		return n * Factorial(n - 1);
	}

	new f = Factorial(5);
	assert(f == 120);
	assert(count == 5);

	print("Inline recursion OK\n");
}

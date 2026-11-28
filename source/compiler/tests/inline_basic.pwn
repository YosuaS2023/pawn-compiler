#include <console>

main() {
	new a = 10;
	new b = 25;
	new arr[3] = {1, 2, 3};

	__inline Tambah(c) {
		return a + b + c;
	}

	__inline UbahData(x) {
		a += x;
		arr[1] = 99;
	}

	assert(Tambah(5) == 40);

	UbahData(20);
	assert(a == 30);
	assert(arr[1] == 99);
	assert(Tambah(5) == 60);

	print("Inline basic OK\n");
}

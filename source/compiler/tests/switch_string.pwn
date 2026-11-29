#include <console>

GetAction(id) {
	new res[16];
	if (id == 1) res = "alpha";
	else if (id == 2) res = "beta";
	else res = "other";
	return res;
}

TestCmd(const cmd[], const sub[]) {
	switch (cmd) {
		case "kick", "k": {
			switch (sub) {
				case "afk": return 10;
				case "": return 11;
				default: return 12;
			}
		}
		case "ban": {
			return 20;
		}
		case "": {
			return 30;
		}
		default: {
			return 99;
		}
	}
	return -1;
}

main() {
	assert(TestCmd("kick", "afk") == 10);
	assert(TestCmd("k", "") == 11);
	assert(TestCmd("k", "spam") == 12);
	assert(TestCmd("ban", "any") == 20);
	assert(TestCmd("", "any") == 30);
	assert(TestCmd("Kick", "afk") == 99);
	assert(TestCmd("unknown", "") == 99);

	new ret = 0;
	switch (GetAction(1)) {
		case "alpha": ret = 100;
		case "beta": ret = 200;
		default: ret = 300;
	}
	assert(ret == 100);

	__inline CheckRole(const role[]) {
		switch (role) {
			case "admin", "mod": return 1;
			default: return 0;
		}
	}
	assert(CheckRole("admin") == 1);
	assert(CheckRole("mod") == 1);
	assert(CheckRole("user") == 0);

	print("Switch string OK\n");
}

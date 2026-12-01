#include <console>

new string g_greeting;
new string g_init = "ini name p";

string Greet(string name) {
	return "Hello, " + name + "!";
}

main() {
	// 1. declaration & literal init
	new string s = "pawn";
	assert(len(s) == 4);
	assert(s == "pawn");
	assert("pawn" == s);
	assert(s != "go");

	// 2. empty / nil string
	new string empty;
	assert(len(empty) == 0);
	assert(empty == "");

	// 3. concatenation (+ and +=)
	s += " compiler";
	assert(s == "pawn compiler");
	assert(len(s) == 13);

	new string s2 = s + " " + string("v2");
	assert(s2 == "pawn compiler v2");

	// 4. indexing & mutation
	assert(s[0] == 'p');
	s[0] = 'P';
	assert(s == "Pawn compiler");

	// 5. sub-slicing
	new string sub = s[0:4];
	assert(sub == "Pawn");
	assert(s[5:] == "compiler");
	assert(s[:4] == "Pawn");
	assert(s[:] == "Pawn compiler");

	// 6. function parameter (including C-string literal auto-convert) & return
	new string msg = Greet("World");
	assert(msg == "Hello, World!");

	// 7. global string
	assert(g_init == "ini name p");
	assert(len(g_init) == 10);
	g_init += "!";
	assert(g_init == "ini name p!");
	g_greeting = "Hi";
	g_greeting += " there";
	assert(g_greeting == "Hi there");

	// 8. switch on dynamic string
	new sw_res = 0;
	switch (sub) {
		case "Java": sw_res = 1;
		case "Pawn": sw_res = 2;
		default: sw_res = 3;
	}
	assert(sw_res == 2);

	// 9. interop with print / printf
	printf("%s | ", msg);
	print("String basic OK\n");
}

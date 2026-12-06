#include "library_under_test.h"

int main() { return lcf::window::version() == 1 ? 0 : 1; }

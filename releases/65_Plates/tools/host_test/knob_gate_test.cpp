// Host test for first-move knob gating.

#include "knob_gate.h"

#include <cstdio>

namespace
{

bool Expect(bool condition, const char* message)
{
	if (!condition)
	{
		printf("FAIL: %s\n", message);
	}
	return condition;
}

} // namespace

int main()
{
	bool ok = true;
	plates::KnobGate gate;

	ok = Expect(gate.Allows(1000), "an unarmed gate should pass values") && ok;

	gate.Arm(1000);
	ok = Expect(!gate.Allows(1000), "an armed gate should ignore its arm value") && ok;
	ok = Expect(!gate.Allows(1016), "a 16-count move should remain gated") && ok;
	ok = Expect(gate.Allows(1017), "a move beyond 16 counts should pass") && ok;
	ok = Expect(gate.Allows(900), "the gate should stay open after passing") && ok;

	gate.Arm(1000);
	ok = Expect(gate.Allows(983), "a 17-count move downward should pass") && ok;

	gate.Arm(0);
	ok = Expect(gate.Allows(17), "the gate should handle movement up from zero") && ok;

	if (ok)
	{
		printf("knob_gate: OK\n");
	}
	return ok ? 0 : 1;
}

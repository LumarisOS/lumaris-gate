extern const unsigned long la_fixture_target_value;
extern unsigned long la_fixture_target_call(unsigned long);

const unsigned long *const la_fixture_ro = &la_fixture_target_value;
unsigned long (*la_fixture_rw)(unsigned long) = la_fixture_target_call;

unsigned long
la_fixture_run(unsigned long arg)
{
	return (la_fixture_target_call(arg) ^ la_fixture_target_value);
}

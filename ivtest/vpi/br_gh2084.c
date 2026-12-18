/*
 * Remove value change callbacks with vpi_remove_cb() before they fire,
 * from inside their own routine, and from inside a routine of another
 * callback in the same list (issue #2084). A removed callback must
 * never run.
 */
#include <vpi_user.h>

static int failed;
static vpiHandle self_cb, other_cb, next_cb;

static PLI_INT32 now(void)
{
    s_vpi_time t = {};
    t.type = vpiSimTime;
    vpi_get_time(NULL, &t);
    return (PLI_INT32)t.low;
}

static PLI_INT32 never(struct t_cb_data *cb)
{
    vpi_printf("FAILED: removed callback %s ran at %d\n",
               (char *)cb->user_data, (int)now());
    failed = 1;
    return 0;
}

static PLI_INT32 report(struct t_cb_data *cb)
{
    vpi_printf("%s changed at %d\n", (char *)cb->user_data, (int)now());
    return 0;
}

static vpiHandle watch(const char *name, PLI_INT32 (*rtn)(struct t_cb_data *),
                       const char *label)
{
    static struct t_vpi_time time = {vpiSuppressTime, 0, 0, 0.0};
    static struct t_vpi_value value = {vpiSuppressVal, {0}};
    struct t_cb_data cbd = {};
    vpiHandle obj = vpi_handle_by_name((PLI_BYTE8 *)name, NULL);
    if (!obj) {
        vpi_printf("FAILED: no handle for %s\n", name);
        failed = 1;
        return NULL;
    }
    cbd.reason = cbValueChange;
    cbd.cb_rtn = rtn;
    cbd.obj = obj;
    cbd.time = &time;
    cbd.value = &value;
    cbd.user_data = (PLI_BYTE8 *)label;
    return vpi_register_cb(&cbd);
}

static void check_remove(vpiHandle cb, const char *label)
{
    if (!cb || vpi_remove_cb(cb) != 1) {
        vpi_printf("FAILED: could not remove %s\n", label);
        failed = 1;
    }
}

/* Removes itself, and a callback on another signal, the first time a
   changes. */
static PLI_INT32 removes_itself(struct t_cb_data *cb)
{
    vpi_printf("%s changed at %d\n", (char *)cb->user_data, (int)now());
    check_remove(self_cb, "self");
    check_remove(other_cb, "other");
    return 0;
}

/* Runs before next_cb in the list of b, and removes it. */
static PLI_INT32 removes_next(struct t_cb_data *cb)
{
    vpi_printf("%s changed at %d\n", (char *)cb->user_data, (int)now());
    if (next_cb) {
        check_remove(next_cb, "next");
        next_cb = NULL;
    }
    return 0;
}

static PLI_INT32 end_cb(struct t_cb_data *cb)
{
    (void)cb;  // suppress unused parameter warning
    vpi_printf(failed ? "FAILED\n" : "PASSED\n");
    return 0;
}

/* Runs at time 1, after the value changes of time 0 and before any
   of the design's. */
static PLI_INT32 at_1(struct t_cb_data *cb)
{
    struct t_cb_data cbd = {};
    int i;

    (void)cb;  // suppress unused parameter warning

      // Removed before they can run, on each kind of object.
    check_remove(watch("test.a", never, "a"), "a");
    check_remove(watch("test.mem[1]", never, "mem[1]"), "mem[1]");
    check_remove(watch("test.mem", never, "mem"), "mem");
    check_remove(watch("test.ev", never, "ev"), "ev");
    check_remove(watch("test", never, "test"), "test");
    for (i = 0; i < 100000; i += 1)
	check_remove(watch("test.a", never, "a loop"), "a loop");

      // Removed from inside a routine.
    other_cb = watch("test.b", never, "other");
    self_cb = watch("test.a", removes_itself, "a (removes itself)");
    next_cb = watch("test.b", never, "next");
    watch("test.b", removes_next, "b");

      // These stay, and run after the removals.
    watch("test.mem[1]", report, "mem[1]");
    watch("test.ev", report, "ev");

    cbd.reason = cbEndOfSimulation;
    cbd.cb_rtn = end_cb;
    vpi_register_cb(&cbd);
    return 0;
}

static PLI_INT32 start_cb(struct t_cb_data *cb)
{
    static struct t_vpi_time time = {vpiSimTime, 0, 1, 0.0};
    struct t_cb_data cbd = {};

    (void)cb;  // suppress unused parameter warning

    cbd.reason = cbAfterDelay;
    cbd.cb_rtn = at_1;
    cbd.time = &time;
    vpi_register_cb(&cbd);
    return 0;
}

static void register_cb(void)
{
    struct t_cb_data cbd = {};

    cbd.reason = cbStartOfSimulation;
    cbd.cb_rtn = start_cb;
    vpi_register_cb(&cbd);
}

void (*vlog_startup_routines[])(void) = {
    register_cb,
    0
};

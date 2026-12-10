#include <vpi_user.h>

static PLI_INT32 path_ticks(ICARUS_VPI_CONST PLI_BYTE8 *unused)
{
      (void)unused;
      vpiHandle call = vpi_handle(vpiSysTfCall, 0);
      vpiHandle args = vpi_iterate(vpiArgument, call);
      s_vpi_value value = {0};
      value.format = vpiIntVal;
      vpi_get_value(vpi_scan(args), &value);
      const int seed = value.value.integer;
      vpi_free_object(args);

      vpiHandle scope = vpi_handle_by_name("top.dut", 0);
      vpiHandle iter = scope ? vpi_iterate(vpiModPath, scope) : 0;
      vpiHandle path = iter ? vpi_scan(iter) : 0;
      int ok = path && !vpi_scan(iter);
      s_vpi_time times[12] = {{0}};
      s_vpi_delay delays = {0};
      delays.da = times;
      delays.no_of_delays = 12;
      delays.time_type = vpiSimTime;

      /* The unexercised Z->1 slot contains 2^53 + 1 ticks. */
      static const unsigned low[12] = {11,13,17,1,23,29,31,37,41,43,47,53};
      if (seed && ok) {
            for (unsigned i = 0; i < 12; ++i) {
                  times[i].type = vpiSimTime;
                  times[i].high = i == 3 ? 0x200000 : 0;
                  times[i].low = low[i];
            }
            vpi_put_delays(path, &delays);
      }
      if (ok) {
            vpi_get_delays(path, &delays);
            for (unsigned i = 0; i < 12; ++i) {
                  unsigned hi = i == 3 ? 0x200000 : 0;
                  unsigned lo = low[i];
                  if (!seed && i == 1) lo = 60;
                  if (!seed && i == 11) lo = 0;
                  if (times[i].high != hi || times[i].low != lo) {
                        vpi_printf("FAIL delay %u: got %x:%x expected %x:%x\n",
                                   i, times[i].high, times[i].low, hi, lo);
                        ok = 0;
                  }
            }
      }
      value.value.integer = ok;
      vpi_put_value(call, &value, 0, vpiNoDelay);
      return 0;
}

static void register_path_ticks(void)
{
      s_vpi_systf_data tf = {0};
      tf.type = vpiSysFunc;
      tf.sysfunctype = vpiIntFunc;
      tf.tfname = "$path_ticks";
      tf.calltf = path_ticks;
      vpi_register_systf(&tf);
}

void (*vlog_startup_routines[])(void) = {register_path_ticks, 0};

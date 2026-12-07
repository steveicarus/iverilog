#include "vpi_user.h"

/* Check every path before the first stimulus. Identify the arc by its
   declared terminals and default flag, independently of enumeration order. */
static int check_cell(const char*name, int annotated)
{
      vpiHandle scope = vpi_handle_by_name(name, 0);
      vpiHandle input = scope ? vpi_handle_by_name("A", scope) : 0;
      vpiHandle output = scope ? vpi_handle_by_name("Y", scope) : 0;
      if (!input || !output) {
            vpi_printf("FAILED missing ports in %s\n", name);
            return 1;
      }

      int seen[3] = {0, 0, 0};
      int errors = 0;
      vpiHandle iter = vpi_iterate(vpiModPath, scope), path;
      while (iter && (path = vpi_scan(iter))) {
            vpiHandle src = vpi_handle(vpiExpr, vpi_handle(vpiModPathIn, path));
            vpiHandle dst = vpi_handle(vpiExpr, vpi_handle(vpiModPathOut, path));
            int slot;
            if (dst == vpi_handle_by_index(output, 0) &&
                src == vpi_handle_by_index(input, 5) && !vpi_get(vpiModPathHasIfNone, path))
                  slot = 0;
            else if (dst == vpi_handle_by_index(output, 1) &&
                     src == vpi_handle_by_index(input, 4))
                  slot = vpi_get(vpiModPathHasIfNone, path) ? 2 : 1;
            else {
                  vpi_printf("FAILED unexpected path endpoints in %s\n", name);
                  errors++;
                  continue;
            }
            seen[slot]++;
            const unsigned rise[] = {3, 7, annotated ? 31u : 13u};
            const unsigned fall[] = {5, 11, annotated ? 37u : 17u};
            s_vpi_time times[2] = {{0}};
            s_vpi_delay delays = {0};
            delays.da = times;
            delays.time_type = vpiSimTime;
            delays.no_of_delays = 2;
            vpi_get_delays(path, &delays);
            if (times[0].high || times[0].low != rise[slot] ||
                times[1].high || times[1].low != fall[slot]) {
                  vpi_printf("FAILED %s path %d rise/fall %u/%u expected %u/%u\n",
                             name, slot, times[0].low, times[1].low, rise[slot], fall[slot]);
                  errors++;
            }
      }
      for (int slot = 0; slot < 3; slot++) {
            if (seen[slot] != 1) {
                  vpi_printf("FAILED %s path %d found %d times\n", name, slot, seen[slot]);
                  errors++;
            }
      }
      return errors;
}

static PLI_INT32 audit(PLI_BYTE8*unused)
{
      (void)unused;
      vpiHandle args = vpi_iterate(vpiArgument, vpi_handle(vpiSysTfCall, 0));
      vpiHandle result = vpi_scan(args);
      vpi_free_object(args);
      s_vpi_value value;
      value.format = vpiIntVal;
      value.value.integer = check_cell("tb.u0", 1);
      value.value.integer += check_cell("tb.u1", 1);
      value.value.integer += check_cell("tb.u2", 0);
      vpi_put_value(result, &value, 0, vpiNoDelay);
      return 0;
}

static void register_audit(void)
{
      s_vpi_systf_data task = {0};
      task.type = vpiSysTask;
      task.tfname = "$check_bit_delays";
      task.calltf = audit;
      vpi_register_systf(&task);
}
void (*vlog_startup_routines[])(void) = {register_audit, 0};

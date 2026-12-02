#include <string.h>
#include "vpi_user.h"

static int delays_match(vpiHandle obj, int count, unsigned first, unsigned second)
{
      s_vpi_time values[2] = {{0}};
      s_vpi_delay delay = {0};
      delay.da = values;
      delay.time_type = vpiSimTime;
      delay.no_of_delays = count;
      vpi_get_delays(obj, &delay);
      return !values[0].high && values[0].low == first &&
             (count == 1 || (!values[1].high && values[1].low == second));
}

static PLI_INT32 audit(PLI_BYTE8*unused)
{
      const struct { const char*name; unsigned rise, fall, width; } cells[] = {
            {"tb.dut.u",31,37,8}, {"tb.dut.v",41,43,9},
            {"tb.dut.child.nested",31,37,8}, {"tb.dut.w",13,17,2},
            {"tb.outside",3,5,2}
      };
      (void)unused;
      for (unsigned i = 0; i < sizeof cells / sizeof cells[0]; i++) {
            vpiHandle scope = vpi_handle_by_name(cells[i].name, 0);
            unsigned paths = 0, checks = 0;
            vpiHandle iter = scope ? vpi_iterate(vpiModPath, scope) : 0;
            vpiHandle obj;
            while (iter && (obj = vpi_scan(iter))) {
                  if (delays_match(obj,2,cells[i].rise,cells[i].fall)) paths++;
                  else paths += 2;
            }
            iter = scope ? vpi_iterate(vpiTchk, scope) : 0;
            while (iter && (obj = vpi_scan(iter))) {
                  if (vpi_get(vpiTchkType,obj) == vpiWidth && delays_match(obj,1,cells[i].width,0)) checks++;
                  else checks += 2;
            }
            if (paths != 1 || checks != 1) {
                  vpi_printf("FAILED SDF path or WIDTH at %s\n", cells[i].name);
                  vpi_control(vpiFinish,1);
                  return 0;
            }
      }
      return 0;
}

static void register_audit(void)
{
      s_vpi_systf_data task = {0};
      task.type = vpiSysTask;
      task.tfname = "$audit_cells";
      task.calltf = audit;
      vpi_register_systf(&task);
}
void (*vlog_startup_routines[])(void) = {register_audit,0};

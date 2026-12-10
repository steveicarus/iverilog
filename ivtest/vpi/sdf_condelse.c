#include "vpi_user.h"

static PLI_INT32 audit(PLI_BYTE8*unused)
{
      (void)unused;
      vpiHandle cell = vpi_handle_by_name("tb.u",0);
      vpiHandle iter = vpi_iterate(vpiModPath,cell), path;
      unsigned defaults = 0, ordinary = 0;
      while (iter && (path = vpi_scan(iter))) {
            s_vpi_time vals[2] = {{0}};
            s_vpi_delay delay = {0};
            delay.da = vals;
            delay.time_type = vpiSimTime;
            delay.no_of_delays = 2;
            vpi_get_delays(path,&delay);
            int is_default = vpi_get(vpiModPathHasIfNone,path);
            unsigned expected = is_default ? 19 : 7;
            if (vals[0].low != expected || vals[1].low != expected || vals[0].high || vals[1].high) {
                  vpi_printf("FAILED readback of %s path\n",is_default ? "default" : "conditional");
                  vpi_control(vpiFinish,1);
                  return 0;
            }
            if (is_default) defaults++; else ordinary++;
      }
      if (defaults != 1 || ordinary != 1) {
            vpi_printf("FAILED default path identity\n");
            vpi_control(vpiFinish,1);
      }
      return 0;
}
static void register_audit(void)
{
      s_vpi_systf_data task = {0};
      task.type = vpiSysTask;
      task.tfname = "$audit_default";
      task.calltf = audit;
      vpi_register_systf(&task);
}
void (*vlog_startup_routines[])(void) = {register_audit,0};

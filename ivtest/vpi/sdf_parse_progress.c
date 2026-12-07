#include <stdlib.h>
#include "vpi_user.h"

static PLI_INT32 path_delays(ICARUS_VPI_CONST PLI_BYTE8 *unused)
{
      static const char *const names[] = {"top.first", "top.middle", "top.last_cell"};
      unsigned idx;
      (void)unused;
      for (idx = 0; idx < sizeof names / sizeof names[0]; ++idx) {
            vpiHandle scope = vpi_handle_by_name(names[idx], 0);
            vpiHandle iter = scope ? vpi_iterate(vpiModPath, scope) : 0;
            vpiHandle path = iter ? vpi_scan(iter) : 0;
            s_vpi_time times[2] = {{0}};
            s_vpi_delay delays = {0};
            if (!path || vpi_scan(iter)) exit(2);
            delays.da = times;
            delays.no_of_delays = 2;
            delays.time_type = vpiSimTime;
            vpi_get_delays(path, &delays);
            vpi_printf("PATH %s %u %u\n", names[idx],
                       (unsigned)times[0].low, (unsigned)times[1].low);
      }
      return 0;
}

static void register_delays(void)
{
      s_vpi_systf_data task = {0};
      task.type = vpiSysTask;
      task.tfname = "$path_delays";
      task.calltf = path_delays;
      vpi_register_systf(&task);
}

void (*vlog_startup_routines[])(void) = {register_delays, 0};

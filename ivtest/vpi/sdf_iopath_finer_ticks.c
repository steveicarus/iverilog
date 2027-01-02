#include <vpi_user.h>

static s_vpi_time times[12];

static vpiHandle get_path(s_vpi_delay*delays, PLI_INT32 time_type)
{
      vpiHandle iter = vpi_iterate(vpiModPath, vpi_handle_by_name("top.dut", 0));
      vpiHandle path = vpi_scan(iter);
      vpi_free_object(iter);

      delays->da = times;
      delays->no_of_delays = 12;
      delays->time_type = time_type;
      delays->mtm_flag = 0;
      delays->append_flag = 0;
      delays->pulsere_flag = 0;
      return path;
}

static int get_argument(vpiHandle call)
{
      vpiHandle args = vpi_iterate(vpiArgument, call);
      s_vpi_value value;
      value.format = vpiIntVal;
      vpi_get_value(vpi_scan(args), &value);
      vpi_free_object(args);
      return value.value.integer;
}

/* $set_path_delays(ticks): set all twelve delays in simulation ticks. */
static PLI_INT32 set_path_delays(ICARUS_VPI_CONST PLI_BYTE8 *unused)
{
      (void)unused;
      s_vpi_delay delays;
      vpiHandle path = get_path(&delays, vpiSimTime);
      int ticks = get_argument(vpi_handle(vpiSysTfCall, 0));
      for (unsigned idx = 0; idx < 12; idx += 1) {
            times[idx].type = vpiSimTime;
            times[idx].high = 0;
            times[idx].low = ticks;
      }
      vpi_put_delays(path, &delays);
      return 0;
}

/* $rewrite_path_delays: read the delays as real values and write them back. */
static PLI_INT32 rewrite_path_delays(ICARUS_VPI_CONST PLI_BYTE8 *unused)
{
      (void)unused;
      s_vpi_delay delays;
      vpiHandle path = get_path(&delays, vpiScaledRealTime);
      vpi_get_delays(path, &delays);
      vpi_put_delays(path, &delays);
      return 0;
}

/* $path_delay(idx): one delay in simulation ticks. */
static PLI_INT32 path_delay(ICARUS_VPI_CONST PLI_BYTE8 *unused)
{
      (void)unused;
      s_vpi_delay delays;
      vpiHandle call = vpi_handle(vpiSysTfCall, 0);
      vpiHandle path = get_path(&delays, vpiSimTime);
      s_vpi_value value;
      vpi_get_delays(path, &delays);
      value.format = vpiIntVal;
      value.value.integer = times[get_argument(call)].low;
      vpi_put_value(call, &value, 0, vpiNoDelay);
      return 0;
}

static void register_path_tasks(void)
{
      s_vpi_systf_data tf = {0};
      tf.type = vpiSysTask;
      tf.tfname = "$set_path_delays";
      tf.calltf = set_path_delays;
      vpi_register_systf(&tf);
      tf.tfname = "$rewrite_path_delays";
      tf.calltf = rewrite_path_delays;
      vpi_register_systf(&tf);
      tf.type = vpiSysFunc;
      tf.sysfunctype = vpiIntFunc;
      tf.tfname = "$path_delay";
      tf.calltf = path_delay;
      vpi_register_systf(&tf);
}

void (*vlog_startup_routines[])(void) = {register_path_tasks, 0};

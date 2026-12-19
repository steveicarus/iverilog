/*
 * Check the VPI object of a SystemVerilog string variable: it can be
 * found by name, has a name, full name and scope, answers the common
 * properties and can be written with a delay.
 */
#include <string.h>
#include <sv_vpi_user.h>

static PLI_INT32 calltf(PLI_BYTE8 *ud)
{
      vpiHandle s, scope;
      s_vpi_value val;
      s_vpi_time  tm;

      (void)ud;

      s = vpi_handle_by_name("test.s", NULL);
      if (!s) {
	    vpi_printf("FAILED: test.s not found by name\n");
	    return 0;
      }
      vpi_printf("type is %s\n",
                 vpi_get(vpiType, s) == vpiStringVar ? "vpiStringVar" : "other");
      vpi_printf("vpiName      %s\n", vpi_get_str(vpiName, s));
      vpi_printf("vpiFullName  %s\n", vpi_get_str(vpiFullName, s));
      vpi_printf("vpiSize      %d\n", (int)vpi_get(vpiSize, s));
      vpi_printf("vpiSigned    %d\n", (int)vpi_get(vpiSigned, s));
      vpi_printf("vpiAutomatic %d\n", (int)vpi_get(vpiAutomatic, s));
      scope = vpi_handle(vpiScope, s);
      vpi_printf("vpiScope     %s\n", scope ? vpi_get_str(vpiFullName, scope) : "(null)");
      scope = vpi_handle(vpiModule, s);
      vpi_printf("vpiModule    %s\n", scope ? vpi_get_str(vpiFullName, scope) : "(null)");

      val.format = vpiStringVal;
      vpi_get_value(s, &val);
      vpi_printf("value        %s\n", val.value.str);

      val.format = vpiStringVal;
      val.value.str = "delayed";
      tm.type = vpiSimTime;
      tm.high = 0;
      tm.low = 1;
      vpi_put_value(s, &val, &tm, vpiTransportDelay);
      return 0;
}

static void register_tf(void)
{
      s_vpi_systf_data tf;
      memset(&tf, 0, sizeof(tf));
      tf.type = vpiSysTask;
      tf.tfname = "$vpi_string_var";
      tf.calltf = calltf;
      vpi_register_systf(&tf);
}

void (*vlog_startup_routines[])(void) = { register_tf, 0 };

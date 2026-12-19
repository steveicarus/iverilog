/*
 * Check that vpi_handle_by_name() finds array words, including a word
 * of an array whose name starts with the name of another array, and the
 * objects declared after arrays in the same scope.
 */
#include <string.h>
#include <vpi_user.h>

static const char *names[] = {
      "test.mem", "test.mem[0]", "test.mem[3]", "test.mem[4]",
      "test.mem2", "test.mem2[1]", "test.mem2[4]", "test.mem2[0]",
      "test.nets[2]", "test.nets[3]", "test.rarr[1]",
      "test.big[0]", "test.big[999]", "test.big[1000]",
      "test.after", "test.nosuch", "test.me[0]", "test.mem[",
      0
};

static PLI_INT32 calltf(PLI_BYTE8 *ud)
{
      (void)ud;
      for (int i = 0; names[i]; i++) {
	    vpiHandle h = vpi_handle_by_name((PLI_BYTE8 *)names[i], NULL);
	    vpi_printf("%-16s -> %s\n", names[i],
	               h ? vpi_get_str(vpiFullName, h) : "(null)");
      }
      return 0;
}

static void register_tf(void)
{
      s_vpi_systf_data tf;
      memset(&tf, 0, sizeof(tf));
      tf.type = vpiSysTask;
      tf.tfname = "$vpi_by_name_array";
      tf.calltf = calltf;
      vpi_register_systf(&tf);
}

void (*vlog_startup_routines[])(void) = { register_tf, 0 };

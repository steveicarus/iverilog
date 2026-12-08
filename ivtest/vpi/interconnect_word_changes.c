/* Copyright (c) 2026 Jerry Zhong
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include <vpi_user.h>

static unsigned changes;

static PLI_INT32 changed(p_cb_data cb)
{
      (void)cb;
      ++changes;
      return 0;
}

static PLI_INT32 watch(PLI_BYTE8 *unused)
{
      (void)unused;
      vpiHandle args = vpi_iterate(vpiArgument, vpi_handle(vpiSysTfCall, 0));
      s_cb_data cb = {0};
      cb.reason = cbValueChange;
      cb.cb_rtn = changed;
      cb.obj = vpi_scan(args);
      vpi_register_cb(&cb);
      vpi_free_object(args);
      return 0;
}

static PLI_INT32 count(PLI_BYTE8 *unused)
{
      (void)unused;
      s_vpi_value value = {vpiIntVal, {0}};
      value.value.integer = (PLI_INT32)changes;
      vpi_put_value(vpi_handle(vpiSysTfCall, 0), &value, 0, vpiNoDelay);
      return 0;
}

static void install(void)
{
      s_vpi_systf_data tf = {0};
      tf.type = vpiSysTask;
      tf.tfname = "$watch_port_word";
      tf.calltf = watch;
      vpi_register_systf(&tf);

      tf.type = vpiSysFunc;
      tf.sysfunctype = vpiIntFunc;
      tf.tfname = "$port_word_changes";
      tf.calltf = count;
      vpi_register_systf(&tf);
}

void (*vlog_startup_routines[])(void) = {install, 0};

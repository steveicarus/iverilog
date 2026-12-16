/* Copyright (c) 2026 Jerry Zhong
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* Read the same handles before and after SDF and direct VPI writes. */
#include <string.h>
#include <vpi_user.h>

static vpiHandle held[3];
static unsigned failures;

static vpiHandle port(const char *scope, const char *name, int index)
{
      vpiHandle mod = vpi_handle_by_name(scope, NULL);
      vpiHandle ports = mod ? vpi_iterate(vpiPort, mod) : NULL, p;
      while (ports && (p = vpi_scan(ports))) {
            if (strcmp(vpi_get_str(vpiName, p), name)) continue;
            vpi_release_handle(ports);
            if (index < 0) return p;
            vpiHandle bits = vpi_iterate(vpiBit, p), b;
            while (bits && (b = vpi_scan(bits))) {
                  if (vpi_get(vpiBit, b) != index) continue;
                  vpi_release_handle(bits);
                  return b;
            }
            return NULL;
      }
      return NULL;
}

static PLI_INT32 access_path(PLI_BYTE8 *operation)
{
      vpiHandle call = vpi_handle(vpiSysTfCall, NULL);
      vpiHandle args = vpi_iterate(vpiArgument, call);
      s_vpi_value value = {0};
      int arg[3];
      value.format = vpiIntVal;
      for (unsigned i = 0; i < 3; ++i) {
            vpi_get_value(vpi_scan(args), &value);
            arg[i] = value.value.integer;
      }
      vpi_release_handle(args);

      const int bit = arg[0];
      vpiHandle src = port("test.src", "Q", bit);
      vpiHandle dst = port("test.left", "I", bit);
      vpiHandle path = src && dst ? vpi_handle_multi(vpiInterModPath, src, dst) : NULL;
      if (bit < -1 || bit > 1 || !path) {
            vpi_printf("FAIL: no INTERCONNECT for selection %d\n", bit);
            ++failures;
            return 0;
      }
      vpiHandle *saved = &held[bit+1];
      if (!*saved) *saved = path;
      if (!vpi_compare_objects(*saved, path)) {
            vpi_printf("FAIL: INTERCONNECT identity changed for selection %d\n", bit);
            ++failures;
            return 0;
      }

      s_vpi_time values[2] = {{0}};
      s_vpi_delay delays = {0};
      delays.da = values;
      delays.no_of_delays = 2;
      delays.time_type = vpiSimTime;
      if (operation) {
            for (unsigned i = 0; i < 2; ++i) {
                  values[i].type = vpiSimTime;
                  values[i].low = arg[i+1];
            }
            vpi_put_delays(*saved, &delays);
      } else {
            values[0].low = values[1].low = 999;
            vpi_get_delays(*saved, &delays);
            for (unsigned i = 0; i < 2; ++i) {
                  if (!values[i].high && values[i].low == (unsigned)arg[i+1]) continue;
                  vpi_printf("FAIL: selection %d slot %u got %u:%u expected %d\n",
                             bit, i, values[i].high, values[i].low, arg[i+1]);
                  ++failures;
            }
      }
      return 0;
}

/* Inspect every published word, including intermediate values in one time slot. */
static PLI_INT32 word_changed(p_cb_data cb)
{
      const unsigned t = cb->time->low;
      if (t != 2 && t != 3 && t != 114) return 0;
      const char *want = t == 2 ? "11" : "00";
      if (strcmp(cb->value->value.str, want)) {
            vpi_printf("FAIL: receiver exposed %s at %u ps, expected %s\n",
                       cb->value->value.str, t, want);
            ++failures;
      }
      return 0;
}

static PLI_INT32 observe_word(p_cb_data unused)
{
      (void)unused;
      static s_vpi_value value;
      static s_vpi_time time;
      s_cb_data cb = {0};
      value.format = vpiBinStrVal;
      time.type = vpiSimTime;
      cb.reason = cbValueChange;
      cb.cb_rtn = word_changed;
      cb.obj = vpi_handle_by_name("test.left.I", NULL);
      cb.value = &value;
      cb.time = &time;
      if (!cb.obj || !vpi_register_cb(&cb)) {
            vpi_printf("FAIL: missing receiver callback\n");
            ++failures;
      }
      return 0;
}

static PLI_INT32 checks_ok(PLI_BYTE8 *unused)
{
      (void)unused;
      s_vpi_value value = {0};
      value.format = vpiIntVal;
      value.value.integer = failures == 0;
      vpi_put_value(vpi_handle(vpiSysTfCall, NULL), &value, NULL, vpiNoDelay);
      return 0;
}

static void register_test(void)
{
      s_cb_data cb = {0};
      cb.reason = cbStartOfSimulation;
      cb.cb_rtn = observe_word;
      vpi_register_cb(&cb);
      s_vpi_systf_data task = {0};
      task.type = vpiSysTask;
      task.calltf = access_path;
      task.tfname = "$check_vector_path";
      vpi_register_systf(&task);
      task.tfname = "$write_vector_path";
      task.user_data = "write";
      vpi_register_systf(&task);
      task.type = vpiSysFunc;
      task.sysfunctype = vpiIntFunc;
      task.calltf = checks_ok;
      task.tfname = "$vector_paths_ok";
      task.user_data = NULL;
      vpi_register_systf(&task);
}

void (*vlog_startup_routines[])(void) = {register_test, NULL};

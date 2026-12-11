/* Copyright (c) 2026 Jerry Zhong
 * SPDX-License-Identifier: GPL-2.0-or-later */
#include <stdio.h>
#include <string.h>
#include <vpi_user.h>

struct change { unsigned tick, word; };
static const struct change plain[] = {{0,0}, {20,3}, {40,0}, {60,3}, {80,0}, {100,3}};
static const struct change delayed[] = {
      {0,0}, {20,3}, {40,0}, {60,3}, {80,1}, {87,0}, {100,2}, {105,3}
};
struct trace {
      const char *name;
      const struct change *expected;
      size_t count, seen;
};
#define TRACE(name, seq) {name, seq, sizeof(seq)/sizeof(seq[0]), 0}
static struct trace pins[] = {
      TRACE("top.src.Q", plain), TRACE("top.left.I", delayed), TRACE("top.peer.I", plain)
};
static unsigned errors;
static vpiHandle path;

static PLI_INT32 on_change(p_cb_data cb)
{
      struct trace *pin = (struct trace *)cb->user_data;
      const size_t i = pin->seen++;
      unsigned word = cb->value->value.vector[0].aval & 3;
      if (i >= pin->count || cb->time->high || cb->time->low != pin->expected[i].tick ||
          cb->value->value.vector[0].bval || word != pin->expected[i].word) {
            vpi_printf("%s event %u at %u: got %u (unknown mask %u)\n", pin->name,
                       (unsigned)i, cb->time->low, word, cb->value->value.vector[0].bval);
            ++errors;
      }
      return 0;
}

static vpiHandle bit_zero(const char *instance, const char *name)
{
      vpiHandle scope = vpi_handle_by_name(instance, 0);
      vpiHandle ports = scope ? vpi_iterate(vpiPort, scope) : 0;
      vpiHandle port;
      while (ports && (port = vpi_scan(ports))) {
            if (strcmp(vpi_get_str(vpiName, port), name)) continue;
            vpi_free_object(ports);
            vpiHandle bits = vpi_iterate(vpiBit, port), bit;
            while (bits && (bit = vpi_scan(bits))) {
                  if (vpi_get(vpiBit, bit) != 0) continue;
                  vpi_free_object(bits);
                  return bit;
            }
            break;
      }
      return 0;
}

static PLI_INT32 lookup(p_cb_data cb)
{
      (void)cb;
      vpiHandle from = bit_zero("top.src", "Q"), to = bit_zero("top.left", "I");
      path = from && to ? vpi_handle_multi(vpiInterModPath, from, to) : 0;
      if (!path || path != vpi_handle_multi(vpiInterModPath, from, to)) {
            vpi_printf("Missing or unstable bit path\n");
            ++errors;
      } else {
            s_vpi_time values[2] = {{0}};
            s_vpi_delay delays = {0};
            delays.da = values; delays.no_of_delays = 2; delays.time_type = vpiSimTime;
            vpi_get_delays(path, &delays);
            if (values[0].high || values[0].low || values[1].high || values[1].low) {
                  vpi_printf("An unwritten bit did not read as zero\n");
                  ++errors;
            }
      }
      return 0;
}

static PLI_INT32 annotate(p_cb_data cb)
{
      (void)cb;
      if (path) {
            s_vpi_time values[2] = {{vpiSimTime,0,5,0}, {vpiSimTime,0,7,0}};
            s_vpi_delay delays = {0};
            delays.da = values; delays.no_of_delays = 2; delays.time_type = vpiSimTime;
            vpi_put_delays(path, &delays);
      }
      return 0;
}

static PLI_INT32 finish(p_cb_data cb)
{
      (void)cb;
      for (unsigned i = 0; i < 3; ++i) {
            if (pins[i].seen != pins[i].count) {
                  vpi_printf("%s: saw %u events, expected %u\n", pins[i].name,
                             (unsigned)pins[i].seen, (unsigned)pins[i].count);
                  ++errors;
            }
      }
      if (!errors) vpi_printf("PASSED\n");
      return 0;
}

static PLI_INT32 start(p_cb_data cb)
{
      (void)cb;
      static s_vpi_time tick = {vpiSimTime,0,0,0};
      static s_vpi_value word = {vpiVectorVal, {0}};
      s_cb_data hook = {0};
      hook.reason = cbValueChange; hook.cb_rtn = on_change; hook.time = &tick; hook.value = &word;
      for (unsigned i = 0; i < 3; ++i) {
            hook.obj = vpi_handle_by_name(pins[i].name, 0);
            if (!hook.obj) { vpi_printf("Missing %s\n", pins[i].name); ++errors; continue; }
            hook.user_data = (PLI_BYTE8 *)&pins[i];
            vpi_register_cb(&hook);
      }
      s_vpi_time when = {vpiSimTime,0,4,0};
      s_cb_data later = {0};
      later.reason = cbAfterDelay; later.cb_rtn = lookup; later.time = &when;
      vpi_register_cb(&later);
      later.cb_rtn = annotate; when.low = 65;
      vpi_register_cb(&later);
      return 0;
}

static void install(void)
{
      s_cb_data cb = {0};
      cb.reason = cbStartOfSimulation; cb.cb_rtn = start;
      vpi_register_cb(&cb);
      cb.reason = cbEndOfSimulation; cb.cb_rtn = finish;
      vpi_register_cb(&cb);
}
void (*vlog_startup_routines[])(void) = {install, 0};

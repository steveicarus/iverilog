/*
 * Copyright (c) 2005-2026 Stephen Williams <steve@icarus.com>
 *
 *    This source code is free software; you can redistribute it
 *    and/or modify it in source code form under the terms of the GNU
 *    General Public License as published by the Free Software
 *    Foundation; either version 2 of the License, or (at your option)
 *    any later version.
 *
 *    This program is distributed in the hope that it will be useful,
 *    but WITHOUT ANY WARRANTY; without even the implied warranty of
 *    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *    GNU General Public License for more details.
 *
 *    You should have received a copy of the GNU General Public License
 *    along with this program; if not, write to the Free Software
 *    Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301, USA.
 */

#include "delay.h"
#include "part.h"
#include "schedule.h"
#include "vpi_priv.h"
#include "vvp_net_sig.h"
#include "config.h"
#ifdef CHECK_WITH_VALGRIND
#include "vvp_cleanup.h"
#endif
#include <iostream>
#include <cstdlib>
#include <algorithm>
#include <list>
#include <memory>
#include <vector>
#include <unordered_set>
#include <cassert>
#include <cmath>
#include "ivl_alloc.h"

using namespace std;

void vvp_delay_t::calculate_min_delay_()
{
      min_delay_ = rise_;
      if (fall_ < min_delay_)
	    min_delay_ = fall_;
      if (ignore_decay_) decay_ = min_delay_;
      else if (decay_ < min_delay_)
	    min_delay_ = decay_;
}

vvp_delay_t::vvp_delay_t(vvp_time64_t rise, vvp_time64_t fall)
{
      rise_ = rise;
      fall_ = fall;
      decay_= fall < rise? fall : rise;
      min_delay_ = decay_;
      ignore_decay_ = false;
}

vvp_delay_t::vvp_delay_t(vvp_time64_t rise, vvp_time64_t fall, vvp_time64_t decay)
{
      rise_ = rise;
      fall_ = fall;
      decay_= decay;
      ignore_decay_ = false;

      calculate_min_delay_();
}

void vvp_delay_t::set_ignore_decay()
{
      ignore_decay_ = true;

      calculate_min_delay_();
}

vvp_delay_t::~vvp_delay_t()
{
}

vvp_time64_t vvp_delay_t::get_delay(vvp_bit4_t from, vvp_bit4_t to)
{
      switch (from) {
	  case BIT4_0:
	    switch (to) {
		case BIT4_0: return 0;
		case BIT4_1: return rise_;
		case BIT4_X: return min_delay_;
		case BIT4_Z: return decay_;
	    }
	    break;
	  case BIT4_1:
	    switch (to) {
		case BIT4_0: return fall_;
		case BIT4_1: return 0;
		case BIT4_X: return min_delay_;
		case BIT4_Z: return decay_;
	    }
	    break;
	  case BIT4_X:
	    switch (to) {
		case BIT4_0: return fall_;
		case BIT4_1: return rise_;
		case BIT4_X: return 0;
		case BIT4_Z: return decay_;
	    }
	    break;
	  case BIT4_Z:
	    switch (to) {
		case BIT4_0: return fall_;
		case BIT4_1: return rise_;
		case BIT4_X: return min_delay_;
		case BIT4_Z: return 0;
	    }
	    break;
      }

      assert(0);
      return 0;
}

vvp_time64_t vvp_delay_t::get_min_delay() const
{
      return min_delay_;
}

void vvp_delay_t::set_rise(vvp_time64_t val)
{
      rise_ = val;
      if (val < min_delay_) {
	    min_delay_ = val;
	    if (ignore_decay_) decay_ = val;
      } else
	    calculate_min_delay_();
}

void vvp_delay_t::set_fall(vvp_time64_t val)
{
      fall_ = val;
      if (val < min_delay_) {
	    min_delay_ = val;
	    if (ignore_decay_) decay_ = val;
      } else
	    calculate_min_delay_();
}

void vvp_delay_t::set_decay(vvp_time64_t val)
{
      assert(!ignore_decay_);

      decay_ = val;
      if (val < min_delay_)
	    min_delay_ = val;
      else
	    calculate_min_delay_();
}

vvp_fun_delay::vvp_fun_delay(vvp_net_t*n, unsigned width, const vvp_delay_t&d)
: net_(n), delay_(d)
{
      cur_real_ = 0.0;
      if (width > 0) {
            cur_vec4_ = vvp_vector4_t(width, BIT4_X);
            cur_vec8_ = vvp_vector8_t(cur_vec4_, 6, 6);
            schedule_init_propagate(net_, cur_vec4_);
      } else {
            schedule_init_propagate(net_, cur_real_);
      }
      list_ = 0;
      type_ = UNKNOWN_DELAY;
      initial_ = true;
	// Calculate the values used when converting variable delays
	// to simulation time units.
      const __vpiScope*scope = vpip_peek_current_scope();

      int powr = scope->time_units - scope->time_precision;
      round_ = 1;
      for (int lp = 0; lp < powr; lp += 1) round_ *= 10;

      powr = scope->time_precision - vpip_get_time_precision();
      scale_ = 1;
      for (int lp = 0; lp < powr; lp += 1) scale_ *= 10;
}

vvp_fun_delay::~vvp_fun_delay()
{
      while (struct event_*cur = dequeue_())
	    delete cur;
}

bool vvp_fun_delay::clean_pulse_events_(vvp_time64_t use_delay,
                                        const vvp_vector4_t&bit)
{
      if (list_ == 0) return false;

	/* If the most recent event and the new event have the same
	 * value then we need to skip the new event. */
      if (list_->next->ptr_vec4.eeq(bit)) return true;

      clean_pulse_events_(use_delay);
      return false;
}

bool vvp_fun_delay::clean_pulse_events_(vvp_time64_t use_delay,
                                        const vvp_vector8_t&bit)
{
      if (list_ == 0) return false;

	/* If the most recent event and the new event have the same
	 * value then we need to skip the new event. */
      if (list_->next->ptr_vec8.eeq(bit)) return true;

      clean_pulse_events_(use_delay);
      return false;
}

bool vvp_fun_delay::clean_pulse_events_(vvp_time64_t use_delay,
                                        double bit)
{
      if (list_ == 0) return false;

	/* If the most recent event and the new event have the same
	 * value then we need to skip the new event. */
      if (list_->next->ptr_real == bit) return true;

      clean_pulse_events_(use_delay);
      return false;
}

void vvp_fun_delay::clean_pulse_events_(vvp_time64_t use_delay)
{
      assert(list_ != 0);

      do {
	    struct event_*cur = list_->next;
	      /* If this event is far enough from the event I'm about
	         to create, then that scheduled event is not a pulse
	         to be eliminated, so we're done. */
	    if (cur->sim_time+use_delay <= use_delay+schedule_simtime())
		  break;

	    if (list_ == cur)
		  list_ = 0;
	    else
		  list_->next = cur->next;
	    delete cur;
      } while (list_);
}

/*
 * FIXME: this implementation currently only uses the maximum delay
 * from all the bit changes in the vectors. If there are multiple
 * changes with different delays, then the results would be
 * wrong. What should happen is that if there are multiple changes,
 * multiple vectors approaching the result should be scheduled.
 */
void vvp_fun_delay::recv_vec4(vvp_net_ptr_t port, const vvp_vector4_t&bit,
                              vvp_context_t)
{
      if (port.port() > 0) {
	      // Get the integer value of the bit vector, or 0 if
	      // there are X or Z bits.
	    vvp_time64_t bval = 0;
	      // The following does not work correctly for negative values.
	      // They should be sign extended to 64 bits (1364-2001 9.7.1).
	    vector4_to_value(bit, bval);
	      // Integer values do not need to be rounded so just scale them.
	    vvp_time64_t val = bval * round_ * scale_;

	    switch (port.port()) {
		case 1:
		  delay_.set_rise(val);
		  return;
		case 2:
		  delay_.set_fall(val);
		  return;
		case 3:
		  delay_.set_decay(val);
		  return;
	    }
	    return;
      }

      vvp_time64_t use_delay;
	/* This is an initial value so it needs to be compared to all the
	   bits (the order the bits are changed is not deterministic). */
      if (initial_) {
	    type_ = VEC4_DELAY;
            cur_vec8_ = vvp_vector8_t(vvp_vector4_t(0, BIT4_X), 6, 6);
	    vvp_bit4_t cur_val = cur_vec4_.value(0);
	    use_delay = delay_.get_delay(cur_val, bit.value(0));
	    for (unsigned idx = 1 ;  idx < bit.size() ;  idx += 1) {
		  vvp_time64_t tmp;
		  tmp = delay_.get_delay(cur_val, bit.value(idx));
		  if (tmp > use_delay) use_delay = tmp;
	    }
      } else {
	    assert(type_ == VEC4_DELAY);

	      // Use as a reference for calculating the delay the
	      // current value of the output. Detect and handle the
	      // special case that the event list contains the current
	      // value as a zero-delay-remaining event.
	    const vvp_vector4_t&use_vec4 = (list_ && list_->next->sim_time == schedule_simtime())? list_->next->ptr_vec4 : cur_vec4_;

	      /* How many bits to compare? */
	    unsigned use_wid = use_vec4.size();
	    if (bit.size() < use_wid) use_wid = bit.size();

	      /* Scan the vectors looking for delays. Select the maximum
	         delay encountered. */
	    use_delay = delay_.get_delay(use_vec4.value(0), bit.value(0));

	    for (unsigned idx = 1 ;  idx < use_wid ;  idx += 1) {
		  vvp_time64_t tmp;
		  tmp = delay_.get_delay(use_vec4.value(idx), bit.value(idx));
		  if (tmp > use_delay) use_delay = tmp;
	    }
      }

      /* what *should* happen here is we check to see if there is a
         transaction in the queue. This would be a pulse that needs to be
         eliminated. */
      if (clean_pulse_events_(use_delay, bit)) return;

      vvp_time64_t use_simtime = schedule_simtime() + use_delay;

	/* And propagate it. */
      if (use_delay == 0 && list_ == 0) {
	    cur_vec4_ = bit;
	    initial_ = false;
	    net_->send_vec4(cur_vec4_, 0);
      } else {
	    struct event_*cur = new struct event_(use_simtime);
	    cur->run_run_ptr = &vvp_fun_delay::run_run_vec4_;
	    cur->ptr_vec4 = bit;
	    enqueue_(cur);
	    schedule_generic(this, use_delay, false);
      }
}

void vvp_fun_delay::recv_vec4_pv(vvp_net_ptr_t ptr, const vvp_vector4_t&bit,
			         unsigned base, unsigned vwid, vvp_context_t ctx)
{
      recv_vec4_pv_(ptr, bit, base, vwid, ctx);
}

/* See the recv_vec4 comment above. */
void vvp_fun_delay::recv_vec8(vvp_net_ptr_t port, const vvp_vector8_t&bit)
{
      assert(port.port() == 0);

      vvp_time64_t use_delay;
	/* This is an initial value so it needs to be compared to all the
	   bits (the order the bits are changed is not deterministic). */
      if (initial_) {
	    type_ = VEC8_DELAY;
            cur_vec4_ = vvp_vector4_t(0, BIT4_X);
	    vvp_bit4_t cur_val = cur_vec8_.value(0).value();
	    use_delay = delay_.get_delay(cur_val, bit.value(0).value());
	    for (unsigned idx = 1 ;  idx < bit.size() ;  idx += 1) {
		  vvp_time64_t tmp;
		  tmp = delay_.get_delay(cur_val, bit.value(idx).value());
		  if (tmp > use_delay) use_delay = tmp;
	    }
      } else {
	    assert(type_ == VEC8_DELAY);

	      // Use as a reference for calculating the delay the
	      // current value of the output. Detect and handle the
	      // special case that the event list contains the current
	      // value as a zero-delay-remaining event.
	    const vvp_vector8_t&use_vec8 = (list_ && list_->next->sim_time == schedule_simtime())? list_->next->ptr_vec8 : cur_vec8_;

	      /* How many bits to compare? */
	    unsigned use_wid = use_vec8.size();
	    if (bit.size() < use_wid) use_wid = bit.size();

	      /* Scan the vectors looking for delays. Select the maximum
	         delay encountered. */
	    use_delay = delay_.get_delay(use_vec8.value(0).value(),
	                                 bit.value(0).value());

	    for (unsigned idx = 1 ;  idx < use_wid ;  idx += 1) {
		  vvp_time64_t tmp;
		  tmp = delay_.get_delay(use_vec8.value(idx).value(),
		                         bit.value(idx).value());
		  if (tmp > use_delay) use_delay = tmp;
	    }
      }

      /* what *should* happen here is we check to see if there is a
         transaction in the queue. This would be a pulse that needs to be
         eliminated. */
      if (clean_pulse_events_(use_delay, bit)) return;

      vvp_time64_t use_simtime = schedule_simtime() + use_delay;

	/* And propagate it. */
      if (use_delay == 0 && list_ == 0) {
	    cur_vec8_ = bit;
	    initial_ = false;
	    net_->send_vec8(cur_vec8_);
      } else {
	    struct event_*cur = new struct event_(use_simtime);
	    cur->ptr_vec8 = bit;
	    cur->run_run_ptr = &vvp_fun_delay::run_run_vec8_;
	    enqueue_(cur);
	    schedule_generic(this, use_delay, false);
      }
}

void vvp_fun_delay::recv_vec8_pv(vvp_net_ptr_t ptr, const vvp_vector8_t&bit,
			         unsigned base, unsigned vwid)
{
      recv_vec8_pv_(ptr, bit, base, vwid);
}

void vvp_fun_delay::recv_real(vvp_net_ptr_t port, double bit,
                              vvp_context_t)
{
      if (port.port() > 0) {
	    /* If the port is not 0, then this is a delay value that
	    should be rounded and converted to an integer delay. */
	    vvp_time64_t val = 0;
	    if (bit > -0.5) {
		  val = (vvp_time64_t) (bit * round_ + 0.5) * scale_;
	    } else if (bit != bit) {
		    // For a NaN we use the default (0).
	    } else {
		  vvp_vector4_t vec4(8*sizeof(vvp_time64_t),
		                     floor(-bit * round_ + 0.5) * -1 * scale_);
		  vector4_to_value(vec4, val);
	    }

	    switch (port.port()) {
		case 1:
		  delay_.set_rise(val);
		  return;
		case 2:
		  delay_.set_fall(val);
		  return;
		case 3:
		  delay_.set_decay(val);
		  return;
	    }
	    return;
      }

      if (initial_) {
	    type_ = REAL_DELAY;
            cur_vec4_ = vvp_vector4_t(0, BIT4_X);
            cur_vec8_ = vvp_vector8_t(cur_vec4_, 6, 6);
      } else assert(type_ == REAL_DELAY);

      vvp_time64_t use_delay;
      use_delay = delay_.get_min_delay();

      /* Eliminate glitches. */
      if (clean_pulse_events_(use_delay, bit)) return;

      /* This must be done after cleaning pulses to avoid propagating
       * an incorrect value. */
      if (cur_real_ == bit) return;

      vvp_time64_t use_simtime = schedule_simtime() + use_delay;

      if (use_delay == 0 && list_ == 0) {
	    cur_real_ = bit;
	    initial_ = false;
	    net_->send_real(cur_real_, 0);
      } else {
	    struct event_*cur = new struct event_(use_simtime);
	    cur->run_run_ptr = &vvp_fun_delay::run_run_real_;
	    cur->ptr_real = bit;
	    enqueue_(cur);

	    schedule_generic(this, use_delay, false);
      }
}

void vvp_fun_delay::run_run()
{
      vvp_time64_t sim_time = schedule_simtime();
      if (list_ == 0 || list_->next->sim_time > sim_time)
	    return;

      struct event_*cur = dequeue_();
      if (cur == 0)
	    return;

      (this->*(cur->run_run_ptr))(cur);
      initial_ = false;
      delete cur;
}

void vvp_fun_delay::run_run_vec4_(const struct event_*cur)
{
      cur_vec4_ = cur->ptr_vec4;
      net_->send_vec4(cur_vec4_, 0);
}

void vvp_fun_delay::run_run_vec8_(const struct vvp_fun_delay::event_*cur)
{
      cur_vec8_ = cur->ptr_vec8;
      net_->send_vec8(cur_vec8_);
}

void vvp_fun_delay::run_run_real_(const struct vvp_fun_delay::event_*cur)
{
      cur_real_ = cur->ptr_real;
      net_->send_real(cur_real_, 0);
}

// Keep functional requests separate from values already delivered. Each
// surviving scalar transaction owns its value and scheduled delivery time.
struct modpath_scalar_state {
      __vpiModPath* const path;
      vvp_bit4_t delivered;
      list<modpath_scalar_event*> pending;
      explicit modpath_scalar_state(__vpiModPath*owner)
      : path(owner), delivered(BIT4_X) { }
};

// The VPI delay device models the existing functor, not the individual
// specify arcs which supply its delay values.
class modpath_delay_term : public __vpiHandle, public vvp_vpi_callback {
    public:
      modpath_delay_term(modpath_delay_device&device, bool input)
      : device_(device), input_(input) { }

#ifdef CHECK_WITH_VALGRIND
      ~modpath_delay_term() override { clear_all_callbacks(); }
#endif

      int get_type_code() const override { return vpiDelayTerm; }
      int vpi_get(int code) override
      { return code == vpiDelayType ? vpiModPathDelay : vpiUndefined; }
      char* vpi_get_str(int code) override;
      vpiHandle vpi_handle(int code) override;
      void vpi_get_value(p_vpi_value value) override;
      void get_value(p_vpi_value value) override { vpi_get_value(value); }
      void value_changed() { run_vpi_callbacks(); }

    private:
      modpath_delay_device&device_;
      const bool input_;
};

class modpath_delay_device : public __vpiHandle {
    public:
      explicit modpath_delay_device(__vpiModPath&owner)
      : path(owner), in_term(*this, true), out_term(*this, false) { }

      int get_type_code() const override { return vpiDelayDevice; }
      int vpi_get(int code) override
      { return code == vpiDelayType ? vpiModPathDelay : vpiUndefined; }
      char* vpi_get_str(int code) override;
      vpiHandle vpi_handle(int code) override;

      __vpiModPath&path;
      modpath_delay_term in_term;
      modpath_delay_term out_term;
};

char* modpath_delay_term::vpi_get_str(int code)
{
      if (code == vpiType) return simple_set_rbuf_str("vpiDelayTerm");
      if (code == vpiDelayType) return simple_set_rbuf_str("vpiModPathDelay");
      return nullptr;
}

vpiHandle modpath_delay_term::vpi_handle(int code)
{
      return code == vpiDelayDevice ? &device_ : nullptr;
}

void modpath_delay_term::vpi_get_value(p_vpi_value value)
{
      const auto*fun = device_.path.modpath;
      const vvp_bit4_t bit = input_ ? fun->cur_vec4_.value(0)
                                    : fun->scalar_->delivered;
      if (value->format == vpiObjTypeVal) value->format = vpiScalarVal;
      vpip_vec4_get_value(vvp_vector4_t(1, bit), 1, false, value);
}

value_callback* vpip_make_delay_term_callback(p_cb_data data)
{
      auto*term = dynamic_cast<modpath_delay_term*>(data->obj);
      assert(term);
      auto*callback = new value_callback(data);
      term->add_vpi_callback(callback);
      return callback;
}

char* modpath_delay_device::vpi_get_str(int code)
{
      if (code == vpiType) return simple_set_rbuf_str("vpiDelayDevice");
      if (code == vpiDelayType) return simple_set_rbuf_str("vpiModPathDelay");
      return nullptr;
}

vpiHandle modpath_delay_device::vpi_handle(int code)
{
      switch (code) {
	  case vpiInTerm: return &in_term;
	  case vpiOutTerm: return &out_term;
	  case vpiModule: return vpip_module(path.scope);
      }
      return nullptr;
}

vpiHandle vvp_fun_modpath::iterate_driver()
{
      if (!scalar_) return nullptr;
      auto&path = *scalar_->path;
      const auto*out = dynamic_cast<__vpiSignal*>(path.path_term_out.expr);
      if (!out || out->get_type_code() != vpiNet || out->is_netarray ||
          out->vec_flag || out->node != net_)
	    return nullptr;

      if (!path.delay_device) path.delay_device = new modpath_delay_device(path);
      auto*args = static_cast<vpiHandle*>(malloc(sizeof(vpiHandle)));
      args[0] = &path.delay_device->out_term;
      return vpip_make_iterator(1, args, true);
}

struct modpath_event_registry;
struct modpath_scalar_event : public vvp_gen_event_s {
      modpath_scalar_event(vvp_fun_modpath*, vvp_bit4_t, vvp_time64_t);
      ~modpath_scalar_event() override;
      void run_run() override;
      void detach();

      vvp_fun_modpath*owner;
      const vvp_bit4_t target;
      const vvp_time64_t due;
      list<modpath_scalar_event*>::iterator pending;
      list<modpath_scalar_event*>::iterator lifetime;
      modpath_event_registry&registry;
};

// The generic scheduler deletes dispatched payloads, but does not dispatch
// future events after $finish. Keep those payloads until post-simulation
// cleanup, independently of whether they remain in an owner's pending list.
struct modpath_event_registry {
      list<modpath_scalar_event*> outstanding;
      modpath_event_registry();
      ~modpath_event_registry() { cleanup(); }
      void cleanup()
      {
            while (!outstanding.empty()) delete outstanding.front();
      }
      static PLI_INT32 postsim(p_cb_data);
};

static modpath_event_registry&modpath_registry()
{
      static modpath_event_registry registry;
      return registry;
}

modpath_event_registry::modpath_event_registry()
{
      s_cb_data cb = {};
      cb.reason = cbEndOfSimulation;
      cb.cb_rtn = postsim;
      cb.user_data = reinterpret_cast<PLI_BYTE8*>(this);
      vpiHandle handle = vpi_register_cb(&cb);
      assert(handle);
}

PLI_INT32 modpath_event_registry::postsim(p_cb_data cb)
{
      // Final blocks have run and the scheduler will not dispatch again.
      const_cast<modpath_event_registry*>(
            reinterpret_cast<const modpath_event_registry*>(cb->user_data))->cleanup();
      return 0;
}

modpath_scalar_event::modpath_scalar_event(vvp_fun_modpath*o, vvp_bit4_t v,
                                         vvp_time64_t when)
: owner(o), target(v), due(when), registry(modpath_registry())
{
      owner->scalar_->pending.push_back(this);
      pending = --owner->scalar_->pending.end();
      registry.outstanding.push_back(this);
      lifetime = --registry.outstanding.end();
}

void modpath_scalar_event::detach()
{
      if (!owner) return;
      owner->scalar_->pending.erase(pending);
      owner = 0;
}

modpath_scalar_event::~modpath_scalar_event()
{
      detach();
      registry.outstanding.erase(lifetime);
}

void modpath_scalar_event::run_run()
{
      if (!owner) return; // A canceled callback cannot deliver a newer request.
      assert(schedule_simtime() == due);
      vvp_fun_modpath*o = owner;
      detach();
      const bool changed = o->scalar_->delivered != target;
      o->scalar_->delivered = target;
      // Observe the device output before forwarding through the public
      // net's filter, which may replace the value while it is forced.
      if (changed && o->scalar_->path->delay_device)
	    o->scalar_->path->delay_device->out_term.value_changed();
      o->net_->send_vec4(vvp_vector4_t(1, target), 0);
      // The generic scheduler deletes this payload after return.
}

void vvp_fun_modpath::scalar_request_(vvp_bit4_t value, vvp_time64_t delay,
                                    vvp_time64_t reject_limit)
{
      const vvp_time64_t due = schedule_simtime() + delay;
      cur_vec4_.set_bit(0, value);

      // Default pulse rejection uses the trailing transition's full path
      // delay. Reject negative or shorter nominal output pulses; equality
      // survives. Canceled payloads remain scheduler-owned until dispatched.
      while (!scalar_->pending.empty()) {
            modpath_scalar_event*p = scalar_->pending.back();
            if (due >= p->due && due - p->due >= reject_limit) break;
            p->detach();
      }

      // A due-now transaction is still the projected output until it runs.
      const vvp_bit4_t base = scalar_->pending.empty() ? scalar_->delivered
                            : scalar_->pending.back()->target;
      if (value != base) {
	    auto*event = new modpath_scalar_event(this, value, due);
	    schedule_generic(event, delay, false, true, true);
      }

      // The input changes even if no corresponding output event survives.
      if (scalar_->path->delay_device)
	    scalar_->path->delay_device->in_term.value_changed();
}

vvp_fun_modpath::vvp_fun_modpath(vvp_net_t*net, unsigned width, __vpiModPath*path)
: net_(net), cur_vec4_(vvp_vector4_t(width, BIT4_X)),
  scalar_(width == 1 ? new modpath_scalar_state(path) : 0),
  src_list_(0), ifnone_list_(0)
{
      schedule_init_propagate(net_, cur_vec4_);
}

vvp_fun_modpath::~vvp_fun_modpath()
{
      if (scalar_) {
            while (!scalar_->pending.empty()) scalar_->pending.back()->detach();
            delete scalar_;
      }
	// Delete the source probes.
      while (src_list_) {
	    vvp_fun_modpath_src*tmp = src_list_;
	    src_list_ = tmp->next_;
	    delete tmp;
      }
      while (ifnone_list_) {
	    vvp_fun_modpath_src*tmp = ifnone_list_;
	    ifnone_list_ = tmp->next_;
	    delete tmp;
      }
}

void vvp_fun_modpath::add_modpath_src(vvp_fun_modpath_src*that, bool ifnone,
                                      const __vpiModPathTerm*input)
{
      assert(that->next_ == 0);
      that->input_ = input;
      if (ifnone) {
	    that->next_ = ifnone_list_;
	    ifnone_list_ = that;
      } else {
	    that->next_ = src_list_;
	    src_list_ = that;
      }
}

static vvp_time64_t delay_from_edge(vvp_bit4_t a, vvp_bit4_t b,
                                           vvp_time64_t const array[12])
{
      typedef delay_edge_t bit4_table4[4];
      static const bit4_table4 edge_table[4] = {
	    { DELAY_EDGE_01, DELAY_EDGE_01, DELAY_EDGE_0z, DELAY_EDGE_0x },
	    { DELAY_EDGE_10, DELAY_EDGE_10, DELAY_EDGE_1z, DELAY_EDGE_1x },
	    { DELAY_EDGE_z0, DELAY_EDGE_z1, DELAY_EDGE_z0, DELAY_EDGE_zx },
	    { DELAY_EDGE_x0, DELAY_EDGE_x1, DELAY_EDGE_xz, DELAY_EDGE_x0 }
      };

      return array[ edge_table[a][b] ];
}

void vvp_fun_modpath::recv_vec4(vvp_net_ptr_t port, const vvp_vector4_t&bit,
                                vvp_context_t)
{
	/* Only the first port is used. */
      if (port.port() > 0)
	    return;

      if (cur_vec4_.eeq(bit))
	    return;

	/* Select a time delay source that applies. Notice that there
	   may be multiple delay sources that apply, so collect all
	   the candidates into a list first. */
      list<vvp_fun_modpath_src*>candidate_list;
      vvp_time64_t candidate_wake_time = 0;
      for (vvp_fun_modpath_src*cur = src_list_ ;  cur ;  cur=cur->next_) {
	      /* A zero timestamp can also be a real edge at time zero. */
	    if (!cur->condition_flag_ || cur->waiting_for_edge_)
		  continue;

	    if (candidate_list.empty()) {
		  candidate_list.push_back(cur);
		  candidate_wake_time = cur->wake_time_;
	    } else if (cur->wake_time_ == candidate_wake_time) {
		  candidate_list.push_back(cur);
	    } else if (cur->wake_time_ > candidate_wake_time) {
		  candidate_list.assign(1, cur);
		  candidate_wake_time = cur->wake_time_;
	    } else {
		  continue; /* Skip this entry. */
	    }
      }

      if (ifnone_list_) {
            // Only a corresponding path from the same formal input can
            // suppress a default at the same source-event time. Terminals
            // have been resolved by the time simulation begins.
            std::unordered_set<vpiHandle> active_inputs;
            for (const auto*src : candidate_list)
                  active_inputs.insert(src->input_->expr);
            const vvp_time64_t ordinary_time = candidate_wake_time;

            for (auto*cur = ifnone_list_; cur; cur = cur->next_) {
                  if (cur->waiting_for_edge_) continue;
                  if (cur->wake_time_ == ordinary_time &&
                      active_inputs.count(cur->input_->expr)) continue;
                  if (candidate_list.empty() || cur->wake_time_ > candidate_wake_time) {
                        candidate_list.assign(1, cur);
                        candidate_wake_time = cur->wake_time_;
                  } else if (cur->wake_time_ == candidate_wake_time) {
                        candidate_list.push_back(cur);
                  }
            }
      }

	/* Handle the special case that there are no delays that
	   match. This may happen, for example, if the set of
	   conditional delays is incomplete, leaving some cases
	   uncovered. In that case, just pass the data without delay */
      if (candidate_list.empty()) {
	    if (scalar_) {
		  scalar_request_(bit.value(0), 0, 0);
		  return;
	    }
	    cur_vec4_ = bit;
	    schedule_generic(this, 0, false);
	    return;
      }

	/* Now given that we have a list of candidate delays, find for
	   each if the 12 numbers the minimum from all the
	   candidates. This minimum set becomes the chosen delay to
	   use. */
      vvp_time64_t out_at[12];
      vvp_time64_t full_delay[12];
      vvp_time64_t now = schedule_simtime();

      typedef list<vvp_fun_modpath_src*>::const_iterator iter_t;

      iter_t cur = candidate_list.begin();
      const vvp_fun_modpath_src*src = *cur;

      for (unsigned idx = 0 ;  idx < 12 ;  idx += 1) {
	    full_delay[idx] = src->delay_[idx];
	    out_at[idx] = src->wake_time_ + src->delay_[idx];
	    if (out_at[idx] <= now)
		  out_at[idx] = 0;
	    else
		  out_at[idx] -= now;
      }

      for (++ cur ; cur != candidate_list.end() ; ++ cur ) {
	    src = *cur;
	    for (unsigned idx = 0 ;  idx < 12 ;  idx += 1) {
		  if (src->delay_[idx] < full_delay[idx])
			full_delay[idx] = src->delay_[idx];
		  vvp_time64_t tmp = src->wake_time_ + src->delay_[idx];
		  if (tmp <= now)
			tmp = 0;
		  else
			tmp -= now;
		  if (tmp < out_at[idx])
			out_at[idx] = tmp;
	    }
      }

	/* Given the scheduled output time, create an output event. */
      vvp_time64_t use_delay = delay_from_edge(cur_vec4_.value(0),
					       bit.value(0),
					       out_at);

      if (scalar_) {
	    vvp_time64_t limit = delay_from_edge(cur_vec4_.value(0),
					        bit.value(0), full_delay);
	    scalar_request_(bit.value(0), use_delay, limit);
	    return;
      }

	/* FIXME: This bases the edge delay on only the least
	   bit. This is WRONG! I need to find all the possible delays,
	   and schedule an event for each partial change. Hard! */
      for (unsigned idx = 1 ;  idx < bit.size() ;  idx += 1) {
	    vvp_time64_t tmp = delay_from_edge(cur_vec4_.value(idx),
					       bit.value(idx),
					       out_at);
	      /* If the current and new bit values match then no delay
	       * is needed for this bit. */
	    if (cur_vec4_.value(idx) == bit.value(idx)) continue;
	    if (tmp != use_delay) {
		  fprintf(stderr, "sorry: multi-bit module path delays are "
		                  "currently not fully supported.\n");
		  fprintf(stderr, "     : using the LSB delay for all bits.\n");
		  continue;
            }
      }

      cur_vec4_ = bit;
      schedule_generic(this, use_delay, false);
}

void vvp_fun_modpath::run_run()
{
      net_->send_vec4(cur_vec4_, 0);
}

vvp_fun_modpath_src::vvp_fun_modpath_src(vvp_time64_t const del[12], bool wait_for_edge)
: delay_real_(nullptr), waiting_for_edge_(wait_for_edge)
{
      for (unsigned idx = 0 ;  idx < 12 ;  idx += 1)
	    delay_[idx] = del[idx];

      next_ = 0;
      wake_time_ = 0;
      condition_flag_ = true;
}

vvp_fun_modpath_src::~vvp_fun_modpath_src()
{
      delete[] delay_real_;
}

void vvp_fun_modpath_src::get_delay12(vvp_time64_t val[12]) const
{
      for (unsigned idx = 0 ;  idx < 12 ;  idx += 1)
	    val[idx] = delay_[idx];
}

void vvp_fun_modpath_src::get_delay12(double val[12], const __vpiScope*scope) const
{
      for (unsigned idx = 0 ;  idx < 12 ;  idx += 1)
	    val[idx] = delay_real_ ? delay_real_[idx]
	                           : vpip_time_to_scaled_real(delay_[idx], scope);
}

void vvp_fun_modpath_src::put_delay12(const vvp_time64_t val[12])
{
      for (unsigned idx = 0 ;  idx < 12 ;  idx += 1)
	    delay_[idx] = val[idx];
      delete[] delay_real_;
      delay_real_ = nullptr;
}

void vvp_fun_modpath_src::put_delay12(const vvp_time64_t val[12],
                                      const double real[12],
                                      const __vpiScope*scope)
{
      put_delay12(val);

      bool exact = true;
      for (unsigned idx = 0 ;  exact && idx < 12 ;  idx += 1)
	    exact = vpip_time_to_scaled_real(val[idx], scope) == real[idx];
      if (exact) return;

      delay_real_ = new double[12];
      for (unsigned idx = 0 ;  idx < 12 ;  idx += 1)
	    delay_real_[idx] = real[idx];
}

void vvp_fun_modpath_src::recv_vec4(vvp_net_ptr_t port, const vvp_vector4_t&bit,
                                    vvp_context_t)
{
      if (port.port() == 0) {
	      // The modpath input...
	    if (test_vec4(bit)) {
		  wake_time_ = schedule_simtime();
		  waiting_for_edge_ = false;
	    }

      } else if (port.port() == 1) {
	      // The modpath condition input...
	    if (bit.value(0) != BIT4_0)
		  condition_flag_ = true;
	    else
		  condition_flag_ = false;
      }
}

bool vvp_fun_modpath_src::test_vec4(const vvp_vector4_t&)
{
      return true;
}

vvp_fun_modpath_edge::vvp_fun_modpath_edge(vvp_time64_t del[12],
					   bool pos, bool neg)
: vvp_fun_modpath_src(del, true)
{
      old_value_ = BIT4_X;
      posedge_ = pos;
      negedge_ = neg;
}

bool vvp_fun_modpath_edge::test_vec4(const vvp_vector4_t&bit)
{
      vvp_bit4_t tmp = old_value_;
      old_value_ = bit.value(0);

      int edge_flag = edge(tmp, old_value_);
      if (edge_flag > 0) return posedge_;
      if (edge_flag < 0) return negedge_;
      return false;
}


/*
 * All the below routines that begin with
 * modpath_src_* belong the internal function
 * of an vpiModPathIn object. This is used to
 * make some specific delays path operations
 *
 */
static int modpath_src_get(int code, vpiHandle ref)
{
      struct __vpiModPathSrc*obj =dynamic_cast<__vpiModPathSrc*>(ref);
      assert(obj);
      if (code == vpiModPathHasIfNone) return obj->ifnone;
      return 0;
}

static void modpath_src_get_value(vpiHandle ref, p_vpi_value)
{
      struct __vpiModPathSrc* modpathsrc = dynamic_cast<__vpiModPathSrc*>(ref);
      assert(modpathsrc);
      return;
}

static vpiHandle modpath_src_put_value(vpiHandle ref, s_vpi_value *, int )
{
      struct __vpiModPathSrc* modpathsrc = dynamic_cast<__vpiModPathSrc*>(ref);
      assert(modpathsrc);
      return 0;
}

static vpiHandle modpath_src_get_handle(int code, vpiHandle ref)
{
      struct __vpiModPathSrc*rfp = dynamic_cast<__vpiModPathSrc*>(ref);
      assert(rfp);

      switch (code) {

	case vpiScope:
	  return rfp->dest->scope;

	  case vpiModule:
	    return vpip_module(rfp->dest->scope);

	    // Handles to path term objects should really be obtained via
	    // the vpi_iterate and vpi_scan functions. Continue to allow
	    // them to be obtained here for backwards compatibility with
	    // older versions of Icarus Verilog.

	  case vpiModPathIn:
	    return &rfp->path_term_in;

	  case vpiModPathOut:
	    return &rfp->dest->path_term_out;
      }
      return 0;
}

static vpiHandle modpath_src_iterate(int code, vpiHandle ref)
{
      struct __vpiModPathSrc*rfp = dynamic_cast<__vpiModPathSrc*>(ref);
      assert(rfp);

	// Module paths with multiple sources or destinations are
	// currently represented by a separate modpath object for
	// each source/destination combination, so there is only
	// ever one input path term and one output path term.
      switch (code) {
	  case vpiModPathIn: {
	    vpiHandle*args = static_cast<vpiHandle*>(calloc(1, sizeof(vpiHandle*)));
	    args[0] = &rfp->path_term_in;
	    return vpip_make_iterator(1, args, true);
	  }
	  case vpiModPathOut: {
	    vpiHandle*args = static_cast<vpiHandle*>(calloc(1, sizeof(vpiHandle*)));
	    args[0] = &rfp->dest->path_term_out;
	    return vpip_make_iterator(1, args, true);
	  }
      }
      return 0;
}

static vpiHandle modpath_src_index ( vpiHandle ref, int)
{
      assert(ref->get_type_code() == vpiModPathIn);
      return 0;
}


/*
 * This routine will put specific dimension of delay[] values
 * into a vpiHandle. In this case, we will put
 * specific delays values in a vpiModPathIn object
 *
 */
static void modpath_src_put_delays (vpiHandle ref, p_vpi_delay delays)
{
      vvp_time64_t tmp[12];
      double real[12];
      const bool annotated = delays->time_type == _vpiAnnotatedRealTime;
      int idx;
      struct __vpiModPathSrc * src = dynamic_cast<__vpiModPathSrc*>(ref) ;
      assert(src) ;

      vvp_fun_modpath_src *fun = dynamic_cast<vvp_fun_modpath_src*>(src->net->fun);
      assert( fun );

      typedef unsigned char map_array_t[12];
	// Only the first six entries are used for the less than twelve maps.
      static const map_array_t map_1 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
      static const map_array_t map_2 = {0, 1, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0};
      static const map_array_t map_3 = {0, 1, 2, 0, 2, 1, 0, 0, 0, 0, 0, 0};
      static const map_array_t map_6 = {0, 1, 2, 3, 4, 5, 0, 0, 0, 0, 0, 0};
      static const map_array_t map12 = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};

      const map_array_t*use_map = 0;
      switch (delays->no_of_delays) {
	  case 1:
	    use_map = &map_1;
	    break;
	  case 2:
	    use_map = &map_2;
	    break;
	  case 3:
	    use_map = &map_3;
	    break;
	  case 6:
	    use_map = &map_6;
	    break;
	  case 12:
	    use_map = &map12;
	    break;
	  default:
	    assert(0);
	    break;
      }

      if (delays->time_type == vpiSimTime) {
	    for (idx = 0 ; idx < 12 ; idx += 1) {
		  tmp[idx] = vpip_timestruct_to_time(delays->da+use_map[0][idx]);
	    }
      } else {
	      // Start with the delays in effect, for the suppressed entries.
	    vvp_time64_t ticks[12];
	    double value[12];
	    fun->get_delay12(ticks);
	    fun->get_delay12(value, src->dest->scope);
	    for (idx = 0 ; idx < delays->no_of_delays ; idx += 1) {
		  if (annotated && delays->da[idx].type == vpiSuppressTime)
			continue;
		  value[idx] = delays->da[idx].real;
		    // You cannot create a modpath with a negative delay so set
		    // it to zero per 1364-2005 section 14.3.1.
		  ticks[idx] = vpip_scaled_real_to_time64(value[idx] < 0.0 ? 0.0 : value[idx],
		                                          src->dest->scope);
	    }
	    for (idx = 0 ; idx < 12 ; idx += 1) {
		  tmp[idx] = ticks[use_map[0][idx]];
		  real[idx] = value[use_map[0][idx]];
	    }
      }

      /* Now define the to-from-x delays if needed. */
      if (delays->no_of_delays <= 6) {
	      /* 0->x is the minimum of 0->z and 0->1. */
	    tmp[DELAY_EDGE_0x] = tmp[DELAY_EDGE_0z] < tmp[DELAY_EDGE_01] ?
	                           tmp[DELAY_EDGE_0z] : tmp[DELAY_EDGE_01];
	      /* x->1 is the maximum of z->1 and 0->1. */
	    tmp[DELAY_EDGE_x1] = tmp[DELAY_EDGE_z1] > tmp[DELAY_EDGE_01] ?
	                           tmp[DELAY_EDGE_z1] : tmp[DELAY_EDGE_01];
	      /* 1->x is the minimum of 1->z and 1->0. */
	    tmp[DELAY_EDGE_1x] = tmp[DELAY_EDGE_1z] < tmp[DELAY_EDGE_10] ?
	                           tmp[DELAY_EDGE_1z] : tmp[DELAY_EDGE_10];
	      /* x->0 is the maximum of z->0 and 1->0. */
	    tmp[DELAY_EDGE_x0] = tmp[DELAY_EDGE_z0] > tmp[DELAY_EDGE_10] ?
	                           tmp[DELAY_EDGE_z0] : tmp[DELAY_EDGE_10];
	      /* x->z is the maximum of 1->z and 0->z. */
	    tmp[DELAY_EDGE_xz] = tmp[DELAY_EDGE_1z] > tmp[DELAY_EDGE_0z] ?
	                           tmp[DELAY_EDGE_1z] : tmp[DELAY_EDGE_0z];
	      /* z->x is the minimum of z->1 and z->0. */
	    tmp[DELAY_EDGE_zx] = tmp[DELAY_EDGE_z1] < tmp[DELAY_EDGE_z0] ?
	                           tmp[DELAY_EDGE_z1] : tmp[DELAY_EDGE_z0];
	    if (annotated) {
		  real[DELAY_EDGE_0x] = fmin(real[DELAY_EDGE_0z], real[DELAY_EDGE_01]);
		  real[DELAY_EDGE_x1] = fmax(real[DELAY_EDGE_z1], real[DELAY_EDGE_01]);
		  real[DELAY_EDGE_1x] = fmin(real[DELAY_EDGE_1z], real[DELAY_EDGE_10]);
		  real[DELAY_EDGE_x0] = fmax(real[DELAY_EDGE_z0], real[DELAY_EDGE_10]);
		  real[DELAY_EDGE_xz] = fmax(real[DELAY_EDGE_1z], real[DELAY_EDGE_0z]);
		  real[DELAY_EDGE_zx] = fmin(real[DELAY_EDGE_z1], real[DELAY_EDGE_z0]);
	    }
      }

      if (annotated) fun->put_delay12(tmp, real, src->dest->scope);
      else fun->put_delay12(tmp);
}

/*
 * This routine will retrieve the delay[12] values
 * of a vpiHandle. In this case, he will get an
 * specific delays values from a vpiModPathIn
 * object
 *
 */

static void modpath_src_get_delays ( vpiHandle ref, p_vpi_delay delays )
{
      struct __vpiModPathSrc*src = dynamic_cast<__vpiModPathSrc*>(ref) ;
      assert(src);

      vvp_fun_modpath_src *fun = dynamic_cast<vvp_fun_modpath_src*>(src->net->fun);
      assert(fun);

      int idx;
      vvp_time64_t tmp[12];
      fun->get_delay12(tmp);

      switch (delays->no_of_delays) {
	  case 1:
	  case 2:
	  case 3:
	  case 6:
	  case 12:
	    break;

	  default:
	    assert(0);
	    break;
      }

      if (delays->time_type == vpiSimTime) {
	    for (idx = 0; idx < delays->no_of_delays; idx += 1) {
		  vpip_time_to_timestruct(delays->da+idx, tmp[idx]);
	    }
      } else if (delays->time_type == _vpiAnnotatedRealTime) {
	    double real[12];
	    fun->get_delay12(real, src->dest->scope);
	    for (idx = 0; idx < delays->no_of_delays; idx += 1) {
		  delays->da[idx].real = real[idx];
	    }
      } else {
	    for (idx = 0; idx < delays->no_of_delays; idx += 1) {
		  delays->da[idx].real = vpip_time_to_scaled_real(tmp[idx], src->dest->scope);
	    }
      }
}

static int pathterm_get(int code, vpiHandle ref)
{
      struct __vpiModPathTerm*obj = dynamic_cast<__vpiModPathTerm*>(ref);
      assert(obj);

      switch (code) {
	  case vpiEdge:
	    return obj->edge;
	  default:
	    return 0;
      }
}

static vpiHandle pathterm_get_handle(int code, vpiHandle ref)
{
      struct __vpiModPathTerm*obj = dynamic_cast<__vpiModPathTerm*>(ref);
      assert(obj);

      switch (code) {
	  case vpiExpr:
	    return obj->expr;
	  default:
	    return 0;
      }
}

/*
* The __vpiModPathSrc class is what the VPI client sees as a
* vpiModPath object. The __vpiModPath structure contains items that
* are common to a bunch of modpaths, including the destination term.
*/
inline __vpiModPathSrc::__vpiModPathSrc()
{ }

int __vpiModPathSrc::get_type_code(void) const
{ return vpiModPath; }

int __vpiModPathSrc::vpi_get(int code)
{ return modpath_src_get(code, this); }

char* __vpiModPathSrc::vpi_get_str(int code)
{
      if (code == _vpiModPathCondition && !sdf_condition.empty())
            return simple_set_rbuf_str(sdf_condition.c_str());
      return 0;
}

void __vpiModPathSrc::vpi_get_value(p_vpi_value val)
{ modpath_src_get_value(this, val); }

vpiHandle __vpiModPathSrc::vpi_put_value(p_vpi_value val, int flags)
{ return modpath_src_put_value(this, val, flags); }

vpiHandle __vpiModPathSrc::vpi_handle(int code)
{ return modpath_src_get_handle(code, this); }

vpiHandle __vpiModPathSrc::vpi_iterate(int code)
{ return modpath_src_iterate(code, this); }

vpiHandle __vpiModPathSrc:: vpi_index(int idx)
{ return modpath_src_index(this, idx); }

void __vpiModPathSrc::vpi_get_delays(p_vpi_delay del)
{ modpath_src_get_delays(this, del); }

void __vpiModPathSrc::vpi_put_delays(p_vpi_delay del)
{ modpath_src_put_delays(this, del); }

static int modpath_src_free_object( vpiHandle ref )
{
      delete ref;
      return 1 ;
}

__vpiHandle::free_object_fun_t __vpiModPathSrc::free_object_fun(void)
{ return &modpath_src_free_object; }


inline __vpiModPathTerm::__vpiModPathTerm()
{ }

int __vpiModPathTerm::get_type_code(void) const
{ return vpiPathTerm; }

int __vpiModPathTerm::vpi_get(int code)
{ return pathterm_get(code, this); }

vpiHandle __vpiModPathTerm::vpi_handle(int code)
{ return pathterm_get_handle(code, this); }

static void initialize_path_term(struct __vpiModPathTerm&obj)
{
      obj.expr = 0;
      obj.edge = vpiNoEdge;
}

/*
 * This function will construct a vpiModPath Object.
 * give a respective "net", and will point to his
 * respective functor
 */

#ifdef CHECK_WITH_VALGRIND
static struct __vpiModPath**mp_list = 0;
static unsigned mp_count = 0;
#endif

struct __vpiModPath* vpip_make_modpath(vvp_net_t *net)
{
      struct __vpiModPath*obj = new __vpiModPath;
      obj->scope = vpip_peek_current_scope ( );

      initialize_path_term(obj->path_term_out);
      obj->input_net = net ;

#ifdef CHECK_WITH_VALGRIND
      mp_count += 1;
      mp_list = static_cast<struct __vpiModPath **>
                (realloc(mp_list,
                 mp_count*sizeof(struct __vpiModPath **)));
      mp_list[mp_count-1] = obj;
#endif
      return obj;
}

#ifdef CHECK_WITH_VALGRIND
void modpath_delete()
{
      for (unsigned idx = 0; idx < mp_count; idx += 1) {
	    delete mp_list[idx]->delay_device;
	    delete mp_list[idx];
      }
      free(mp_list);
      mp_list = 0;
      mp_count = 0;
}
#endif

/*
 * This function will construct a vpiModPathIn
 * ( struct __vpiModPathSrc ) Object. will give
 * a delays[12] values, and point to the specified functor
 *
 */

struct __vpiModPathSrc* vpip_make_modpath_src(struct __vpiModPath*path,
                                              vvp_net_t *net)
{
      struct __vpiModPathSrc *obj = new __vpiModPathSrc;

      obj->dest = path;
      obj->type = 0;
      obj->net = net;
      initialize_path_term(obj->path_term_in);

      return obj;
}

// Each receiving connection has independent requested, pending and delivered
// values. A canceled callback must not publish a later request's value.
struct intermodpath_scalar_state {
      vvp_scalar_t delivered;
      list<intermodpath_scalar_event*> pending;
      explicit intermodpath_scalar_state(vvp_scalar_t initial = vvp_scalar_t(BIT4_X, 6, 6))
      : delivered(initial) { }
};

struct intermodpath_event_registry;
struct intermodpath_scalar_event : public vvp_gen_event_s {
      intermodpath_scalar_event(vvp_fun_intermodpath*, vvp_scalar_t, vvp_time64_t);
      ~intermodpath_scalar_event() override;
      void run_run() override;
      void detach();

      vvp_fun_intermodpath*owner;
      vvp_scalar_t target;
      const vvp_time64_t due;
      intermodpath_scalar_event*next_bit = nullptr;
      list<intermodpath_scalar_event*>::iterator pending;
      list<intermodpath_scalar_event*>::iterator lifetime;
      intermodpath_event_registry&registry;
};

// The scheduler deletes dispatched payloads, but $finish may leave future
// callbacks queued. Track payload lifetime separately from semantic membership
// so both canceled and surviving undispatched payloads can be released.
struct intermodpath_event_registry {
      list<intermodpath_scalar_event*> outstanding;
      intermodpath_event_registry();
      ~intermodpath_event_registry() { cleanup(); }
      void cleanup()
      {
            while (!outstanding.empty()) delete outstanding.front();
      }
      static PLI_INT32 postsim(p_cb_data);
};

static intermodpath_event_registry&intermodpath_registry()
{
      static intermodpath_event_registry registry;
      return registry;
}

intermodpath_event_registry::intermodpath_event_registry()
{
      s_cb_data cb = {};
      cb.reason = cbEndOfSimulation;
      cb.cb_rtn = postsim;
      cb.user_data = reinterpret_cast<PLI_BYTE8*>(this);
      vpiHandle handle = vpi_register_cb(&cb);
      assert(handle);
}

PLI_INT32 intermodpath_event_registry::postsim(p_cb_data cb)
{
      // Final blocks have run and the scheduler will not dispatch again.
      const_cast<intermodpath_event_registry*>(
            reinterpret_cast<const intermodpath_event_registry*>(cb->user_data))->cleanup();
      return 0;
}

intermodpath_scalar_event::intermodpath_scalar_event(vvp_fun_intermodpath*o,
                                                   vvp_scalar_t v,
                                                   vvp_time64_t when)
: owner(o), target(v), due(when), registry(intermodpath_registry())
{
      owner->scalar_->pending.push_back(this);
      pending = --owner->scalar_->pending.end();
      registry.outstanding.push_back(this);
      lifetime = --registry.outstanding.end();
}

void intermodpath_scalar_event::detach()
{
      if (!owner) return;
      owner->scalar_->pending.erase(pending);
      owner = 0;
}

intermodpath_scalar_event::~intermodpath_scalar_event()
{
      detach();
      registry.outstanding.erase(lifetime);
}

void intermodpath_scalar_event::run_run()
{
      // Publish one word after applying the surviving bits of this input update.
      auto*last = this;
      for (auto*bit = next_bit; bit; bit = bit->next_bit) {
            if (bit->owner) last = bit;
      }
      for (auto*bit = this; bit;) {
            auto*next = bit->next_bit;
            if (auto*o = bit->owner) {
                  assert(schedule_simtime() == bit->due);
                  bit->detach();
                  o->scalar_->delivered = bit->target;
                  o->deliver_scalar(bit->target, bit == last);
            }
            if (bit != this) delete bit;
            bit = next;
      }
      // The scheduler deletes the head. Undispatched bits remain in the registry.
}

// Local to one received word. Independent input updates retain their event order.
struct intermodpath_word_events {
      map<vvp_time64_t, intermodpath_scalar_event*> by_due;

      bool join(intermodpath_scalar_event*event)
      {
            auto&head = by_due[event->due];
            if (!head) {
                  head = event;
                  return false;
            }
            event->next_bit = head->next_bit;
            head->next_bit = event;
            return true;
      }
};

bool vvp_fun_intermodpath::receive_scalar(vvp_scalar_t drive,
                                         const vvp_fun_intermodpath&timing,
                                         intermodpath_word_events*word)
{
      const vvp_bit4_t prev = cur_vec4_.value(0);
      if (drive.value() != prev) {
            const vvp_time64_t delay = delay_from_edge(prev, drive.value(), timing.delay_);
            const vvp_time64_t due = schedule_simtime() + delay;
            cur_vec4_.set_bit(0, drive.value());

            // Reject pulses shorter than the trailing delay, preserving equality.
            while (!scalar_->pending.empty()) {
                  intermodpath_scalar_event*p = scalar_->pending.back();
                  if (due >= p->due && due - p->due >= delay) break;
                  p->detach();
            }
            const vvp_scalar_t projected = scalar_->pending.empty()
                  ? scalar_->delivered : scalar_->pending.back()->target;
            if (drive.value() != projected.value()) {
                  auto*event = new intermodpath_scalar_event(this, drive, due);
                  if (!word || !word->join(event))
                        schedule_generic(event, delay, false, true, true);
                  return false;
            }
      }

      // A strength-only change cannot advance a pending logic edge.
      if (!scalar_->pending.empty()) {
            scalar_->pending.back()->target = drive;
      } else if (!scalar_->delivered.eeq(drive)) {
            scalar_->delivered = drive;
            deliver_scalar(drive, !word);
            return true;
      }
      return false;
}

vvp_fun_intermodpath::vvp_fun_intermodpath(vvp_net_t*net, unsigned width)
: net_(net), cur_vec4_(width, BIT4_X), scalar_(0), width_known_(false)
{
      schedule_init_propagate(net_, cur_vec4_);
}

// Inserting a bit delay into a live connection leaves its current drive intact.
vvp_fun_intermodpath::vvp_fun_intermodpath(vvp_net_t*net, vvp_scalar_t initial)
: net_(net), cur_vec4_(1, initial.value()), scalar_(new intermodpath_scalar_state(initial)),
  width_known_(true)
{
}

// Mirror an unannotated bit without scheduling a separate word update.
void vvp_fun_intermodpath::follow_undelayed(vvp_scalar_t drive)
{
      assert(scalar_ && scalar_->pending.empty());
      cur_vec4_.set_bit(0, drive.value());
      scalar_->delivered = drive;
}

void vvp_fun_intermodpath::deliver_scalar(vvp_scalar_t drive, bool publish)
{
      assert(publish);
      net_->send_vec4(vvp_vector4_t(1, drive.value()), 0);
}

vvp_fun_intermodpath::~vvp_fun_intermodpath()
{
      if (scalar_) {
            while (!scalar_->pending.empty()) scalar_->pending.back()->detach();
            delete scalar_;
      }
}

void vvp_fun_intermodpath::get_delay12(vvp_time64_t val[12]) const
{
      for (unsigned idx = 0 ;  idx < 12 ;  idx += 1)
	    val[idx] = delay_[idx];
}

void vvp_fun_intermodpath::get_delay12(double val[12]) const
{
      for (unsigned idx = 0 ;  idx < 12 ;  idx += 1)
	    val[idx] = delay_real_[idx];
}

void vvp_fun_intermodpath::put_delay12(const vvp_time64_t val[12],
                                      const double real[12])
{
      for (unsigned idx = 0 ;  idx < 12 ;  idx += 1) {
	    delay_[idx] = val[idx];
	    delay_real_[idx] = real[idx];
      }
}

/*
 * FIXME: this implementation currently only uses the maximum delay
 * from all the bit changes in the vectors. If there are multiple
 * changes with different delays, then the results would be
 * wrong. What should happen is that if there are multiple changes,
 * multiple vectors approaching the result should be scheduled.
 */
void vvp_fun_intermodpath::recv_vec4(vvp_net_ptr_t port, const vvp_vector4_t&bit,
                              vvp_context_t)
{
	/* Only the first port is used. */
      if (port.port() > 0)
	    return;

      // The constructor width may be a placeholder for an indexed port.
      // Select the scalar algorithm once from the actual connection payload,
      // before scheduling any events; wider connections keep the legacy path.
      if (!width_known_) {
            width_known_ = true;
            if (bit.size() == 1) scalar_ = new intermodpath_scalar_state;
      }
      if (scalar_) {
            assert(bit.size() == 1);
            receive_scalar(vvp_scalar_t(bit.value(0), 6, 6), *this);
            return;
      }

      if (cur_vec4_.eeq(bit))
	    return;

	/* Given the scheduled output time, create an output event. */
      vvp_time64_t use_delay = delay_from_edge(cur_vec4_.value(0),
					       bit.value(0),
					       delay_);

	/* FIXME: This bases the edge delay on only the least
	   bit. This is WRONG! I need to find all the possible delays,
	   and schedule an event for each partial change. Hard! */
      for (unsigned idx = 1 ;  idx < bit.size() ;  idx += 1) {
	    vvp_time64_t tmp = delay_from_edge(cur_vec4_.value(idx),
					       bit.value(idx),
					       delay_);
	      /* If the current and new bit values match then no delay
	       * is needed for this bit. */
	    if (cur_vec4_.value(idx) == bit.value(idx)) continue;
	    assert(tmp == use_delay);
      }

      cur_vec4_ = bit;
      schedule_generic(this, use_delay, false);
}

void vvp_fun_intermodpath::run_run()
{
      net_->send_vec4(cur_vec4_, 0);
}

/*
 * All the below routines that begin with
 * intermodpath_* belong the internal function
 * of an vpiInterModPath object. This is used to
 * make some specific delays path operations
 *
 */
static int intermodpath_get(int, vpiHandle ref)
{
      struct __vpiInterModPath*obj =dynamic_cast<__vpiInterModPath*>(ref);
      assert(obj);
      return 0;
}

static void intermodpath_get_value(vpiHandle ref, p_vpi_value)
{
      struct __vpiInterModPath* intermodpath = dynamic_cast<__vpiInterModPath*>(ref);
      assert(intermodpath);
      return;
}

static vpiHandle intermodpath_put_value(vpiHandle ref, s_vpi_value *, int )
{
      struct __vpiInterModPath* intermodpath = dynamic_cast<__vpiInterModPath*>(ref);
      assert(intermodpath);
      return 0;
}

static vpiHandle intermodpath_get_handle(int code, vpiHandle ref)
{
      struct __vpiInterModPath*rfp = dynamic_cast<__vpiInterModPath*>(ref);
      assert(rfp);

      switch (code) {

	case vpiScope:
	  return rfp->scope;

	  case vpiModule:
	    return vpip_module(rfp->scope);
      }
      return 0;
}

static vpiHandle intermodpath_iterate(int code, vpiHandle ref)
{
      struct __vpiInterModPath*rfp = dynamic_cast<__vpiInterModPath*>(ref);
      assert(rfp);

	// For now intermodpaths only support exactly two ports
      switch (code) {
	  case vpiPort: {
	    vpiHandle*args = static_cast<vpiHandle*>(calloc(2, sizeof(vpiHandle*)));
	    args[0] = rfp->port1;
	    args[1] = rfp->port2;
	    return vpip_make_iterator(2, args, true);
	  }
      }
      return 0;
}

/* Match the receiving scope's rounding and global scaling without casting
 * an out-of-range real to an unsigned integer. Negative annotation values
 * remain available for later updates, but their effective event delay is zero.
 */
static bool intermodpath_real_to_ticks(double value, const __vpiScope*scope,
                                      vvp_time64_t&ticks)
{
      if (!isfinite(value)) return false;
      if (value <= 0.0) {
	    ticks = 0;
	    return true;
      }

      int shift = scope->time_units - scope->time_precision;
      assert(shift >= 0);
      double scale = pow(10.0L, shift);
      double rounded = value * scale;
      rounded += 0.5;
      if (!isfinite(rounded) || rounded >= 18446744073709551616.0)
	    return false;
      vvp_time64_t delay = static_cast<vvp_time64_t>(rounded);

      shift = scope->time_precision - vpip_get_time_precision();
      assert(shift >= 0);
      for (int idx = 0; idx < shift; idx += 1) {
	    if (delay > (~vvp_time64_t(0)) / 10) return false;
	    delay *= 10;
      }
      ticks = delay;
      return true;
}

/* Prepare both forms before changing any receiving bit. */
static bool intermodpath_unpack_delays(const __vpiScope*scope, p_vpi_delay delays,
                                       vvp_time64_t tmp[12], double real[12])
{
      int idx;

      typedef unsigned char map_array_t[12];
	// Only the first six entries are used for the less than twelve maps.
      static const map_array_t map_1 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
      static const map_array_t map_2 = {0, 1, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0};
      static const map_array_t map_3 = {0, 1, 2, 0, 2, 1, 0, 0, 0, 0, 0, 0};
      static const map_array_t map_6 = {0, 1, 2, 3, 4, 5, 0, 0, 0, 0, 0, 0};
      static const map_array_t map12 = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};

      const map_array_t*use_map = 0;
      switch (delays->no_of_delays) {
	  case 1:
	    use_map = &map_1;
	    break;
	  case 2:
	    use_map = &map_2;
	    break;
	  case 3:
	    use_map = &map_3;
	    break;
	  case 6:
	    use_map = &map_6;
	    break;
	  case 12:
	    use_map = &map12;
	    break;
	  default:
	    assert(0);
	    break;
      }

      if (delays->time_type == vpiSimTime) {
	    for (idx = 0 ; idx < 12 ; idx += 1) {
		  tmp[idx] = vpip_timestruct_to_time(delays->da+use_map[0][idx]);
		  real[idx] = vpip_time_to_scaled_real(tmp[idx], scope);
	    }
      } else {
	    vvp_time64_t supplied[12];
	      // Validate every supplied value before changing either array.
	    for (idx = 0 ; idx < delays->no_of_delays ; idx += 1) {
		  if (!intermodpath_real_to_ticks(delays->da[idx].real, scope,
		                                 supplied[idx])) {
			vpi_printf("VPI WARNING: INTERCONNECT delay is not finite or "
			           "is outside the simulation time range; delays unchanged.\n");
			return false;
		  }
	    }
	    for (idx = 0 ; idx < 12 ; idx += 1) {
		  tmp[idx] = supplied[use_map[0][idx]];
		  real[idx] = delays->da[use_map[0][idx]].real;
	    }
      }

      /* Now define the to-from-x delays if needed. */
      if (delays->no_of_delays <= 6) {
	      /* 0->x is the minimum of 0->z and 0->1. */
	    tmp[DELAY_EDGE_0x] = tmp[DELAY_EDGE_0z] < tmp[DELAY_EDGE_01] ?
	                           tmp[DELAY_EDGE_0z] : tmp[DELAY_EDGE_01];
	      /* x->1 is the maximum of z->1 and 0->1. */
	    tmp[DELAY_EDGE_x1] = tmp[DELAY_EDGE_z1] > tmp[DELAY_EDGE_01] ?
	                           tmp[DELAY_EDGE_z1] : tmp[DELAY_EDGE_01];
	      /* 1->x is the minimum of 1->z and 1->0. */
	    tmp[DELAY_EDGE_1x] = tmp[DELAY_EDGE_1z] < tmp[DELAY_EDGE_10] ?
	                           tmp[DELAY_EDGE_1z] : tmp[DELAY_EDGE_10];
	      /* x->0 is the maximum of z->0 and 1->0. */
	    tmp[DELAY_EDGE_x0] = tmp[DELAY_EDGE_z0] > tmp[DELAY_EDGE_10] ?
	                           tmp[DELAY_EDGE_z0] : tmp[DELAY_EDGE_10];
	      /* x->z is the maximum of 1->z and 0->z. */
	    tmp[DELAY_EDGE_xz] = tmp[DELAY_EDGE_1z] > tmp[DELAY_EDGE_0z] ?
	                           tmp[DELAY_EDGE_1z] : tmp[DELAY_EDGE_0z];
	      /* z->x is the minimum of z->1 and z->0. */
	    tmp[DELAY_EDGE_zx] = tmp[DELAY_EDGE_z1] < tmp[DELAY_EDGE_z0] ?
	                           tmp[DELAY_EDGE_z1] : tmp[DELAY_EDGE_z0];
	    real[DELAY_EDGE_0x] = fmin(real[DELAY_EDGE_0z], real[DELAY_EDGE_01]);
	    real[DELAY_EDGE_x1] = fmax(real[DELAY_EDGE_z1], real[DELAY_EDGE_01]);
	    real[DELAY_EDGE_1x] = fmin(real[DELAY_EDGE_1z], real[DELAY_EDGE_10]);
	    real[DELAY_EDGE_x0] = fmax(real[DELAY_EDGE_z0], real[DELAY_EDGE_10]);
	    real[DELAY_EDGE_xz] = fmax(real[DELAY_EDGE_1z], real[DELAY_EDGE_0z]);
	    real[DELAY_EDGE_zx] = fmin(real[DELAY_EDGE_z1], real[DELAY_EDGE_z0]);
      }

      return true;
}

/*
* The __vpiInterModPath class is what the VPI client sees as a
* vpiInterModPath object.
*/
inline __vpiInterModPath::__vpiInterModPath()
{ }

int __vpiInterModPath::get_type_code(void) const
{ return vpiInterModPath; }

int __vpiInterModPath::vpi_get(int code)
{ return intermodpath_get(code, this); }

void __vpiInterModPath::vpi_get_value(p_vpi_value val)
{ intermodpath_get_value(this, val); }

vpiHandle __vpiInterModPath::vpi_put_value(p_vpi_value val, int flags)
{ return intermodpath_put_value(this, val, flags); }

vpiHandle __vpiInterModPath::vpi_handle(int code)
{ return intermodpath_get_handle(code, this); }

vpiHandle __vpiInterModPath::vpi_iterate(int code)
{ return intermodpath_iterate(code, this); }

// A direct vector connection is one physical edge. Keep a single outgoing
// word for this receiver and use the existing scalar queue for each annotated
// bit. A change on another bit must not overtake or cancel its pending edge.
class intermodpath_bus;
#ifdef CHECK_WITH_VALGRIND
static vector<vvp_net_t*> direct_intermodpath_buses;
#endif

class intermodpath_lane final : public vvp_fun_intermodpath {
    public:
      intermodpath_lane(vvp_net_t*net, intermodpath_bus&bus, unsigned index,
                        vvp_scalar_t initial)
      : vvp_fun_intermodpath(net, initial), bus_(bus), index_(index) { }
      using vvp_fun_intermodpath::receive_scalar;
      using vvp_fun_intermodpath::follow_undelayed;

      void put_delay12(const vvp_time64_t ticks[12], const double real[12]) override
      {
            vvp_fun_intermodpath::put_delay12(ticks, real);
            for (unsigned idx = 0; idx < 12; ++idx) {
                  if (ticks[idx]) { timed_ = true; break; }
            }
      }
      bool timed() const { return timed_; }

    private:
      void deliver_scalar(vvp_scalar_t drive, bool publish) override;
      // Once timed, retain the queue across subsequent zero-delay writes.
      bool timed_ = false;
      intermodpath_bus&bus_;
      unsigned index_;
};

class intermodpath_bus final : public vvp_net_fun_t {
    public:
      intermodpath_bus(vvp_net_t*net, const vvp_signal_value&drive)
      : net_(net), output_(drive.value_size()),
        strength_(dynamic_cast<const vvp_wire_vec8*>(&drive) != nullptr)
      {
            for (unsigned idx = 0; idx < output_.size(); ++idx)
                  output_.set_bit(idx, drive.scalar_value(idx));
      }

      // Looking up either view must leave an unannotated word intact.
      // Give a bit a queue only on its first write and retain it across writes.
      void write(const __vpiInterModPath&view, const vvp_time64_t ticks[12],
                 const double real[12])
      {
            if (!view.port2_has_index) group_word_edges_ = true;
            const unsigned first = view.port2_has_index ? view.port2_bit_index : 0;
            const unsigned end = view.port2_has_index ? first + 1 : output_.size();
            for (unsigned bit = first; bit < end; ++bit)
                  written_lane(bit).put_delay12(ticks, real);
      }

      template <typename T>
      bool read(const __vpiInterModPath&view, unsigned count, T (&values)[12]) const
      {
            if (view.port2_has_index) {
                  auto it = lanes_.find(view.port2_bit_index);
                  if (it != lanes_.end())
                        it->second->get_delay12(values);
                  return true;
            }

            // An unwritten bit has zero delay. When all bits have been
            // written, use one as the reference for the requested slots.
            auto it = lanes_.begin();
            if (lanes_.size() == output_.size()) {
                  it->second->get_delay12(values);
                  ++it;
            }
            for (; it != lanes_.end(); ++it) {
                  T other[12];
                  it->second->get_delay12(other);
                  if (!equal(values, values + count, other)) return false;
            }
            return true;
      }

      void deliver(unsigned index, vvp_scalar_t drive, bool send)
      {
            output_.set_bit(index, drive);
            if (send) publish();
      }

      void recv_vec4(vvp_net_ptr_t, const vvp_vector4_t&value, vvp_context_t) override
      { update(vvp_vector8_t(value, 6, 6), 0, false); }

      void recv_vec8(vvp_net_ptr_t, const vvp_vector8_t&value) override
      { update(value, 0, true); }

      void recv_vec4_pv(vvp_net_ptr_t, const vvp_vector4_t&value, unsigned base,
                        unsigned, vvp_context_t) override
      { update(vvp_vector8_t(value, 6, 6), base, false); }

      void recv_vec8_pv(vvp_net_ptr_t, const vvp_vector8_t&value, unsigned base,
                        unsigned) override
      { update(value, base, true); }

    private:
      intermodpath_lane& written_lane(unsigned index)
      {
            auto&lane = lanes_[index];
            if (!lane)
                  lane.reset(new intermodpath_lane(net_, *this, index, output_.value(index)));
            return *lane;
      }

      void update(const vvp_vector8_t&value, unsigned base, bool strength)
      {
            assert(base <= output_.size() && value.size() <= output_.size() - base);
            strength_ = strength_ || strength;
            bool changed = false;
            intermodpath_word_events events;
            auto itm = lanes_.lower_bound(base);
            for (unsigned off = 0; off < value.size(); ++off) {
                  const unsigned idx = base + off;
                  const vvp_scalar_t drive = value.value(off);
                  if (itm != lanes_.end() && itm->first == idx) {
                        auto*fun = itm->second.get();
                        ++itm;
                        if (fun->timed()) {
                              if (fun->receive_scalar(drive, *fun, group_word_edges_ ? &events : nullptr) && group_word_edges_)
                                    changed = true;
                              continue;
                        }
                        fun->follow_undelayed(drive);
                  }
                  if (!output_.value(idx).eeq(drive)) {
                        output_.set_bit(idx, drive);
                        changed = true;
                  }
            }
            if (changed) publish();
      }

      void publish()
      {
            if (strength_) net_->send_vec8(output_);
            else net_->send_vec4(reduce4(output_), 0);
      }

      vvp_net_t*net_;
      vvp_vector8_t output_;
      map<unsigned, unique_ptr<intermodpath_lane>> lanes_;
      // Group transitions from one source word after a whole-port write.
      bool group_word_edges_ = false;
      bool strength_;
};

void intermodpath_lane::deliver_scalar(vvp_scalar_t drive, bool publish)
{
      bus_.deliver(index_, drive, publish);
}

void __vpiInterModPath::vpi_put_delays(p_vpi_delay delays)
{
      vvp_time64_t ticks[12];
      double real[12];
      if (!intermodpath_unpack_delays(scope, delays, ticks, real)) return;

      if (auto*bus = dynamic_cast<intermodpath_bus*>(net->fun))
            bus->write(*this, ticks, real);
      else
            static_cast<vvp_fun_intermodpath*>(net->fun)->put_delay12(ticks, real);
}

template <typename T>
static bool intermodpath_read(const __vpiInterModPath&view, unsigned count, T (&values)[12])
{
      if (auto*bus = dynamic_cast<const intermodpath_bus*>(view.net->fun)) {
            if (!bus->read(view, count, values)) {
                  vpi_printf("VPI WARNING: INTERCONNECT port bits have different delays "
                             "in the requested time format; read the individual bit paths.\n");
                  return false;
            }
      } else {
            static_cast<const vvp_fun_intermodpath*>(view.net->fun)->get_delay12(values);
      }
      return true;
}

void __vpiInterModPath::vpi_get_delays(p_vpi_delay delays)
{
      const int count = delays->no_of_delays;
      assert(count == 1 || count == 2 || count == 3 || count == 6 || count == 12);
      if (delays->time_type == vpiSimTime) {
            vvp_time64_t ticks[12] = {};
            if (!intermodpath_read(*this, count, ticks)) return;
            for (int i = 0; i < count; ++i) vpip_time_to_timestruct(delays->da + i, ticks[i]);
      } else {
            double real[12] = {};
            if (!intermodpath_read(*this, count, real)) return;
            for (int i = 0; i < count; ++i) delays->da[i].real = real[i];
      }
}

static bool intermodpath_receiver_path(vvp_net_t*driver, unsigned base,
                                      vpiPortInfo*source, vpiPortInfo*receiver,
                                      bool indexed, unsigned from, unsigned to, vpiHandle&result)
{
      vvp_net_t*dst = receiver->get_port();
      for (vvp_net_ptr_t*link = &driver->out_; link->ptr(); link = &link->ptr()->port[link->port()]) {
            vvp_net_t*node = link->ptr();
            auto*bus = dynamic_cast<intermodpath_bus*>(node->fun);
            if (node != dst && !(bus && node->out_.ptr() == dst)) continue;
            if (indexed && (from < base || from - base != to ||
                from >= static_cast<unsigned>(source->get_width()) ||
                to >= static_cast<unsigned>(receiver->get_width()))) {
                  fprintf(stderr, "VPI error: INTERCONNECT bits at offsets %u and %u "
                                  "are not connected on this vector.\n", from, to);
                  return true;
            }
            if (!bus) {
                  // Seed from the current drive. Do not replay a transition
                  // or use a forced receiver value when inserting the delay.
                  const auto*drive = dynamic_cast<vvp_signal_value*>(driver->fil);
                  if (!drive) {
                        const auto*wire = dynamic_cast<vvp_wire_base*>(dst->fil);
                        if (wire) {
                              drive = wire;
                              for (unsigned idx = 0; idx < wire->value_size(); ++idx)
                                    if (wire->is_forced(idx)) { drive = nullptr; break; }
                        }
                  }
                  if (!drive || drive->value_size() != static_cast<unsigned>(receiver->get_width())) {
                        fprintf(stderr, "VPI error: Cannot recover the current drive of "
                                        "the vector INTERCONNECT receiver.\n");
                        return true;
                  }
                  node = new vvp_net_t;
                  node->fun = new intermodpath_bus(node, *drive);
                  node->out_ = *link;
                  node->port[0] = dst->port[link->port()];
                  dst->port[link->port()] = vvp_net_ptr_t();
                  *link = vvp_net_ptr_t(node, 0);
#ifdef CHECK_WITH_VALGRIND
                  pool_local_net(node);
                  direct_intermodpath_buses.push_back(node);
#endif
            }
            result = vpip_make_intermodpath(node, source, receiver, indexed, from, indexed, to);
            return true;
      }
      return false;
}

bool vpip_direct_intermodpath(vpiPortInfo*source, vpiPortInfo*receiver,
                              bool indexed, unsigned from, unsigned to, vpiHandle&result)
{
      vvp_net_t*src = source->get_port();
      if (source->get_width() == receiver->get_width() &&
          intermodpath_receiver_path(src, 0, source, receiver, indexed, from, to, result))
            return true;

      if (!indexed) return false;

      // Insert on the receiver side of a static slice. Its output is a
      // complete receiver word and may also drive other receivers.
      for (vvp_net_ptr_t edge = src->out_; edge.ptr(); edge = edge.ptr()->port[edge.port()]) {
            const auto*part = dynamic_cast<const vvp_fun_part_sa*>(edge.ptr()->fun);
            if (part && part->get_wid() == static_cast<unsigned>(receiver->get_width()) &&
                intermodpath_receiver_path(edge.ptr(), part->get_base(), source, receiver,
                                          indexed, from, to, result))
                  return true;
      }
      return false;
}

/*
 * These handles belong to the simulation, not to an individual VPI query.
 * They use the default no-op handle release so that multiple iterators can
 * safely refer to the same path. The net pool owns the delay functors.
 */
/* Index by source port so lookup does not scan unrelated connections. */
static multimap<vpiPortInfo*, __vpiInterModPath*> intermodpaths;

__vpiInterModPath* vpip_find_intermodpath(
      vpiPortInfo* port1, const vpiPortInfo* port2,
      bool port1_has_index, int port1_bit_index,
      bool port2_has_index, int port2_bit_index)
{
      auto range = intermodpaths.equal_range(port1);
      for (auto it = range.first; it != range.second; ++it) {
	    __vpiInterModPath*obj = it->second;
	    if (obj->port2 == port2 &&
		obj->port1_has_index == port1_has_index &&
		(!port1_has_index || obj->port1_bit_index == port1_bit_index) &&
		obj->port2_has_index == port2_has_index &&
		(!port2_has_index || obj->port2_bit_index == port2_bit_index))
		  return obj;
      }
      return 0;
}

vpiHandle vpip_make_intermodpath_iterator()
{
      if (intermodpaths.empty())
	    return 0;

      vpiHandle*args = static_cast<vpiHandle*>
	    (calloc(intermodpaths.size(), sizeof(vpiHandle)));
      unsigned idx = 0;
      for (const auto&entry : intermodpaths)
	    args[idx++] = entry.second;

	/* The iterator owns the array, but not the path handles. */
      return vpip_make_iterator(intermodpaths.size(), args, true);
}

/* Construct a handle for an intermodule delay functor. */

struct __vpiInterModPath* vpip_make_intermodpath(
      vvp_net_t *net, vpiPortInfo* port1, vpiPortInfo* port2,
      bool port1_has_index, int port1_bit_index,
      bool port2_has_index, int port2_bit_index)
{
      struct __vpiInterModPath*obj = new __vpiInterModPath;
        // The delay is inserted before port2. Use that load's module for
        // scaled-real units and precision, not the last compiled scope.
      obj->scope = dynamic_cast<__vpiScope*>(port2->vpi_handle(vpiScope));
      assert(obj->scope);

      obj->net = net;
      obj->port1 = port1;
      obj->port2 = port2;
      obj->port1_has_index = port1_has_index;
      obj->port1_bit_index = port1_bit_index;
      obj->port2_has_index = port2_has_index;
      obj->port2_bit_index = port2_bit_index;

      intermodpaths.insert(make_pair(port1, obj));
      return obj;
}

#ifdef CHECK_WITH_VALGRIND
void intermodpath_delete()
{
      for (const auto&entry : intermodpaths)
	    delete entry.second;
      intermodpaths.clear();
      for (vvp_net_t*node : direct_intermodpath_buses) {
            delete node->fun;
            node->fun = nullptr;
      }
      direct_intermodpath_buses.clear();
}
#endif

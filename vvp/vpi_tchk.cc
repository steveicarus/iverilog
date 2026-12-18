/*
 * Copyright (c) 2023-2026 Stephen Williams (steve@icarus.com)
 * Copyright (c) 2023 Leo Moser (leo.moser@pm.me)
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

# include "tchk.h"
# include "vpi_priv.h"

/* The supported case-equality qualifier has a small, standard expression
 * graph. It is descriptive metadata: timing evaluation still uses the
 * existing condition signal and wanted value in the timing-check functor. */
class __vpiTchkCondition : public __vpiHandle {
    public:
      __vpiTchkCondition(vpiHandle signal, unsigned wanted)
      : wanted_(wanted)
      {
            operands_[0] = signal;
            operands_[1] = vpip_make_binary_const(1, wanted ? "1" : "0");
      }

      ~__vpiTchkCondition() override
      {
            delete operands_[1];
      }

      __vpiTchkCondition(const __vpiTchkCondition&) = delete;
      __vpiTchkCondition& operator=(const __vpiTchkCondition&) = delete;

      int get_type_code(void) const override { return vpiOperation; }

      int vpi_get(int code) override
      {
            switch (code) {
                case vpiOpType: return vpiCaseEqOp;
                case vpiSize: return 1;
                case vpiSigned: return 0;
                default: return vpiUndefined;
            }
      }

      char* vpi_get_str(int code) override
      {
            if (code == vpiOpType)
                  return const_cast<char*>("vpiCaseEqOp");
            if (code != vpiDecompile) return nullptr;
            const char* name = ::vpi_get_str(vpiName, operands_[0]);
            if (!name) return nullptr;
            // Escaping also handles local identifiers containing punctuation.
            decompile_ = "\\";
            decompile_ += name;
            decompile_ += wanted_ ? " === 1'b1" : " === 1'b0";
            return const_cast<char*>(decompile_.c_str());
      }

      vpiHandle vpi_iterate(int code) override
      {
            return code == vpiOperand
                  ? vpip_make_iterator(2, operands_, false) : nullptr;
      }

      void vpi_get_value(p_vpi_value value) override
      {
            s_vpi_value input;
            input.format = vpiScalarVal;
            operands_[0]->vpi_get_value(&input);
            bool equal = input.value.scalar == (wanted_ ? vpi1 : vpi0);
            vvp_vector4_t result(1, equal ? BIT4_1 : BIT4_0);
            vpip_vec4_get_value(result, 1, false, value);
      }

    private:
      vpiHandle operands_[2];
      unsigned wanted_;
      std::string decompile_;
};

__vpiTchkRefTerm::__vpiTchkRefTerm(int edge_val, vpiHandle expr,
                                 vpiHandle condition, unsigned condition_mode)
: edge_(edge_val), expr_(expr), condition_(condition), owns_condition_(false)
{
      if (condition && condition_mode != 2) {
            condition_ = new __vpiTchkCondition(condition, condition_mode);
            owns_condition_ = true;
      }
}

__vpiTchkRefTerm::~__vpiTchkRefTerm()
{
      if (owns_condition_) delete condition_;
}

__vpiTchkWidth::__vpiTchkWidth(__vpiScope* scope, unsigned file_idx,
                               unsigned lineno, vvp_fun_tchk_width* fun, unsigned condition_form)
: reference_(nullptr), notifier_(nullptr), condition_(nullptr),
  condition_form_(condition_form), scope_(scope),
  file_idx_(file_idx),
  lineno_(lineno), fun_(fun), reference_term_(nullptr)
{
}

__vpiTchkWidth::~__vpiTchkWidth()
{
      delete reference_term_;
}

int __vpiTchkWidth::vpi_get(int code)
{
      switch (code) {
          case vpiTchkType: return vpiWidth;
          case vpiLineNo: return lineno_;
          default: return vpiUndefined;
      }
}

vpiHandle __vpiTchkWidth::vpi_handle(int code)
{
      switch (code) {
          case vpiScope: return scope_;
          case vpiModule: return scope_;
          case vpiTchkNotifier: return notifier_;
          case vpiTchkRefTerm:
            if (!reference_term_ && reference_)
                  reference_term_ = new __vpiTchkRefTerm(
                        fun_->start_edge_ == 1 ? vpiPosedge : vpiNegedge,
                        reference_, condition_form_ == 3 ? nullptr : condition_, condition_form_);
            return reference_term_;
          case vpiTchkDataTerm: return nullptr;
          default: return nullptr;
      }
}

void __vpiTchkWidth::vpi_get_delays(p_vpi_delay delays)
{
      if (!delays || delays->no_of_delays != 1 || !delays->da) return;
      delays->da[0].type = delays->time_type;
      if (delays->time_type == vpiScaledRealTime) {
            delays->da[0].real = vpip_time_to_scaled_real(fun_->limit_, scope_);
      } else if (delays->time_type == vpiSimTime) {
            delays->da[0].high = fun_->limit_ >> 32;
            delays->da[0].low = fun_->limit_ & 0xffffffff;
      }
}

void __vpiTchkWidth::vpi_put_delays(p_vpi_delay delays)
{
      if (!delays || delays->no_of_delays != 1 || !delays->da ||
          delays->mtm_flag || delays->append_flag || delays->pulsere_flag) return;
      vvp_time64_t value;
      if (delays->time_type == vpiScaledRealTime) {
            if (!vpip_tchk_delay_to_ticks(delays->da[0].real, scope_, value)) {
                  vpi_printf("VPI ERROR: invalid WIDTH limit\n");
                  return;
            }
      } else if (delays->time_type == vpiSimTime) {
            value = ((vvp_time64_t) delays->da[0].high << 32) | delays->da[0].low;
      } else return;
      fun_->limit_ = value;
}

__vpiTchkPeriod::__vpiTchkPeriod(__vpiScope* scope, unsigned file_idx,
                               unsigned lineno, vvp_fun_tchk_period* fun, unsigned condition_form)
: reference_(nullptr), notifier_(nullptr), condition_(nullptr),
  condition_form_(condition_form), scope_(scope),
  file_idx_(file_idx),
  lineno_(lineno), fun_(fun), reference_term_(nullptr)
{
}

__vpiTchkPeriod::~__vpiTchkPeriod()
{
      delete reference_term_;
}

int __vpiTchkPeriod::vpi_get(int code)
{
      switch (code) {
          case vpiTchkType: return vpiPeriod;
          case vpiLineNo: return lineno_;
          default: return vpiUndefined;
      }
}

vpiHandle __vpiTchkPeriod::vpi_handle(int code)
{
      switch (code) {
          case vpiScope: return scope_;
          case vpiModule: return scope_;
          case vpiTchkNotifier: return notifier_;
          case vpiTchkRefTerm:
            if (!reference_term_ && reference_)
                  reference_term_ = new __vpiTchkRefTerm(
                        fun_->reference_edge_ == 1 ? vpiPosedge : vpiNegedge,
                        reference_, condition_form_ == 3 ? nullptr : condition_, condition_form_);
            return reference_term_;
          case vpiTchkDataTerm: return nullptr;
          default: return nullptr;
      }
}

void __vpiTchkPeriod::vpi_get_delays(p_vpi_delay delays)
{
      if (!delays || delays->no_of_delays != 1 || !delays->da) return;
      delays->da[0].type = delays->time_type;
      if (delays->time_type == vpiScaledRealTime) {
            delays->da[0].real = vpip_time_to_scaled_real(fun_->limit_, scope_);
      } else if (delays->time_type == vpiSimTime) {
            delays->da[0].high = fun_->limit_ >> 32;
            delays->da[0].low = fun_->limit_ & 0xffffffff;
      }
}

void __vpiTchkPeriod::vpi_put_delays(p_vpi_delay delays)
{
      if (!delays || delays->no_of_delays != 1 || !delays->da ||
          delays->mtm_flag || delays->append_flag || delays->pulsere_flag) return;
      vvp_time64_t value;
      if (delays->time_type == vpiScaledRealTime) {
            if (!vpip_tchk_delay_to_ticks(delays->da[0].real, scope_, value)) {
                  vpi_printf("VPI ERROR: invalid PERIOD limit\n");
                  return;
            }
      } else if (delays->time_type == vpiSimTime) {
            value = ((vvp_time64_t) delays->da[0].high << 32) | delays->da[0].low;
      } else return;
      fun_->limit_ = value;
}

__vpiTchkTwoEvent::__vpiTchkTwoEvent(__vpiScope* scope, unsigned file_idx,
                                     unsigned lineno,
                                     vvp_fun_tchk_two_event* fun)
: reference_(nullptr), data_(nullptr), notifier_(nullptr),
  reference_condition_(nullptr), data_condition_(nullptr),
  reference_condition_mode_(2), data_condition_mode_(2), scope_(scope),
  file_idx_(file_idx), lineno_(lineno), fun_(fun),
  reference_term_(nullptr), data_term_(nullptr)
{
}

__vpiTchkTwoEvent::~__vpiTchkTwoEvent()
{
      delete reference_term_;
      delete data_term_;
}

int __vpiTchkTwoEvent::vpi_get(int code)
{
      switch (code) {
          case vpiTchkType: return fun_->kind_;
          case vpiLineNo: return lineno_;
          default: return vpiUndefined;
      }
}

static int tchk_vpi_edge(int selected_edge)
{
      if (selected_edge == 1) return vpiPosedge;
      if (selected_edge == -1) return vpiNegedge;
      return vpiNoEdge;
}

vpiHandle __vpiTchkTwoEvent::vpi_handle(int code)
{
      switch (code) {
          case vpiScope: return scope_;
          case vpiModule: return scope_;
          case vpiTchkNotifier: return notifier_;
          case vpiTchkRefTerm:
            if (!reference_term_ && reference_)
                  reference_term_ = new __vpiTchkRefTerm(
                        tchk_vpi_edge(fun_->reference_edge_), reference_,
                        reference_condition_, reference_condition_mode_);
            return reference_term_;
          case vpiTchkDataTerm:
            if (!data_term_ && data_)
                  data_term_ = new __vpiTchkRefTerm(
                        tchk_vpi_edge(fun_->data_edge_), data_,
                        data_condition_, data_condition_mode_);
            return data_term_;
          default: return nullptr;
      }
}

void __vpiTchkTwoEvent::vpi_get_delays(p_vpi_delay delays)
{
      if (!delays || delays->no_of_delays != 1 || !delays->da) return;
      delays->da[0].type = delays->time_type;
      if (delays->time_type == vpiScaledRealTime) {
            delays->da[0].real = vpip_time_to_scaled_real(fun_->limit_, scope_);
      } else if (delays->time_type == vpiSimTime) {
            delays->da[0].high = fun_->limit_ >> 32;
            delays->da[0].low = fun_->limit_ & 0xffffffff;
      }
}

void __vpiTchkTwoEvent::vpi_put_delays(p_vpi_delay delays)
{
      if (!delays || delays->no_of_delays != 1 || !delays->da ||
          delays->mtm_flag || delays->append_flag || delays->pulsere_flag) return;
      vvp_time64_t value;
      if (delays->time_type == vpiScaledRealTime) {
            if (!vpip_tchk_delay_to_ticks(delays->da[0].real, scope_, value)) {
                  vpi_printf("VPI ERROR: invalid %s limit\n",
                             fun_->kind_ == vpiSetup ? "SETUP" :
                             fun_->kind_ == vpiHold ? "HOLD" :
                             fun_->kind_ == vpiRecovery ? "RECOVERY" : "REMOVAL");
                  return;
            }
      } else if (delays->time_type == vpiSimTime) {
            value = ((vvp_time64_t) delays->da[0].high << 32) | delays->da[0].low;
      } else return;
      fun_->limit_ = value;
}

int __vpiTchkRefTerm::vpi_get(int code)
{
      return code == vpiEdge ? edge_ : vpiUndefined;
}

vpiHandle __vpiTchkRefTerm::vpi_handle(int code)
{
      switch (code) {
          case vpiExpr: return expr_;
          case vpiCondition: return condition_;
          default: return nullptr;
      }
}


__vpiTchkRecRem::__vpiTchkRecRem(__vpiScope* scope, unsigned file_idx,
                                       unsigned lineno,
                                       vvp_fun_tchk_recrem* fun)
: reference_(nullptr), data_(nullptr), notifier_(nullptr),
  reference_condition_(nullptr), data_condition_(nullptr),
  reference_condition_mode_(1), data_condition_mode_(1), scope_(scope),
  file_idx_(file_idx), lineno_(lineno), fun_(fun),
  reference_term_(nullptr), data_term_(nullptr)
{
}

__vpiTchkRecRem::~__vpiTchkRecRem()
{
      delete reference_term_;
      delete data_term_;
}

int __vpiTchkRecRem::vpi_get(int code)
{
      switch (code) {
          case vpiTchkType: return vpiRecrem;
          case vpiLineNo: return lineno_;
          default: return vpiUndefined;
      }
}

vpiHandle __vpiTchkRecRem::vpi_handle(int code)
{
      switch (code) {
          case vpiScope: return scope_;
          case vpiModule: return scope_;
          case vpiTchkNotifier: return notifier_;
          case vpiTchkRefTerm:
            if (!reference_term_ && reference_)
                  reference_term_ = new __vpiTchkRefTerm(
                        tchk_vpi_edge(fun_->reference_edge_), reference_,
                        reference_condition_, reference_condition_mode_);
            return reference_term_;
          case vpiTchkDataTerm:
            if (!data_term_ && data_)
                  data_term_ = new __vpiTchkRefTerm(
                        tchk_vpi_edge(fun_->data_edge_), data_,
                        data_condition_, data_condition_mode_);
            return data_term_;
          default: return nullptr;
      }
}

// The real format carries the sign. Unsigned simulation time preserves
// every positive tick and reads a negative component as zero.
static void get_tchk_pair(p_vpi_delay delays, __vpiScope*scope, tchk_limit first, tchk_limit second)
{
      if (!delays || delays->no_of_delays != 2 || !delays->da) return;
      const tchk_limit pair[] = {first, second};
      for (unsigned i = 0; i < 2; ++i) {
            auto&slot = delays->da[i];
            slot.type = delays->time_type;
            if (slot.type == vpiScaledRealTime) {
                  slot.real = vpip_time_to_scaled_real(pair[i].ticks, scope);
                  if (pair[i].negative) slot.real = -slot.real;
            } else if (slot.type == vpiSimTime) {
                  const auto ticks = pair[i].negative ? 0 : pair[i].ticks;
                  slot.high = ticks >> 32;
                  slot.low = ticks & 0xffffffff;
            }
      }
}

// Decode into temporaries. A bad second component must not change the first.
// The caller knows which slots can be negative on this particular object.
static bool decode_tchk_pair(p_vpi_delay delays, __vpiScope*scope, int kind,
                             bool allow_first, bool allow_second, tchk_limit pair[2])
{
      const bool sh = kind == vpiSetupHold;
      for (unsigned i = 0; i < 2; ++i) {
            const auto&slot = delays->da[i];
            if (delays->time_type == vpiSimTime) {
                  pair[i] = {((vvp_time64_t)slot.high << 32) | slot.low, false};
                  continue;
            }
            if (delays->time_type != vpiScaledRealTime) return false;
            const bool negative = slot.real < 0;
            if ((negative && !(i ? allow_second : allow_first)) ||
                !vpip_tchk_delay_to_ticks(negative ? -slot.real : slot.real, scope, pair[i].ticks)) {
                  vpi_printf("VPI ERROR: invalid %s %s limit\n", sh ? "SETUPHOLD" : "RECREM",
                             sh ? (i ? "hold" : "setup") : (i ? "removal" : "recovery"));
                  return false;
            }
            pair[i].negative = negative && pair[i].ticks;
      }

      // A signed component must survive the scaled-real VPI read format.
      for (unsigned i = 0; i < 2; ++i) {
            if (!pair[i].negative) continue;
            vvp_time64_t recovered;
            if (!vpip_tchk_delay_to_ticks(vpip_time_to_scaled_real(pair[i].ticks, scope),
                                          scope, recovered) || recovered != pair[i].ticks) {
                  vpi_printf("VPI ERROR: negative %s cannot be read back exactly\n",
                             sh ? (i ? "HOLD" : "SETUP") : (i ? "REMOVAL" : "RECOVERY"));
                  return false;
            }
      }
      return true;
}

void __vpiTchkRecRem::vpi_get_delays(p_vpi_delay delays)
{
      get_tchk_pair(delays, scope_, {fun_->recovery_limit_, fun_->negative_recovery},
                     {fun_->removal_limit_, fun_->negative_removal});
}

void __vpiTchkRecRem::vpi_put_delays(p_vpi_delay delays)
{
      if (!delays || delays->no_of_delays != 2 || !delays->da ||
          delays->mtm_flag || delays->append_flag || delays->pulsere_flag) return;
      if (fun_->static_signed()) {
            vpi_printf("VPI ERROR: cannot reannotate a statically signed RECREM in %s\n",
                       scope_->vpi_get_str(vpiFullName));
            return;
      }
      tchk_limit pair[2];
      const bool startup = fun_->startup_group_ != nullptr;
      if (!decode_tchk_pair(delays, scope_, vpiRecrem, startup && fun_->data_edge_ == 1,
                            startup, pair)) return;
      // Rounded zero still requires permission to write a negative limit.
      const bool signed_request = delays->time_type == vpiScaledRealTime &&
            (delays->da[0].real < 0 || delays->da[1].real < 0);
      if (const char*error = fun_->configure(pair[0], pair[1], signed_request))
            vpi_printf("VPI ERROR: %s in %s\n", error, scope_->vpi_get_str(vpiFullName));
}


__vpiTchkSetupHold::__vpiTchkSetupHold(__vpiScope* scope, unsigned file_idx,
                                       unsigned lineno,
                                       vvp_fun_tchk_setuphold* fun)
: reference_(nullptr), data_(nullptr), notifier_(nullptr),
  reference_condition_(nullptr), data_condition_(nullptr),
  reference_condition_mode_(1), data_condition_mode_(1), scope_(scope),
  file_idx_(file_idx), lineno_(lineno), fun_(fun),
  reference_term_(nullptr), data_term_(nullptr)
{
}

__vpiTchkSetupHold::~__vpiTchkSetupHold()
{
      delete reference_term_;
      delete data_term_;
}

int __vpiTchkSetupHold::vpi_get(int code)
{
      switch (code) {
          case vpiTchkType: return vpiSetupHold;
          case vpiLineNo: return lineno_;
          default: return vpiUndefined;
      }
}

vpiHandle __vpiTchkSetupHold::vpi_handle(int code)
{
      switch (code) {
          case vpiScope: return scope_;
          case vpiModule: return scope_;
          case vpiTchkNotifier: return notifier_;
          case vpiTchkRefTerm:
            if (!reference_term_ && reference_)
                  reference_term_ = new __vpiTchkRefTerm(
                        tchk_vpi_edge(fun_->reference_edge_), reference_,
                        reference_condition_, reference_condition_mode_);
            return reference_term_;
          case vpiTchkDataTerm:
            if (!data_term_ && data_)
                  data_term_ = new __vpiTchkRefTerm(
                        tchk_vpi_edge(fun_->data_edge_), data_bit_ ? data_bit_ : data_,
                        data_condition_, data_condition_mode_);
            return data_term_;
          default: return nullptr;
      }
}

void __vpiTchkSetupHold::vpi_get_delays(p_vpi_delay delays)
{
      get_tchk_pair(delays, scope_, {fun_->setup_limit_, fun_->negative_setup},
                     {fun_->hold_limit_, fun_->negative_hold});
}

void __vpiTchkSetupHold::vpi_put_delays(p_vpi_delay delays)
{
      if (!delays || delays->no_of_delays != 2 || !delays->da ||
          delays->mtm_flag || delays->append_flag || delays->pulsere_flag) return;
      // Replacing this static negative limit can require a different clock
      // delay for every sibling declaration and named terminal.
      if (fun_->static_negative_setup()) {
            vpi_printf("VPI ERROR: cannot reannotate a static negative SETUP in %s\n",
                       scope_->vpi_get_str(vpiFullName));
            return;
      }
      tchk_limit pair[2];
      // A negative request can round to zero. Check permission before
      // losing its sign so a refused write cannot replace HOLD alone.
      const bool signed_setup = delays->time_type == vpiScaledRealTime &&
            delays->da[0].real < 0;
      const bool allow_setup = signed_setup &&
            (fun_->negative_setup || fun_->reference_annotation_open());
      if (!decode_tchk_pair(delays, scope_, vpiSetupHold, allow_setup, true, pair)) return;
      if (const char*error = fun_->configure(pair[0], pair[1]))
            vpi_printf("VPI ERROR: %s\n", error);
}

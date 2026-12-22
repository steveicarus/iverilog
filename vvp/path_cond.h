#ifndef IVL_path_cond_H
#define IVL_path_cond_H
/*
 * Copyright (c) 2026 Stephen Williams (steve@icarus.com)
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

# include  "vvp_net.h"
# include  "schedule.h"
# include  <vector>

/*
 * The condition of a module path is a small network of gates that nothing
 * but the path looks at, and a path looks at it only when its output
 * changes. Instead of running these gates for each change of their inputs,
 * keep just the values of the inputs, and work the condition out when a
 * path asks for it.
 *
 * Usually no input has changed since the last time that all active events
 * had run. Then the gates have settled, and the result depends only on the
 * inputs. Otherwise some gates may still have an event in the queue. As an
 * event for a gate goes to the end of the active queue, the position of each
 * event is known, and so is which of them have run by now. The result is
 * always what the gates would have delivered at this moment.
 */

struct path_cond_def_s {
      enum gate_type_t { AND, NAND, OR, NOR, XOR, XNOR, BUF, NOT };
      enum { MAX_INPUTS = 32, MAX_GATES = 32, MAX_TABLE = 6 };

	// An operand of a gate is an input, another gate or a constant.
      struct operand_t {
	    enum { INPUT, GATE, CONST } kind;
	    unsigned char val;
      };
      struct gate_t {
	    gate_type_t type;
	    unsigned nopers;
	    operand_t oper[4];
	      // This gate has inputs with a constant value. These arrive
	      // with an event at time 0.
	    bool has_const;
      };

      explicit path_cond_def_s(const char*text);

      bool settled(uint64_t inputs) const
      {
	    if (table.empty()) return settled_gates(inputs);
	    return table[inputs];
      }
      bool settled_gates(uint64_t inputs) const;

      unsigned ninputs;
	// The gates in the order of evaluation. The last one is the result.
      std::vector<gate_t> gates;
	// The result for each value of the inputs, 2 bits each.
      std::vector<unsigned char> table;
};

class vvp_path_cond;

/*
 * The values of the inputs. The conditions of a cell often look at the same
 * inputs, and then share this.
 */
class vvp_path_cond_inputs : public vvp_net_fun_t {

    public:
      explicit vvp_path_cond_inputs(unsigned ninputs);

      void recv_vec4(vvp_net_ptr_t port, const vvp_vector4_t&bit,
                     vvp_context_t) override;
      void recv_vec4_pv(vvp_net_ptr_t port, const vvp_vector4_t&bit,
			unsigned base, unsigned vwid, vvp_context_t) override;

      void set_input(unsigned idx, vvp_bit4_t val);

    private:
      friend class vvp_path_cond;

	// A change of an input, or the arrival of the constants of a condition.
      struct change_t {
	    const vvp_path_cond*constants;
	    unsigned prev;
	    unsigned started, tail;
	    unsigned char input, old_val;
      };
      enum { NO_CHANGE = ~0U };

      void add_change_(const vvp_path_cond*constants, unsigned input, unsigned old_val);

      uint64_t values_;
	// The phase of the active events of the latest change.
      vvp_time64_t phase_;
      unsigned last_change_;

	// All changes of the current phase.
      static std::vector<change_t> changes_;
      static vvp_time64_t changes_phase_;
};

/* Inputs past the fourth need another net. */
class vvp_path_cond_more : public vvp_net_fun_t {

    public:
      vvp_path_cond_more(vvp_path_cond_inputs*inputs, unsigned base)
      : inputs_(inputs), base_(base) { }

      void recv_vec4(vvp_net_ptr_t port, const vvp_vector4_t&bit,
                     vvp_context_t) override;
      void recv_vec4_pv(vvp_net_ptr_t port, const vvp_vector4_t&bit,
			unsigned base, unsigned vwid, vvp_context_t) override;

    private:
      vvp_path_cond_inputs*inputs_;
      unsigned base_;
};

/*
 * The net of a condition has no inputs or outputs. It is only there to find
 * the condition by its label.
 */
class vvp_path_cond : public vvp_net_fun_t, private vvp_gen_event_s {

    public:
	// If an input goes to more than one gate, the last gate gets it
	// first. It is the other way round if the input was not known yet
	// when the gates were made. See vvp_net_t::link().
      vvp_path_cond(const path_cond_def_s*def, vvp_path_cond_inputs*inputs,
		    uint32_t late_inputs);
      ~vvp_path_cond() override;

	// A path is enabled unless its condition is 0.
      bool enabled() const
      {
	    if (inputs_->phase_ == active_position.phase || !constants_)
		  return replay_();
	    return def_->settled(inputs_->values_);
      }

    private:
      bool replay_() const;
      void run_run() override;

      vvp_path_cond_inputs*inputs_;
      const path_cond_def_s*def_;
      uint32_t late_inputs_;
      bool constants_;
};

#endif /* IVL_path_cond_H */

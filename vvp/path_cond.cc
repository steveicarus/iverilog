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

# include  "path_cond.h"
# include  "compile.h"
# include  <cassert>
# include  <cstdlib>
# include  <cstring>
# include  <map>
# include  <sstream>
# include  <string>
# include  "ivl_alloc.h"

using namespace std;

vector<vvp_path_cond_inputs::change_t> vvp_path_cond_inputs::changes_;
vvp_time64_t vvp_path_cond_inputs::changes_phase_ = 0;

static inline vvp_bit4_t input_value(uint64_t inputs, unsigned idx)
{
      return static_cast<vvp_bit4_t>((inputs >> (2*idx)) & 3);
}

static inline void set_input_value(uint64_t&inputs, unsigned idx, unsigned val)
{
      inputs &= ~(uint64_t(3) << (2*idx));
      inputs |= uint64_t(val) << (2*idx);
}

/*
 * The text lists the gates, separated by semicolons. Each gate is a type
 * followed by its operands: i<n> is an input, g<n> an earlier gate, and
 * 0, 1, x or z a constant.
 */
path_cond_def_s::path_cond_def_s(const char*text)
: ninputs(0)
{
      static const char*const names[] = {
	    "AND", "NAND", "OR", "NOR", "XOR", "XNOR", "BUF", "NOT" };

      istringstream list(text);
      string item;
      while (getline(list, item, ';')) {
	    istringstream words(item);
	    string word;
	    words >> word;
	    gate_t gate = {};
	    unsigned type = 0;
	    while (type < 8 && word != names[type]) type += 1;
	    assert(type < 8);
	    gate.type = static_cast<gate_type_t>(type);
	    while (words >> word) {
		  assert(gate.nopers < 4);
		  operand_t&oper = gate.oper[gate.nopers++];
		  switch (word[0]) {
		      case 'i':
			oper.kind = operand_t::INPUT;
			oper.val = atoi(word.c_str()+1);
			assert(oper.val < MAX_INPUTS);
			if (oper.val >= ninputs) ninputs = oper.val + 1;
			break;
		      case 'g':
			oper.kind = operand_t::GATE;
			oper.val = atoi(word.c_str()+1);
			assert(oper.val < gates.size());
			break;
		      default:
			oper.kind = operand_t::CONST;
			oper.val = word[0] == '0' ? BIT4_0 : word[0] == '1' ? BIT4_1
			      : word[0] == 'z' ? BIT4_Z : BIT4_X;
			gate.has_const = true;
			break;
		  }
	    }
	    assert(gate.nopers > 0);
	      // The unused inputs of these gates have a constant value too.
	    if (gate.type != BUF && gate.type != NOT && gate.nopers < 4)
		  gate.has_const = true;
	    gates.push_back(gate);
      }
      assert(!gates.empty() && gates.size() <= MAX_GATES);

      if (ninputs <= MAX_TABLE) {
	    vector<unsigned char> tmp(size_t(1) << (2*ninputs));
	    for (size_t idx = 0; idx < tmp.size(); idx += 1)
		  tmp[idx] = settled_gates(idx);
	    table.swap(tmp);
      }
}

/*
 * Evaluate a gate as its functor does. Without the constants, the inputs
 * that should have them are still z.
 */
static vvp_bit4_t eval_gate(const path_cond_def_s::gate_t&gate, uint64_t inputs,
			    const vvp_bit4_t*outputs, bool constants)
{
      typedef path_cond_def_s def_t;
      vvp_bit4_t res = BIT4_X;
      for (unsigned idx = 0; idx < gate.nopers; idx += 1) {
	    const def_t::operand_t&oper = gate.oper[idx];
	    vvp_bit4_t val;
	    switch (oper.kind) {
		case def_t::operand_t::INPUT:
		  val = input_value(inputs, oper.val);
		  break;
		case def_t::operand_t::GATE:
		  val = outputs[oper.val];
		  break;
		default:
		  val = constants ? static_cast<vvp_bit4_t>(oper.val) : BIT4_Z;
		  break;
	    }
	    if (idx == 0) {
		  res = val == BIT4_Z ? BIT4_X : val;
		  continue;
	    }
	    switch (gate.type) {
		case def_t::AND: case def_t::NAND:
		  res = res & val;
		  break;
		case def_t::OR: case def_t::NOR:
		  res = res | val;
		  break;
		case def_t::XOR: case def_t::XNOR:
		  res = res ^ val;
		  break;
		default:
		  break;
	    }
      }
      if (!constants && gate.has_const && gate.nopers < 4) {
	    switch (gate.type) {
		case def_t::AND: case def_t::NAND:
		  res = res & BIT4_Z;
		  break;
		case def_t::OR: case def_t::NOR:
		  res = res | BIT4_Z;
		  break;
		default:
		  res = BIT4_X;
		  break;
	    }
      }
      switch (gate.type) {
	  case def_t::NAND: case def_t::NOR: case def_t::XNOR: case def_t::NOT:
	    return ~res;
	  default:
	    return res;
      }
}

bool path_cond_def_s::settled_gates(uint64_t inputs) const
{
      vvp_bit4_t outputs[MAX_GATES];
      for (size_t idx = 0; idx < gates.size(); idx += 1)
	    outputs[idx] = eval_gate(gates[idx], inputs, outputs, true);
      return outputs[gates.size()-1] != BIT4_0;
}

vvp_path_cond_inputs::vvp_path_cond_inputs(unsigned ninputs)
: values_(0), phase_(0), last_change_(NO_CHANGE)
{
      for (unsigned idx = 0; idx < ninputs; idx += 1)
	    set_input_value(values_, idx, BIT4_Z);
}

void vvp_path_cond_inputs::add_change_(const vvp_path_cond*constants,
				       unsigned input, unsigned old_val)
{
      if (changes_phase_ != active_position.phase) {
	    changes_phase_ = active_position.phase;
	    changes_.clear();
      }
      if (phase_ != active_position.phase) {
	    phase_ = active_position.phase;
	    last_change_ = NO_CHANGE;
      }
      const change_t change = { constants, last_change_, active_position.started,
				active_tail(),
				static_cast<unsigned char>(input),
				static_cast<unsigned char>(old_val) };
      last_change_ = changes_.size();
      changes_.push_back(change);
}

void vvp_path_cond_inputs::set_input(unsigned idx, vvp_bit4_t val)
{
      const vvp_bit4_t old_val = input_value(values_, idx);
      if (val == old_val) return;

      add_change_(0, idx, old_val);
      set_input_value(values_, idx, val);
}

void vvp_path_cond_inputs::recv_vec4(vvp_net_ptr_t port, const vvp_vector4_t&bit,
				     vvp_context_t)
{
      set_input(port.port(), bit.value(0));
}

void vvp_path_cond_inputs::recv_vec4_pv(vvp_net_ptr_t port, const vvp_vector4_t&bit,
					unsigned base, unsigned vwid, vvp_context_t)
{
      assert(base == 0 && vwid == 1);
      set_input(port.port(), bit.value(0));
}

void vvp_path_cond_more::recv_vec4(vvp_net_ptr_t port, const vvp_vector4_t&bit,
				   vvp_context_t)
{
      inputs_->set_input(base_ + port.port(), bit.value(0));
}

void vvp_path_cond_more::recv_vec4_pv(vvp_net_ptr_t port, const vvp_vector4_t&bit,
				      unsigned base, unsigned vwid, vvp_context_t)
{
      assert(base == 0 && vwid == 1);
      inputs_->set_input(base_ + port.port(), bit.value(0));
}

vvp_path_cond::vvp_path_cond(const path_cond_def_s*def, vvp_path_cond_inputs*inputs,
			     uint32_t late_inputs)
: inputs_(inputs), def_(def), late_inputs_(late_inputs), constants_(true)
{
      for (const path_cond_def_s::gate_t&gate : def->gates)
	    if (gate.has_const) constants_ = false;
      if (!constants_)
	    schedule_generic(this, 0, false);
}

vvp_path_cond::~vvp_path_cond()
{
}

/*
 * The constant inputs of the gates arrive like any other constant.
 */
void vvp_path_cond::run_run()
{
      inputs_->add_change_(this, 0, 0);
      constants_ = true;
}

namespace {

/*
 * The gates of a condition, and those of their events that would be in the
 * active queue.
 */
class path_cond_replay {

    public:
      path_cond_replay(const path_cond_def_s&def, uint64_t inputs,
		       bool constants, uint32_t late_inputs);

	// Run the events that came before the event with this number.
      void run_before(unsigned started);
      void change_input(unsigned idx, vvp_bit4_t val, unsigned tail);
      void change_constants(unsigned tail);

      vvp_bit4_t result() const { return outputs_[def_.gates.size()-1]; }

    private:
      typedef path_cond_def_s::operand_t operand_t;

      void schedule_(unsigned gate, unsigned tail);
      void schedule_users_(int kind, unsigned idx, unsigned tail);

      const path_cond_def_s&def_;
      uint64_t inputs_;
      uint32_t late_inputs_;
      bool constants_;
      vvp_bit4_t outputs_[path_cond_def_s::MAX_GATES];

	// A gate has no more than one event in the queue. An event comes
	// right after the event of the scheduler with the number after.
      struct event_t { unsigned after, gate; };
      event_t queue_[path_cond_def_s::MAX_GATES];
      unsigned head_, count_;
      uint32_t queued_;
};

path_cond_replay::path_cond_replay(const path_cond_def_s&def, uint64_t inputs,
				   bool constants, uint32_t late_inputs)
: def_(def), inputs_(inputs), late_inputs_(late_inputs), constants_(constants),
  head_(0), count_(0), queued_(0)
{
	// All gates have settled so far. A gate whose inputs never changed
	// has not sent anything, but that makes no difference: the gates
	// treat z like x, and so does the path.
      for (size_t idx = 0; idx < def.gates.size(); idx += 1)
	    outputs_[idx] = eval_gate(def.gates[idx], inputs, outputs_, constants);
}

void path_cond_replay::schedule_(unsigned gate, unsigned tail)
{
      if (queued_ & (uint32_t(1) << gate)) return;
      queued_ |= uint32_t(1) << gate;
      event_t&event = queue_[(head_ + count_) % path_cond_def_s::MAX_GATES];
      event.after = tail;
      event.gate = gate;
      count_ += 1;
}

void path_cond_replay::schedule_users_(int kind, unsigned idx, unsigned tail)
{
      const size_t ngates = def_.gates.size();
      const bool last_first = kind == operand_t::INPUT &&
			      !(late_inputs_ & (uint32_t(1) << idx));
      for (size_t cur = 0; cur < ngates; cur += 1) {
	    const size_t gdx = last_first ? ngates-1-cur : cur;
	    const path_cond_def_s::gate_t&gate = def_.gates[gdx];
	    for (unsigned odx = 0; odx < gate.nopers; odx += 1) {
		  if (gate.oper[odx].kind == kind && gate.oper[odx].val == idx) {
			schedule_(gdx, tail);
			break;
		  }
	    }
      }
}

void path_cond_replay::run_before(unsigned started)
{
      while (count_ > 0 && queue_[head_].after < started) {
	    const event_t event = queue_[head_];
	    head_ = (head_ + 1) % path_cond_def_s::MAX_GATES;
	    count_ -= 1;
	    queued_ &= ~(uint32_t(1) << event.gate);

	    const vvp_bit4_t val = eval_gate(def_.gates[event.gate], inputs_,
					     outputs_, constants_);
	    if (val == outputs_[event.gate]) continue;
	    outputs_[event.gate] = val;
	    schedule_users_(operand_t::GATE, event.gate,
			    active_position.tail_at_start[event.after+1]);
      }
}

void path_cond_replay::change_input(unsigned idx, vvp_bit4_t val, unsigned tail)
{
      set_input_value(inputs_, idx, val);
      schedule_users_(operand_t::INPUT, idx, tail);
}

void path_cond_replay::change_constants(unsigned tail)
{
      constants_ = true;
      for (size_t idx = 0; idx < def_.gates.size(); idx += 1)
	    if (def_.gates[idx].has_const) schedule_(idx, tail);
}

}

bool vvp_path_cond::replay_() const
{
      typedef vvp_path_cond_inputs inputs_t;
      const vector<inputs_t::change_t>&changes = inputs_t::changes_;

	// Go back to the start of this phase.
      static vector<unsigned> order;
      static vector<unsigned char> values;
      order.clear();
      values.clear();
      uint64_t inputs = inputs_->values_;
      bool constants = constants_;
      if (inputs_->phase_ == active_position.phase) {
	    for (unsigned cur = inputs_->last_change_; cur != inputs_t::NO_CHANGE; cur = changes[cur].prev) {
		  const inputs_t::change_t&change = changes[cur];
		    // The constants of another condition do not matter here.
		  if (change.constants && change.constants != this) continue;
		  order.push_back(cur);
		  if (change.constants) {
			values.push_back(0);
			constants = false;
			continue;
		  }
		  const vvp_bit4_t val = input_value(inputs, change.input);
		  values.push_back(val);
		  set_input_value(inputs, change.input, change.old_val);
	    }
      }

      path_cond_replay replay (*def_, inputs, constants, late_inputs_);
      for (size_t idx = order.size(); idx > 0; idx -= 1) {
	    const inputs_t::change_t&change = changes[order[idx-1]];
	    replay.run_before(change.started);
	    if (change.constants)
		  replay.change_constants(change.tail);
	    else
		  replay.change_input(change.input,
				      static_cast<vvp_bit4_t>(values[idx-1]),
				      change.tail);
      }
      replay.run_before(active_position.started);
      return replay.result() != BIT4_0;
}

/*
 * Get the object that keeps the values of these inputs. It can be shared with
 * the conditions right before this one. If there was any other functor since,
 * then that may be between them in the fan-out of an input, and the gates of
 * the conditions would not get a change at the same position.
 */
static vvp_path_cond_inputs* get_inputs(unsigned argc, struct symb_s*argv)
{
      static map<string,vvp_path_cond_inputs*> shared;
      static unsigned long count_since = 0;

      if (count_since != count_functor_symbols)
	    shared.clear();
	// The label of this condition comes next.
      count_since = count_functor_symbols + 1;

      string key;
      for (unsigned idx = 0; idx < argc; idx += 1) {
	    key += argv[idx].text;
	    key += ',';
      }

      vvp_path_cond_inputs*&inputs = shared[key];
      if (inputs) {
	    for (unsigned idx = 0; idx < argc; idx += 1)
		  free(argv[idx].text);
	    return inputs;
      }

      inputs = new vvp_path_cond_inputs(argc);
      vvp_net_t*net = new vvp_net_t;
      net->fun = inputs;
      inputs_connect(net, argc < 4 ? argc : 4, argv);
      for (unsigned base = 4; base < argc; base += 4) {
	    net = new vvp_net_t;
	    net->fun = new vvp_path_cond_more(inputs, base);
	    inputs_connect(net, argc-base < 4 ? argc-base : 4, argv+base);
      }
      return inputs;
}

void compile_path_cond(char*label, char*text, unsigned argc, struct symb_s*argv)
{
      static map<string,const path_cond_def_s*> defs;
      const path_cond_def_s*&def = defs[text];
      if (!def) def = new path_cond_def_s(text);
      delete[] text;
      assert(argc == def->ninputs);

      uint32_t late_inputs = 0;
      for (unsigned idx = 0; idx < argc; idx += 1)
	    if (!vvp_net_lookup(argv[idx].text)) late_inputs |= uint32_t(1) << idx;

      vvp_net_t*net = new vvp_net_t;
      net->fun = new vvp_path_cond(def, get_inputs(argc, argv), late_inputs);
      free(argv);

      define_functor_symbol(label, net);
      free(label);
}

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

# include  "vvp_priv.h"
# include  <string.h>
# include  <stdlib.h>
# include  <assert.h>
# include  "ivl_alloc.h"

/*
 * Conditions of module paths.
 *
 * The compiler makes a small network of gates for the condition of a module
 * path. If nothing but path conditions uses these gates, draw the whole
 * condition as one .path_cond statement instead:
 *
 *    L_x .path_cond "XNOR i0 0;XNOR i1 1;AND g0 g1", <input>, <input>;
 *
 * The string lists the gates. The operand i<n> is an input, g<n> an earlier
 * gate, and 0, 1, x or z a constant.
 */

/* These limits must not be larger than those of vvp. */
#define MAX_INPUTS 32
#define MAX_GATES  32

struct path_cond {
      ivl_net_logic_t gates[MAX_GATES];
      unsigned ngates;
      ivl_nexus_t inputs[MAX_INPUTS];
      unsigned ninputs;
      char*text;
      struct path_cond*next;
};

  /* The conditions of the current scope. */
static struct path_cond*path_conds = 0;

static const char*gate_name(ivl_net_logic_t gate)
{
      switch (ivl_logic_type(gate)) {
	  case IVL_LO_AND:  return "AND";
	  case IVL_LO_NAND: return "NAND";
	  case IVL_LO_OR:   return "OR";
	  case IVL_LO_NOR:  return "NOR";
	  case IVL_LO_XOR:  return "XOR";
	  case IVL_LO_XNOR: return "XNOR";
	  case IVL_LO_BUF:  return "BUF";
	  case IVL_LO_NOT:  return "NOT";
	  default:          return 0;
      }
}

/*
 * Return the gate that drives this nexus, if it can be part of a condition:
 * it is the only driver, and nothing else than gates and local signals is
 * connected.
 */
static ivl_net_logic_t condition_gate(ivl_scope_t scope, ivl_nexus_t nex)
{
      ivl_net_logic_t gate = 0;
      unsigned idx;

      for (idx = 0 ;  idx < ivl_nexus_ptrs(nex) ;  idx += 1) {
	    ivl_nexus_ptr_t ptr = ivl_nexus_ptr(nex, idx);
	    ivl_signal_t sig = ivl_nexus_ptr_sig(ptr);
	    ivl_net_logic_t log = ivl_nexus_ptr_log(ptr);
	    if (sig) {
		  if (!ivl_signal_local(sig) || ivl_signal_npath(sig) ||
		      ivl_signal_port(sig) != IVL_SIP_NONE ||
		      ivl_signal_array_count(sig) != 1 ||
		      ivl_signal_type(sig) == IVL_SIT_REG ||
		      ivl_signal_scope(sig) != scope)
			return 0;
	    } else if (log) {
		  if (ivl_nexus_ptr_pin(ptr) != 0) continue;
		  if (gate) return 0;
		  if (ivl_nexus_ptr_drive0(ptr) != IVL_DR_STRONG ||
		      ivl_nexus_ptr_drive1(ptr) != IVL_DR_STRONG)
			return 0;
		  gate = log;
	    } else {
		  return 0;
	    }
      }

      if (gate == 0 || gate_name(gate) == 0) return 0;
      if (ivl_logic_scope(gate) != scope) return 0;
      if (ivl_logic_width(gate) != 1) return 0;
      if (ivl_logic_pins(gate) < 2 || ivl_logic_pins(gate) > 5) return 0;
      if ((ivl_logic_type(gate) == IVL_LO_BUF ||
	   ivl_logic_type(gate) == IVL_LO_NOT) && ivl_logic_pins(gate) != 2) return 0;
      if (ivl_logic_delay(gate, 0)) return 0;
      if (ivl_logic_timing_source(gate)) return 0;
      return gate;
}

/* Return the value of a nexus that is just a constant bit, or 0. */
static char constant_bit(ivl_nexus_t nex)
{
      char bit = 0;
      unsigned idx;

      for (idx = 0 ;  idx < ivl_nexus_ptrs(nex) ;  idx += 1) {
	    ivl_nexus_ptr_t ptr = ivl_nexus_ptr(nex, idx);
	    ivl_net_const_t con = ivl_nexus_ptr_con(ptr);
	    ivl_signal_t sig = ivl_nexus_ptr_sig(ptr);
	    if (con) {
		  if (bit || ivl_const_width(con) != 1 ||
		      (ivl_const_type(con) != IVL_VT_LOGIC &&
		       ivl_const_type(con) != IVL_VT_BOOL) ||
		      ivl_const_delay(con, 0) ||
		      ivl_nexus_ptr_drive0(ptr) != IVL_DR_STRONG ||
		      ivl_nexus_ptr_drive1(ptr) != IVL_DR_STRONG)
			return 0;
		  bit = ivl_const_bits(con)[0];
	    } else if (sig) {
		  if (!ivl_signal_local(sig) || ivl_signal_npath(sig) ||
		      ivl_signal_port(sig) != IVL_SIP_NONE)
			return 0;
	    } else if (ivl_nexus_ptr_log(ptr) == 0) {
		  return 0;
	    } else if (ivl_nexus_ptr_pin(ptr) == 0) {
		  return 0;
	    }
      }
      return bit;
}

static int find_gate(const struct path_cond*cond, ivl_net_logic_t gate)
{
      unsigned idx;
      for (idx = 0 ;  idx < cond->ngates ;  idx += 1)
	    if (cond->gates[idx] == gate) return idx;
      return -1;
}

/* Collect the gates of the condition. The operands of a gate come first. */
static int collect_gates(struct path_cond*cond, ivl_scope_t scope,
			 ivl_nexus_t nex)
{
      unsigned pdx;
      ivl_net_logic_t gate = condition_gate(scope, nex);

      if (gate == 0 || find_gate(cond, gate) >= 0) return 1;
      for (pdx = 1 ;  pdx < ivl_logic_pins(gate) ;  pdx += 1) {
	    ivl_nexus_t pin = ivl_logic_pin(gate, pdx);
	    if (pin == 0 || width_of_nexus(pin) != 1) return 0;
	    if (!collect_gates(cond, scope, pin)) return 0;
      }
      if (cond->ngates == MAX_GATES) return 0;
      cond->gates[cond->ngates++] = gate;
      return 1;
}

/* Check that only gates of this condition use the output of each gate. */
static int gates_are_private(const struct path_cond*cond)
{
      unsigned gdx, idx;
      for (gdx = 0 ;  gdx < cond->ngates ;  gdx += 1) {
	    ivl_nexus_t nex = ivl_logic_pin(cond->gates[gdx], 0);
	    for (idx = 0 ;  idx < ivl_nexus_ptrs(nex) ;  idx += 1) {
		  ivl_net_logic_t log = ivl_nexus_ptr_log(ivl_nexus_ptr(nex, idx));
		  if (log && find_gate(cond, log) < 0) return 0;
	    }
      }
      return 1;
}

static int make_text(struct path_cond*cond)
{
      char*cp;
      unsigned gdx, pdx, idx;

      cond->text = malloc(cond->ngates * 32 + 1);
      cp = cond->text;
      for (gdx = 0 ;  gdx < cond->ngates ;  gdx += 1) {
	    ivl_net_logic_t gate = cond->gates[gdx];
	    cp += sprintf(cp, "%s%s", gdx ? ";" : "", gate_name(gate));
	    for (pdx = 1 ;  pdx < ivl_logic_pins(gate) ;  pdx += 1) {
		  ivl_nexus_t nex = ivl_logic_pin(gate, pdx);
		  char bit = constant_bit(nex);
		  if (bit) {
			cp += sprintf(cp, " %c", bit);
			continue;
		  }
		  for (idx = 0 ;  idx < gdx ;  idx += 1)
			if (ivl_logic_pin(cond->gates[idx], 0) == nex) break;
		  if (idx < gdx) {
			cp += sprintf(cp, " g%u", idx);
			continue;
		  }
		  for (idx = 0 ;  idx < cond->ninputs ;  idx += 1)
			if (cond->inputs[idx] == nex) break;
		  if (idx == cond->ninputs) {
			if (cond->ninputs == MAX_INPUTS) return 0;
			cond->inputs[cond->ninputs++] = nex;
		  }
		  cp += sprintf(cp, " i%u", idx);
	    }
      }
      return cond->ninputs > 0;
}

static void elide_nexus(ivl_nexus_t nex, const char*label)
{
      struct vvp_nexus_data*data = calloc(1, sizeof(struct vvp_nexus_data));
      data->net_input = label ? strdup(label) : 0;
      data->flags = VVP_NEXUS_DATA_PATH_COND;
      ivl_nexus_set_private(nex, data);
}

/*
 * A constant needs no net if only these gates use it.
 */
static void elide_constants(const struct path_cond*cond)
{
      unsigned gdx, pdx, idx;
      for (gdx = 0 ;  gdx < cond->ngates ;  gdx += 1) {
	    for (pdx = 1 ;  pdx < ivl_logic_pins(cond->gates[gdx]) ;  pdx += 1) {
		  ivl_nexus_t nex = ivl_logic_pin(cond->gates[gdx], pdx);
		  if (ivl_nexus_get_private(nex) || !constant_bit(nex)) continue;
		  for (idx = 0 ;  idx < ivl_nexus_ptrs(nex) ;  idx += 1) {
			ivl_net_logic_t log = ivl_nexus_ptr_log(ivl_nexus_ptr(nex, idx));
			if (log && find_gate(cond, log) < 0) break;
		  }
		  if (idx == ivl_nexus_ptrs(nex)) elide_nexus(nex, 0);
	    }
      }
}

static void find_path_cond(ivl_scope_t scope, ivl_nexus_t nex)
{
      struct path_cond*cond;
      const struct path_cond*same;
      char label[64];
      unsigned idx;

	/* More than one path can use the same condition. */
      if (ivl_nexus_get_private(nex)) return;
      if (condition_gate(scope, nex) == 0) return;

      cond = calloc(1, sizeof *cond);
      if (!collect_gates(cond, scope, nex) || !gates_are_private(cond) ||
	  !make_text(cond)) {
	    free(cond->text);
	    free(cond);
	    return;
      }

	/* Equal conditions share one statement. */
      snprintf(label, sizeof label, "L_%p", cond->gates[cond->ngates-1]);
      for (same = path_conds ;  same ;  same = same->next) {
	    if (same->ninputs != cond->ninputs || strcmp(same->text, cond->text)) continue;
	    for (idx = 0 ;  idx < cond->ninputs ;  idx += 1)
		  if (same->inputs[idx] != cond->inputs[idx]) break;
	    if (idx < cond->ninputs) continue;
	    snprintf(label, sizeof label, "L_%p", same->gates[same->ngates-1]);
	    free(cond->text);
	    cond->text = 0;
	    break;
      }

      elide_constants(cond);
      for (idx = 0 ;  idx+1 < cond->ngates ;  idx += 1)
	    elide_nexus(ivl_logic_pin(cond->gates[idx], 0), 0);
      elide_nexus(nex, label);

      if (cond->text == 0) {
	    free(cond);
	    return;
      }
      cond->next = path_conds;
      path_conds = cond;
}

void find_path_conds(ivl_scope_t scope)
{
      unsigned idx, pdx;
      for (idx = 0 ;  idx < ivl_scope_sigs(scope) ;  idx += 1) {
	    ivl_signal_t sig = ivl_scope_sig(scope, idx);
	    for (pdx = 0 ;  pdx < ivl_signal_npath(sig) ;  pdx += 1) {
		  ivl_nexus_t nex = ivl_path_condit(ivl_signal_path(sig, pdx));
		  if (nex) find_path_cond(scope, nex);
	    }
      }
}

int nexus_in_path_cond(ivl_nexus_t nex)
{
      const struct vvp_nexus_data*data = ivl_nexus_get_private(nex);
      return data && (data->flags & VVP_NEXUS_DATA_PATH_COND);
}

/*
 * Draw the condition in place of its last gate. The other gates are not
 * drawn at all.
 */
int draw_path_cond_gate(ivl_net_logic_t gate)
{
      struct path_cond**prev = &path_conds;
      struct path_cond*cond;
      const char*input[MAX_INPUTS];
      unsigned idx;

      if (!nexus_in_path_cond(ivl_logic_pin(gate, 0))) return 0;

      while (*prev && (*prev)->gates[(*prev)->ngates-1] != gate) prev = &(*prev)->next;
      cond = *prev;
      if (cond == 0) return 1;

      for (idx = 0 ;  idx < cond->ninputs ;  idx += 1)
	    input[idx] = draw_net_input(cond->inputs[idx]);
      fprintf(vvp_out, "L_%p .path_cond \"%s\"", gate, cond->text);
      for (idx = 0 ;  idx < cond->ninputs ;  idx += 1)
	    fprintf(vvp_out, ", %s", input[idx]);
      fprintf(vvp_out, ";\n");
      free(cond->text);
      cond->text = 0;
      return 1;
}

void cleanup_path_conds(void)
{
      while (path_conds) {
	    struct path_cond*cond = path_conds;
	    path_conds = cond->next;
	    free(cond->text);
	    free(cond);
      }
}

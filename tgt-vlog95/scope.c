/*
 * Copyright (C) 2010-2026 Cary R. (cygcary@yahoo.com)
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License along
 *  with this program; if not, write to the Free Software Foundation, Inc.,
 *  51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
 */

# include <inttypes.h>
# include <string.h>
# include "config.h"
# include "vlog95_priv.h"
# include "ivl_alloc.h"

const char *func_rtn_name = 0;

static void emit_func_return(ivl_signal_t sig)
{
        // Handle SV void functions.
      if (sig == 0)
            return;

      if (ivl_signal_dimensions(sig) > 0) {
	    fprintf(stderr, "%s:%u: vlog95 error: A function cannot return "
	                    "an array.\n", ivl_signal_file(sig),
	                    ivl_signal_lineno(sig));
	    vlog_errors += 1;
      } else if (ivl_signal_integer(sig)) {
	    fprintf(vlog_out, " integer");
      } else if (ivl_signal_data_type(sig) == IVL_VT_REAL) {
	    fprintf(vlog_out, " real");
      } else {
	    if (ivl_signal_signed(sig)) {
		  if (allow_signed) {
			fprintf(vlog_out, " signed");
		  } else {
			fprintf(stderr, "%s:%u: vlog95 error: Signed return "
			                "value for function `%s` is not "
					"supported.\n",
			                ivl_signal_file(sig),
			                ivl_signal_lineno(sig),
			                ivl_signal_basename(sig));
			vlog_errors += 1;
		  }
	    }
	    int msb, lsb;
	    get_sig_msb_lsb(sig, &msb, &lsb);
	    if (msb != 0 || lsb != 0) fprintf(vlog_out, " [%d:%d]", msb, lsb);
      }
}

void emit_sig_file_line(ivl_signal_t sig)
{
      if (emit_file_line) {
	    fprintf(vlog_out, " /* %s:%u */",
	                      ivl_signal_file(sig),
	                      ivl_signal_lineno(sig));
      }
}

static void emit_sig_id(ivl_signal_t sig)
{
      emit_id(ivl_signal_basename(sig));
      fprintf(vlog_out, ";");
      emit_sig_file_line(sig);
      fprintf(vlog_out, "\n");
}

static void emit_var_def(ivl_signal_t sig)
{
      if (ivl_signal_local(sig)) return;
      fprintf(vlog_out, "%*c", indent, ' ');
      if (ivl_signal_integer(sig)) {
	    fprintf(vlog_out, "integer ");
	    emit_sig_id(sig);
	    if (ivl_signal_dimensions(sig) > 0) {
		  fprintf(stderr, "%s:%u: vlog95 error: Integer arrays (%s) "
		                  "are not supported.\n", ivl_signal_file(sig),
		                  ivl_signal_lineno(sig),
		                  ivl_signal_basename(sig));
		  vlog_errors += 1;
	    }
      } else if (ivl_signal_data_type(sig) == IVL_VT_REAL) {
	    fprintf(vlog_out, "real ");
	    emit_sig_id(sig);
	    if (ivl_signal_dimensions(sig) > 0) {
		  fprintf(stderr, "%s:%u: vlog95 error: Real arrays (%s) "
		                  "are not supported.\n", ivl_signal_file(sig),
		                  ivl_signal_lineno(sig),
		                  ivl_signal_basename(sig));
		  vlog_errors += 1;
	    }
      } else if (ivl_signal_data_type(sig) == IVL_VT_STRING) {
	    fprintf(vlog_out, "string ");
	    emit_sig_id(sig);
	    fprintf(stderr, "%s:%u: vlog95 error: SystemVerilog strings (%s) "
	                    "are not supported.\n", ivl_signal_file(sig),
	                    ivl_signal_lineno(sig), ivl_signal_basename(sig));
	    vlog_errors += 1;
      } else if (ivl_signal_data_type(sig) == IVL_VT_DARRAY) {
	    fprintf(vlog_out, "<dynamic array> ");
	    emit_sig_id(sig);
	    fprintf(stderr, "%s:%u: vlog95 error: SystemVerilog dynamic "
	                    "arrays (%s) are not supported.\n",
	                    ivl_signal_file(sig),
	                    ivl_signal_lineno(sig), ivl_signal_basename(sig));
	    vlog_errors += 1;
      } else if (ivl_signal_data_type(sig) == IVL_VT_QUEUE) {
	    fprintf(vlog_out, "<queue> ");
	    emit_sig_id(sig);
	    fprintf(stderr, "%s:%u: vlog95 error: SystemVerilog queues "
	                    "(%s) are not supported.\n",
	                    ivl_signal_file(sig),
	                    ivl_signal_lineno(sig), ivl_signal_basename(sig));
	    vlog_errors += 1;
      } else {
	    int msb, lsb;
	    get_sig_msb_lsb(sig, &msb, &lsb);
	    fprintf(vlog_out, "reg ");
	    if (ivl_signal_signed(sig)) {
		  if (allow_signed) {
			fprintf(vlog_out, "signed ");
		  } else {
			fprintf(stderr, "%s:%u: vlog95 error: Signed registers "
			                "(%s) are not supported.\n",
			                ivl_signal_file(sig),
			                ivl_signal_lineno(sig),
			                ivl_signal_basename(sig));
			vlog_errors += 1;
		  }
	    }
	    if (msb != 0 || lsb != 0) fprintf(vlog_out, "[%d:%d] ", msb, lsb);
	    emit_id(ivl_signal_basename(sig));
	    if (ivl_signal_dimensions(sig) > 0) {
		  unsigned wd_count = ivl_signal_array_count(sig);
		  int first = ivl_signal_array_base(sig);
		  int last = first + wd_count - 1;
		  if (ivl_signal_array_addr_swapped(sig)) {
			fprintf(vlog_out, " [%d:%d]", last, first);
		  } else {
			fprintf(vlog_out, " [%d:%d]", first, last);
		  }
	    }
	    fprintf(vlog_out, ";");
	    emit_sig_file_line(sig);
	    fprintf(vlog_out, "\n");
      }
}

/*
 * Keep a list of constants that drive nets and need to be emitted as
 * a continuous assignment.
*/
typedef struct {
            ivl_signal_t    sig;
            ivl_nexus_ptr_t nex_ptr;
        } net_const_t;

static net_const_t *net_consts = 0;
static unsigned num_net_consts = 0;

static void add_net_const_to_list(ivl_signal_t sig, ivl_nexus_ptr_t nex_ptr)
{
      num_net_consts += 1;
      net_consts = realloc(net_consts, num_net_consts * sizeof(net_const_t));
      net_consts[num_net_consts-1].sig = sig;
      net_consts[num_net_consts-1].nex_ptr = nex_ptr;
}

static unsigned emit_and_free_net_const_list(ivl_scope_t scope)
{
      unsigned idx;
      for (idx = 0; idx < num_net_consts; idx += 1) {
	    emit_signal_net_const_as_ca(scope, net_consts[idx].sig,
                                        net_consts[idx].nex_ptr);
      }
      free(net_consts);
      net_consts = 0;
      idx = num_net_consts != 0;
      num_net_consts = 0;
      return idx;
}

static void save_net_constants(const ivl_scope_t scope, ivl_signal_t sig)
{
      ivl_nexus_t nex = ivl_signal_nex(sig, 0);
      unsigned idx, count = ivl_nexus_ptrs(nex);
      for (idx = 0; idx < count; idx += 1) {
	    ivl_nexus_ptr_t nex_ptr = ivl_nexus_ptr(nex, idx);
	    ivl_net_const_t net_const = ivl_nexus_ptr_con(nex_ptr);
	    if (! net_const) continue;
	    if (scope != ivl_const_scope(net_const)) continue;
	    add_net_const_to_list(sig, nex_ptr);
      }
}

static void emit_net_def(ivl_scope_t scope, ivl_signal_t sig)
{
      int msb, lsb;
      get_sig_msb_lsb(sig, &msb, &lsb);
      if (ivl_signal_local(sig)) return;
      fprintf(vlog_out, "%*c", indent, ' ');
      if (ivl_signal_data_type(sig) == IVL_VT_REAL){
	    fprintf(vlog_out, "wire ");
	    emit_sig_id(sig);
	    fprintf(stderr, "%s:%u: vlog95 error: Real nets (%s) are "
	                    "not supported.\n", ivl_signal_file(sig),
	                    ivl_signal_lineno(sig), ivl_signal_basename(sig));
	    vlog_errors += 1;
      } else if (ivl_signal_dimensions(sig) > 0) {
	    fprintf(vlog_out, "wire ");
	    if (msb != 0 || lsb != 0) fprintf(vlog_out, "[%d:%d] ", msb, lsb);
	    emit_sig_id(sig);
	    fprintf(stderr, "%s:%u: vlog95 error: Array nets (%s) are "
	                    "not supported.\n", ivl_signal_file(sig),
	                    ivl_signal_lineno(sig), ivl_signal_basename(sig));
	    vlog_errors += 1;
      } else {
	    switch (ivl_signal_type(sig)) {
	      case IVL_SIT_TRI:
	      case IVL_SIT_UWIRE:
// HERE: Need to add support for supply nets. Probably supply strength
//       with a constant 0/1 driver for all the bits.
		  fprintf(vlog_out, "wire ");
		  break;
	      case IVL_SIT_TRI0:
		  fprintf(vlog_out, "tri0 ");
		  break;
	      case IVL_SIT_TRI1:
		  fprintf(vlog_out, "tri1 ");
		  break;
	      case IVL_SIT_TRIAND:
		  fprintf(vlog_out, "wand ");
		  break;
	      case IVL_SIT_TRIOR:
		  fprintf(vlog_out, "wor ");
		  break;
	      default:
		  fprintf(vlog_out, "<unknown> ");
		  fprintf(stderr, "%s:%u: vlog95 error: Unknown net type "
	                    "(%d).\n", ivl_signal_file(sig),
	                    ivl_signal_lineno(sig), (int)ivl_signal_type(sig));
		  vlog_errors += 1;
		  break;
	    }
	    if (ivl_signal_signed(sig)) {
		  if (allow_signed) {
			fprintf(vlog_out, "signed ");
		  } else {
			fprintf(stderr, "%s:%u: vlog95 error: Signed nets (%s) "
			                "are not supported.\n",
			                ivl_signal_file(sig),
			                ivl_signal_lineno(sig),
			                ivl_signal_basename(sig));
			vlog_errors += 1;
		  }
	    }
	    if (msb != 0 || lsb != 0) fprintf(vlog_out, "[%d:%d] ", msb, lsb);
	    emit_sig_id(sig);
	      /* A constant driving a net does not create an lpm or logic
	       * element in the design so save them from the definition. */
	    save_net_constants(scope, sig);
      }
}

static ivl_signal_t get_port_from_nexus(const ivl_scope_t scope, ivl_nexus_t nex,
                                      unsigned *word)
{
      assert(nex);
      unsigned idx, count = ivl_nexus_ptrs(nex);
      ivl_signal_t sig = 0;
      *word = 0;
      for (idx = 0; idx < count; idx += 1) {
	    ivl_nexus_ptr_t nex_ptr = ivl_nexus_ptr(nex, idx);
	    ivl_signal_t t_sig = ivl_nexus_ptr_sig(nex_ptr);
	    if (t_sig) {
		  if (ivl_signal_scope(t_sig) != scope) continue;
		  assert(! sig);
		  sig = t_sig;
		  *word = ivl_nexus_ptr_pin(nex_ptr);
	    }
      }
      return sig;
}

static bool has_timing_checks(ivl_scope_t scope)
{
      return ivl_scope_widths(scope) || ivl_scope_periods(scope) ||
          ivl_scope_setups(scope) || ivl_scope_holds(scope) ||
          ivl_scope_recoveries(scope) || ivl_scope_removals(scope) ||
          ivl_scope_recrems(scope) || ivl_scope_setupholds(scope);
}

/* A shared wrapper has just one child call in the generated source. Preserve
 * each call's actuals for a leaf whose entire body is a delayed scalar
 * wire. The target already has the three scaled delays, but no expression
 * connecting them to their source parameters. */
struct buffer_type {
      const char *name;
      bool repeated;
      unsigned count; /* 0 excludes this type, otherwise one or three slots. */
      struct buffer_type *next;
};
static struct buffer_type *buffers;
static const char delay_prefix[] = "_ivl_buf_delay";

/* Only change a leaf reached through an ordinary nested module.
 * Direct calls and parameterized parents already have separate calls. */
static bool nested_leaf(ivl_scope_t scope)
{
      if (ivl_scope_type(scope) != IVL_SCT_MODULE || !ivl_scope_params(scope))
            return false;
      ivl_scope_t parent = ivl_scope_parent(scope);
      return parent && ivl_scope_type(parent) == IVL_SCT_MODULE &&
             ivl_scope_parent(parent) && !ivl_scope_params(parent);
}

static struct buffer_type *find_buffer(ivl_scope_t scope)
{
      if (!buffers || !nested_leaf(scope)) return 0;
      for (struct buffer_type *it = buffers; it; it = it->next)
            if (!strcmp(it->name, ivl_scope_tname(scope))) return it;
      return 0;
}

static unsigned buffer_delays(ivl_scope_t scope)
{
      struct buffer_type *type = find_buffer(scope);
      return type && type->repeated ? type->count : 0;
}

static int has_child(ivl_scope_t child, void *unused)
{
      (void)child;
      (void)unused;
      return 1;
}

static bool delay_buffer_body(ivl_scope_t scope, struct buffer_type *type)
{
      if (ivl_scope_ports(scope) != 2 || ivl_scope_logs(scope) != 1 ||
          ivl_scope_children(scope, has_child, 0) || ivl_scope_lpms(scope) ||
          ivl_scope_switches(scope) || ivl_scope_events(scope) ||
          has_timing_checks(scope)) return false;
      ivl_net_logic_t buf = ivl_scope_log(scope, 0);
      if (ivl_logic_type(buf) != IVL_LO_BUFZ || ivl_logic_width(buf) != 1 ||
          ivl_logic_drive0(buf) != IVL_DR_STRONG ||
          ivl_logic_drive1(buf) != IVL_DR_STRONG ||
          ivl_logic_pin(buf, 0) == ivl_logic_pin(buf, 1)) return false;
      for (unsigned i = 0; i < 3; i += 1) {
            ivl_expr_t d = ivl_logic_delay(buf, i);
            if (!d || ivl_expr_type(d) != IVL_EX_NUMBER) return false;
            if (d != ivl_logic_delay(buf, 0)) type->count = 3;
      }
      unsigned ports = 0;
      for (unsigned i = 0; i < ivl_scope_sigs(scope); i += 1) {
            ivl_signal_t sig = ivl_scope_sig(scope, i);
            if (ivl_signal_local(sig)) continue;
            if (ivl_signal_type(sig) != IVL_SIT_TRI || ivl_signal_signed(sig) ||
                ivl_signal_width(sig) != 1 || ivl_signal_dimensions(sig) ||
                ivl_signal_packed_dimensions(sig) || ivl_signal_npath(sig) ||
                !strncmp(ivl_signal_basename(sig), delay_prefix,
                         sizeof delay_prefix - 1)) return false;
            unsigned pin;
            switch (ivl_signal_port(sig)) {
              case IVL_SIP_INPUT:  pin = 1; break;
              case IVL_SIP_OUTPUT: pin = 0; break;
              default: return false;
            }
            if (ivl_signal_nex(sig, 0) != ivl_logic_pin(buf, pin)) return false;
            ports |= 1U << pin;
      }
      if (ports != 3) return false;
      bool overridable = false;
      for (unsigned i = 0; i < ivl_scope_params(scope); i += 1) {
            ivl_parameter_t p = ivl_scope_param(scope, i);
            if (!ivl_parameter_is_specparam(p)) overridable = true;
            if (ivl_parameter_is_type(p) || ivl_parameter_local(p) ||
                !ivl_parameter_expr(p) ||
                ivl_expr_type(ivl_parameter_expr(p)) != IVL_EX_NUMBER ||
                !strncmp(ivl_parameter_basename(p), delay_prefix,
                         sizeof delay_prefix - 1)) return false;
      }
      /* Fixed specify parameters alone need no overrides. */
      return overridable;
}

/* Check all uses of a candidate type before sharing it. */
static int collect_buffers(ivl_scope_t scope, void *unused)
{
      if (ivl_scope_type(scope) != IVL_SCT_MODULE) return 0;
      if (nested_leaf(scope) && ivl_scope_logs(scope) == 1 &&
          ivl_logic_delay(ivl_scope_log(scope, 0), 0)) {
            struct buffer_type *type = find_buffer(scope);
            if (type) {
                  type->repeated = true;
            } else {
                  type = malloc(sizeof *type);
                  type->name = ivl_scope_tname(scope);
                  type->repeated = false;
                  type->count = 1;
                  type->next = buffers;
                  buffers = type;
            }
      }
      return ivl_scope_children(scope, collect_buffers, unused);
}

static int check_buffers(ivl_scope_t scope, void *unused)
{
      struct buffer_type *type = find_buffer(scope);
      if (type && type->repeated && type->count &&
          !delay_buffer_body(scope, type))
            type->count = 0;
      return ivl_scope_children(scope, check_buffers, unused);
}

static int exclude_process(ivl_process_t proc, void *unused)
{
      (void)unused;
      struct buffer_type *type = find_buffer(ivl_process_scope(proc));
      if (type) type->count = 0;
      return 0;
}

void prepare_delay_buffers(ivl_scope_t *roots, unsigned count)
{
      for (unsigned i = 0; i < count; i += 1)
            ivl_scope_children(roots[i], collect_buffers, 0);
      if (!buffers) return;
      for (unsigned i = 0; i < count; i += 1) check_buffers(roots[i], 0);
      ivl_design_process(design, exclude_process, 0);
}

/* Only a root is guaranteed to be emitted once per instance. */
static int emit_buffer_overrides(ivl_scope_t scope, void *root)
{
      unsigned count = buffer_delays(scope);
      if (count) {
            for (unsigned i = 0; i < ivl_scope_params(scope); i += 1) {
                  ivl_parameter_t p = ivl_scope_param(scope, i);
                  fprintf(vlog_out, "%*cdefparam ", indent, ' ');
                  emit_scope_module_path(root, scope);
                  emit_id(ivl_parameter_basename(p));
                  fprintf(vlog_out, " = ");
                  ivl_expr_t e = ivl_parameter_expr(p);
                  emit_number(ivl_expr_bits(e), ivl_expr_width(e),
                              ivl_expr_signed(e), ivl_expr_file(e),
                              ivl_expr_lineno(e));
                  fprintf(vlog_out, ";\n");
            }
            ivl_net_logic_t buf = ivl_scope_log(scope, 0);
            for (unsigned i = 0; i < count; i += 1) {
                  fprintf(vlog_out, "%*cdefparam ", indent, ' ');
                  emit_scope_module_path(root, scope);
                  fprintf(vlog_out, "%s%u = ", delay_prefix, i);
                  emit_scaled_delayx(scope, ivl_logic_delay(buf, i), 0);
                  fprintf(vlog_out, ";\n");
            }
      }
      return ivl_scope_children(scope, emit_buffer_overrides, root);
}

bool emit_buffer_delay(ivl_scope_t scope)
{
      unsigned count = buffer_delays(scope);
      if (!count) return false;
      fprintf(vlog_out, " #(%s0", delay_prefix);
      if (count == 3)
            fprintf(vlog_out, ", %s1, %s2", delay_prefix, delay_prefix);
      fprintf(vlog_out, ")");
      return true;
}

static bool module_body_is_reusable(ivl_scope_t scope)
{
      if (buffer_delays(scope)) return true;
      unsigned int count = ivl_scope_params(scope);

      for (unsigned int idx = 0; idx < count; idx++) {
	    ivl_parameter_t par = ivl_scope_param(scope, idx);
	    if (ivl_parameter_local(par)) continue;
	    /* A fixed specify limit does not require a new module name.
	     * Keep separate bodies if a dotted reference could resolve
	     * to a different parent in each instance. */
	    if (!ivl_parameter_is_specparam(par) ||
	        ivl_scope_has_hierarchical_name(scope)) return false;
      }

      /* A caller can tie independent input ports together. The emitted
       * expressions then use this instance's shared nexus, so this body must
       * not be reused for another instance with distinct inputs. */
      count = ivl_scope_ports(scope);
      for (unsigned idx = 0; idx < count; idx += 1) {
            unsigned word;
            ivl_signal_t port = get_port_from_nexus(scope,
                                      ivl_scope_mod_port(scope, idx), &word);
            if (!port || ivl_signal_port(port) != IVL_SIP_INPUT) continue;
            for (unsigned other = 0; other < idx; other += 1) {
                  unsigned other_word;
                  ivl_signal_t previous = get_port_from_nexus(scope,
                                ivl_scope_mod_port(scope, other), &other_word);
                  if (!previous || ivl_signal_port(previous) != IVL_SIP_INPUT)
                        continue;
                  if (port != previous &&
                      ivl_signal_nex(port, word) ==
                      ivl_signal_nex(previous, other_word)) return false;
            }
      }

      return true;
}

/* A reused definition also reuses the module names in its instance calls.
 * A specialized descendant therefore needs a specialized wrapper. */
static int requires_specialization(ivl_scope_t scope, void *unused)
{
      (void)unused;
      if (ivl_scope_type(scope) == IVL_SCT_MODULE &&
          !module_body_is_reusable(scope)) return 1;
      return ivl_scope_children(scope, requires_specialization, 0);
}

static bool has_module_paths(ivl_scope_t scope)
{
      for (unsigned idx = 0; idx < ivl_scope_sigs(scope); ++idx) {
            if (ivl_signal_npath(ivl_scope_sig(scope, idx))) return true;
      }
      return false;
}

static bool scope_is_unique(ivl_scope_t scope)
{
      if (!module_body_is_reusable(scope)) return false;
      if (!ivl_scope_childs(scope)) return true;

      /* Ignoring a specparam permits a previously specialized wrapper to
       * share its definition. Check the calls in that wrapper and its
       * descendants. Keep the existing names of unrelated module types:
       * their SDF CELLTYPE may name them even when a child has parameters. */
      for (ivl_scope_t owner = scope; owner; owner = ivl_scope_parent(owner)) {
            for (unsigned i = 0; i < ivl_scope_params(owner); ++i) {
                  ivl_parameter_t par = ivl_scope_param(owner, i);
                  if (!ivl_parameter_is_specparam(par)) continue;
                  /* Do not give an intervening timing model a new
                   * CELLTYPE solely because an ancestor has a specparam.
                   * Wildcard SDF would silently skip that model. */
                  if (owner != scope && (has_timing_checks(scope) ||
                                         has_module_paths(scope))) return true;
                  return !ivl_scope_children(scope, requires_specialization, 0);
            }
      }
      return true;
}

/*
 * A specialized module normally uses type[instance.path]. An escaped
 * identifier can contain dots or even spell the entire generated name.
 * Keep the spelling for the first use and remember which scope owns it
 * so the instance and definition always agree. A null owner reserves a
 * name from the input design, including definitions we emit later.
 */
struct module_name {
      struct module_name *next;
      ivl_scope_t owner;
      char name[];
};

enum { MODULE_NAME_BUCKETS = 1021 };
static struct module_name *module_names[MODULE_NAME_BUCKETS];
static bool names_reserved;

static bool claim_module_name(const char *name, ivl_scope_t owner)
{
      unsigned hash = 0;
      for (const char *s = name; *s; s += 1)
            hash = 31 * hash + (unsigned char)*s;
      hash %= MODULE_NAME_BUCKETS;

      struct module_name *cur;
      for (cur = module_names[hash]; cur; cur = cur->next)
            if (!strcmp(cur->name, name)) return cur->owner == owner;

      cur = malloc(sizeof(*cur) + strlen(name) + 1);
      strcpy(cur->name, name);
      cur->owner = owner;
      cur->next = module_names[hash];
      module_names[hash] = cur;
      return true;
}

/* Only names containing a bracket can clash with type[instance.path]. */
static int reserve_module_names(ivl_scope_t scope, void *unused)
{
      (void)unused;
      if (ivl_scope_type(scope) == IVL_SCT_MODULE) {
            const char *name = ivl_scope_tname(scope);
            if (strchr(name, '[')) claim_module_name(name, 0);
      } else if (ivl_scope_type(scope) == IVL_SCT_PACKAGE) {
            char *name = get_package_name(scope);
            if (strchr(name, '[')) claim_module_name(name, 0);
            free(name);
      }
      for (unsigned idx = 0; idx < ivl_scope_logs(scope); idx += 1) {
            ivl_net_logic_t gate = ivl_scope_log(scope, idx);
            if (ivl_logic_type(gate) != IVL_LO_UDP) continue;
            const char *name = ivl_udp_name(ivl_logic_udp(gate));
            if (strchr(name, '[')) claim_module_name(name, 0);
      }
      return ivl_scope_children(scope, reserve_module_names, 0);
}

static void emit_mangled_name(ivl_scope_t scope, unsigned root)
{
      if (root || scope_is_unique(scope)) {
            emit_id(ivl_scope_tname(scope));
            return;
      }

        /* Only a design with specialized modules needs this scan. */
      if (!names_reserved) {
            ivl_scope_t *roots;
            unsigned count;
            ivl_design_roots(design, &roots, &count);
            for (unsigned idx = 0; idx < count; idx += 1)
                  reserve_module_names(roots[idx], 0);
            names_reserved = true;
      }

      const char *type = ivl_scope_tname(scope);
      const char *path = ivl_scope_name(scope);
      size_t len = strlen(type) + strlen(path) + 2;
        /* Allow three decimal digits per byte, a dollar sign and the NUL. */
      size_t extra = 3 * sizeof(unsigned) + 2;
      char *name = malloc(len + extra);
      snprintf(name, len + extra, "%s[%s]", type, path);
      for (unsigned idx = 1; !claim_module_name(name, scope); idx += 1)
            snprintf(name + len, extra, "$%u", idx);
      fprintf(vlog_out, "\\%s ", name);
      free(name);
}

/*
 * This function is called for each process in the design so that we
 * can extract the processes for the given scope.
 */
static int find_process(ivl_process_t proc, ivl_scope_t scope)
{
      if (scope == ivl_process_scope(proc)) emit_process(scope, proc);
      return 0;
}

static bool named_scalar(ivl_signal_t sig)
{
      return !ivl_signal_local(sig) && !ivl_signal_dimensions(sig) &&
             ivl_signal_width(sig) == 1 &&
             ivl_signal_data_type(sig) == IVL_VT_LOGIC;
}

/* With specify disabled a delayed wire can share a nexus with an input
 * or an internal register. A reference to the wire by name still needs
 * a driver in the translated module. */
static void emit_scalar_alias(ivl_scope_t scope, ivl_signal_t sig)
{
      if (ivl_scope_type(scope) != IVL_SCT_MODULE ||
          ivl_signal_port(sig) != IVL_SIP_NONE || !named_scalar(sig) ||
          (ivl_signal_type(sig) != IVL_SIT_TRI &&
           ivl_signal_type(sig) != IVL_SIT_UWIRE))
            return;

      ivl_nexus_t nex = ivl_signal_nex(sig, 0);
      unsigned count = ivl_nexus_ptrs(nex);
      ivl_signal_t source = 0;
      unsigned registers = 0;
      for (unsigned idx = 0; idx < count; idx += 1) {
            ivl_signal_t driver = ivl_nexus_ptr_sig(ivl_nexus_ptr(nex, idx));
            if (!driver || ivl_signal_scope(driver) != scope ||
                !named_scalar(driver)) continue;
            if (ivl_signal_port(driver) == IVL_SIP_INPUT) {
                  source = driver;
                  break;
            }
            if (ivl_signal_port(driver) == IVL_SIP_NONE &&
                ivl_signal_type(driver) == IVL_SIT_REG) {
                  source = driver;
                  registers += 1;
            }
      }
      if (!source || (ivl_signal_port(source) != IVL_SIP_INPUT && registers != 1))
            return;

      fprintf(vlog_out, "%*cassign ", indent, ' ');
      emit_id(ivl_signal_basename(sig));
      fprintf(vlog_out, " = ");
      emit_id(ivl_signal_basename(source));
      fprintf(vlog_out, ";\n");
}

void emit_scope_variables(ivl_scope_t scope)
{
      unsigned idx, count;
      assert(! num_net_consts);
	/* Output the parameters for this scope. */
      count = ivl_scope_params(scope);
      for (idx = 0; idx < count; idx += 1) {
	    ivl_parameter_t par = ivl_scope_param(scope, idx);
	      // vlog95 does not support type parameters. Places where type
	      // parameters have been used it will be replaced with the actual
	      // type that the module was instantiated with. Similar to
	      // typedefs.
	    if (ivl_parameter_is_type(par))
		  continue;

	    ivl_expr_t pex = ivl_parameter_expr(par);
	    fprintf(vlog_out, "%*cparameter ", indent, ' ');
	    emit_id(ivl_parameter_basename(par));
	    fprintf(vlog_out, " = ");
	      /* Need to emit the parameters value not its name. */
	    emitting_param = par;
	    emit_expr(scope, pex, ivl_parameter_width(par), 1, 0, 0);
	    emitting_param = 0;
	    fprintf(vlog_out, ";");
	    if (emit_file_line) {
		  fprintf(vlog_out, " /* %s:%u */",
		                    ivl_parameter_file(par),
		                    ivl_parameter_lineno(par));
	    }
	    fprintf(vlog_out, "\n");
      }
      unsigned delays = buffer_delays(scope);
      for (unsigned i = 0; i < delays; i += 1)
            fprintf(vlog_out, "%*cparameter %s%u = 0;\n",
                    indent, ' ', delay_prefix, i);
      if (count) fprintf(vlog_out, "\n");

	/* Output the signals for this scope. */
      count = ivl_scope_sigs(scope);
      for (idx = 0; idx < count; idx += 1) {
	    ivl_signal_t sig = ivl_scope_sig(scope, idx);
	    if (ivl_signal_type(sig) == IVL_SIT_REG) {
		    /* Do not output the implicit function return register. */
		  if (ivl_scope_type(scope) == IVL_SCT_FUNCTION &&
                      strcmp(ivl_signal_basename(sig),
		              ivl_scope_tname(scope)) == 0) continue;
		  emit_var_def(sig);
	    } else {
		  emit_net_def(scope, sig);
		  emit_child_select_drivers(scope, sig);
	    }
      }
	/* A wire may precede the register it aliases in declaration order. */
      for (idx = 0; idx < count; idx += 1)
	    emit_scalar_alias(scope, ivl_scope_sig(scope, idx));
      if (count) fprintf(vlog_out, "\n");

	/* Output the named events for this scope. */
      count = ivl_scope_events(scope);
      for (idx = 0; idx < count; idx += 1) {
	    ivl_event_t event = ivl_scope_event(scope, idx);
	      /* If this event has any type of edge sensitivity then it is
	       * not a named event. */
	    if (ivl_event_nany(event)) continue;
	    if (ivl_event_npos(event)) continue;
	    if (ivl_event_nneg(event)) continue;
	    fprintf(vlog_out, "%*cevent ", indent, ' ');
	    emit_id(ivl_event_basename(event));
	    fprintf(vlog_out, ";");
	    if (emit_file_line) {
		  fprintf(vlog_out, " /* %s:%u */",
		                    ivl_event_file(event),
		                    ivl_event_lineno(event));
	    }
	    fprintf(vlog_out, "\n");
      }
      if (count) fprintf(vlog_out, "\n");
      if (emit_and_free_net_const_list(scope)) fprintf(vlog_out, "\n");
}

static void emit_scope_file_line(ivl_scope_t scope)
{
      if (emit_file_line) {
	    fprintf(vlog_out, " /* %s:%u */",
	                      ivl_scope_file(scope),
	                      ivl_scope_lineno(scope));
      }
}

static void emit_module_ports(ivl_scope_t scope)
{
      unsigned idx, count = ivl_scope_ports(scope);

      if (count == 0) return;

      fprintf(vlog_out, "(");
      emit_nexus_as_ca(scope, ivl_scope_mod_port(scope, 0), 0, 0);
      for (idx = 1; idx < count; idx += 1) {
	    fprintf(vlog_out, ", ");
	    emit_nexus_as_ca(scope, ivl_scope_mod_port(scope, idx), 0, 0);
      }
      fprintf(vlog_out, ")");
}

static void emit_sig_type(ivl_signal_t sig)
{
      ivl_signal_type_t type = ivl_signal_type(sig);
      if (ivl_signal_dimensions(sig) != 0) {
	    fprintf(stderr, "%s:%u: vlog95 error: Array ports (%s) are not "
	                    "supported.\n",
	                    ivl_signal_file(sig),
	                    ivl_signal_lineno(sig),
	                    ivl_signal_basename(sig));
	    vlog_errors += 1;
      }
	/* Check to see if we have a variable (reg) or a net. */
      if (type == IVL_SIT_REG) {
	      /* The variable data type will be declared later, so here
		 we just want to declare the range and whether or not it
		 is signed. */
	    if (ivl_signal_integer(sig)) {
		  /* nothing to do */
	    } else if (ivl_signal_data_type(sig) == IVL_VT_REAL) {
		  /* nothing to do */
	    } else {
		  int msb, lsb;
		  get_sig_msb_lsb(sig, &msb, &lsb);
		  if (ivl_signal_signed(sig)) {
			if (allow_signed) {
			      fprintf(vlog_out, " signed");
			} else {
			      fprintf(stderr, "%s:%u: vlog95 error: Signed "
			                      "ports (%s) are not supported.\n",
			                      ivl_signal_file(sig),
			                      ivl_signal_lineno(sig),
			                      ivl_signal_basename(sig));
			      vlog_errors += 1;
			}
		  }
		  if (msb != 0 || lsb != 0) {
			fprintf(vlog_out, " [%d:%d]", msb, lsb);
		  }
	    }
      } else {
	    assert((type == IVL_SIT_TRI) ||
	           (type == IVL_SIT_TRI0) ||
	           (type == IVL_SIT_TRI1) ||
	           (type == IVL_SIT_UWIRE));
	    if (ivl_signal_data_type(sig) == IVL_VT_REAL) {
		  fprintf(stderr, "%s:%u: vlog95 error: Real net ports (%s) "
		                  "are not supported.\n",
		                  ivl_signal_file(sig),
		                  ivl_signal_lineno(sig),
		                  ivl_signal_basename(sig));
		  vlog_errors += 1;
	    } else {
		  int msb, lsb;
		  get_sig_msb_lsb(sig, &msb, &lsb);
		  if (ivl_signal_signed(sig)) {
			if (allow_signed) {
			      fprintf(vlog_out, " signed");
			} else {
			      fprintf(stderr, "%s:%u: vlog95 error: Signed net "
			                      "ports (%s) are not supported.\n",
			                      ivl_signal_file(sig),
			                      ivl_signal_lineno(sig),
			                      ivl_signal_basename(sig));
			      vlog_errors += 1;
			}
		  }
		  if (msb != 0 || lsb != 0) {
			fprintf(vlog_out, " [%d:%d]", msb, lsb);
		  }
	    }
      }
}

static void emit_port(ivl_signal_t port)
{
      assert(port);
      fprintf(vlog_out, "%*c", indent, ' ');
      switch (ivl_signal_port(port)) {
	case IVL_SIP_INPUT:
	    fprintf(vlog_out, "input");
	    break;
	case IVL_SIP_OUTPUT:
	    fprintf(vlog_out, "output");
	    break;
	case IVL_SIP_INOUT:
	    fprintf(vlog_out, "inout");
	    break;
	case IVL_SIP_REF:
	      /* The sorry for the call of a task with ref arguments is
	       * reported where the call is translated. */
	    fprintf(vlog_out, "<ref>");
	    break;
	default:
	    fprintf(vlog_out, "<unknown>");
	    fprintf(stderr, "%s:%u: vlog95 error: Unknown port direction (%d) "
	                    "for signal %s.\n", ivl_signal_file(port),
	                    ivl_signal_lineno(port), (int)ivl_signal_port(port),
	                    ivl_signal_basename(port));
	    vlog_errors += 1;
	    break;
      }
      emit_sig_type(port);
      fprintf(vlog_out, " ");
	/* Split port (arg[7:4],arg[3:0]) are generated using local signals. */
      if (ivl_signal_local(port)) {
	    fprintf(vlog_out, "ivlog%s", ivl_signal_basename(port));
      } else {
	    emit_id(ivl_signal_basename(port));
      }
      fprintf(vlog_out, ";");
      emit_sig_file_line(port);
      fprintf(vlog_out, "\n");
}

static void emit_module_port_defs(ivl_scope_t scope)
{
      unsigned word, idx, count = ivl_scope_ports(scope);
      for (idx = 0; idx < count; idx += 1) {
	    ivl_nexus_t nex = ivl_scope_mod_port(scope, idx);
	    ivl_signal_t port = get_port_from_nexus(scope, nex, &word);
// HERE: Do we need to use word?
	    if (port) emit_port(port);
	    else {
		  fprintf(vlog_out, "<missing>");
		  fprintf(stderr, "%s:%u: vlog95 error: Could not find signal "
	                    "definition for port (%u) of module %s.\n",
		            ivl_scope_file(scope), ivl_scope_lineno(scope),
	                    idx + 1, ivl_scope_basename(scope));
		  vlog_errors += 1;
	    }
      }
      if (count) fprintf(vlog_out, "\n");
}

/* A static part of a parent wire can be passed directly to a child inout.
 * Only elide the connecting switch if its narrow side is private to that
 * connection. Other switches and parent-side users need an actual net. */
static ivl_signal_t inout_part_wire(ivl_scope_t scope, ivl_switch_t sw)
{
      if (ivl_switch_type(sw) != IVL_SW_TRAN_VP ||
          ivl_switch_scope(sw) != scope)
            return 0;

      ivl_nexus_t part = ivl_switch_b(sw);
      unsigned has_port = 0;
      for (unsigned idx = 0; idx < ivl_nexus_ptrs(part); idx += 1) {
            ivl_nexus_ptr_t ptr = ivl_nexus_ptr(part, idx);
            ivl_signal_t sig = ivl_nexus_ptr_sig(ptr);
            if (sig) {
                  if (ivl_signal_scope(sig) == scope && !ivl_signal_local(sig))
                        return 0;
                  if (ivl_scope_parent(ivl_signal_scope(sig)) == scope) {
                        if (ivl_signal_port(sig) == IVL_SIP_INOUT)
                              has_port = 1;
                        else if (ivl_signal_port(sig) != IVL_SIP_NONE)
                              return 0;
                  }
            }
            ivl_switch_t other = ivl_nexus_ptr_switch(ptr);
            ivl_net_logic_t logic = ivl_nexus_ptr_log(ptr);
            ivl_lpm_t lpm = ivl_nexus_ptr_lpm(ptr);
            ivl_net_const_t con = ivl_nexus_ptr_con(ptr);
            if (ivl_nexus_ptr_branch(ptr) ||
                (other && other != sw && ivl_switch_scope(other) == scope) ||
                (logic && ivl_logic_scope(logic) == scope) ||
                (lpm && ivl_lpm_scope(lpm) == scope) ||
                (con && ivl_const_scope(con) == scope))
                  return 0;
      }
      if (!has_port) return 0;

      ivl_nexus_t bus = ivl_switch_a(sw);
      for (unsigned idx = 0; idx < ivl_nexus_ptrs(bus); idx += 1) {
            ivl_signal_t sig = ivl_nexus_ptr_sig(ivl_nexus_ptr(bus, idx));
            if (sig && ivl_signal_scope(sig) == scope && !ivl_signal_local(sig) &&
                !ivl_signal_dimensions(sig) && ivl_signal_packed_dimensions(sig) == 1 &&
                ivl_signal_width(sig) == ivl_switch_width(sw))
                  return sig;
      }
      return 0;
}

static unsigned emit_inout_part(ivl_scope_t scope, ivl_nexus_t part)
{
      for (unsigned idx = 0; idx < ivl_nexus_ptrs(part); idx += 1) {
            ivl_switch_t sw = ivl_nexus_ptr_switch(ivl_nexus_ptr(part, idx));
            if (!sw || ivl_switch_b(sw) != part) continue;
            ivl_signal_t sig = inout_part_wire(scope, sw);
            if (!sig) continue;
            int left, right;
            get_sig_msb_lsb(sig, &left, &right);
            int step = left >= right ? 1 : -1;
            int64_t first = right + step * (int64_t)ivl_switch_offset(sw);
            unsigned width = ivl_switch_part(sw);
            emit_id(ivl_signal_basename(sig));
            if (width > 1)
                  fprintf(vlog_out, "[%"PRId64":%"PRId64"]",
                          first + step * ((int64_t)width - 1), first);
            else
                  fprintf(vlog_out, "[%"PRId64"]", first);
            return 1;
      }
      return 0;
}

/* An output may also feed buffered inputs inside the instance. Follow
 * the instance's own buffer to the parent, not one of those loads. */
static ivl_nexus_t output_connection(ivl_scope_t scope, unsigned idx,
                                     ivl_signal_t port, ivl_nexus_t nex)
{
      if (idx < ivl_scope_mod_module_ports(scope)) {
            ivl_net_logic_t buf = ivl_scope_mod_module_port_buffer(scope, idx);
            if (buf && ivl_logic_type(buf) == IVL_LO_BUFT &&
                ivl_logic_pin(buf, 1) == nex)
                  return ivl_logic_pin(buf, 0);
      }

      /* A specify destination can be isolated without -ginterconnect.
       * Its buffer has no port index. Require a unique match. */
      if (!ivl_signal_npath(port)) return 0;
      ivl_nexus_t out = 0;
      for (unsigned i = 0; i < ivl_nexus_ptrs(nex); i += 1) {
            ivl_net_logic_t buf = ivl_nexus_ptr_log(ivl_nexus_ptr(nex, i));
            if (!buf || ivl_logic_type(buf) != IVL_LO_BUFT ||
                ivl_logic_scope(buf) != scope || ivl_logic_pin(buf, 1) != nex)
                  continue;
            if (out) return 0;
            out = ivl_logic_pin(buf, 0);
      }
      return out;
}

static void emit_module_call_expr(ivl_scope_t scope, unsigned idx)
{
      unsigned word;
      ivl_nexus_t nex = ivl_scope_mod_port(scope, idx);
      ivl_signal_t port = get_port_from_nexus(scope, nex, &word);
      if (ivl_signal_port(port) == IVL_SIP_OUTPUT &&
          emit_output_part(scope, ivl_signal_nex(port, word)))
            return;
      if (ivl_signal_port(port) == IVL_SIP_INOUT &&
          emit_inout_part(ivl_scope_parent(scope), ivl_signal_nex(port, word)))
            return;
	/* For an input port we need to emit the driving expression. */
      if (ivl_signal_port(port) == IVL_SIP_INPUT) {
	    emit_nexus_port_driver_as_ca(ivl_scope_parent(scope),
	                                 ivl_signal_nex(port, word));
	/* For an output we need to emit the signal the output is driving. */
      } else {
            ivl_nexus_t net = ivl_signal_nex(port, word);
            ivl_nexus_t out = ivl_signal_port(port) == IVL_SIP_OUTPUT
                  ? output_connection(scope, idx, port, net) : 0;
            if (out) emit_name_of_nexus(ivl_scope_parent(scope), out, 0);
            else emit_nexus_as_ca(ivl_scope_parent(scope), net, 0, 0);
      }
}

static void emit_module_call_expressions(ivl_scope_t scope)
{
      unsigned idx, count = ivl_scope_ports(scope);
      if (count == 0) return;
      emit_module_call_expr(scope, 0);
      for (idx = 1; idx < count; idx += 1) {
	    fprintf(vlog_out, ", ");
	    emit_module_call_expr(scope, idx);
      }
}

static void emit_task_func_port_defs(ivl_scope_t scope)
{
      unsigned idx, count = ivl_scope_ports(scope);
      unsigned start = ivl_scope_type(scope) == IVL_SCT_FUNCTION;
      for (idx = start; idx < count; idx += 1) {
	    ivl_signal_t port = ivl_scope_port(scope, idx);
	    emit_port(port);
      }
	/* If the start and count are both 1 then this is a SystemVerilog
	 * function that does not have an argument so add a dummy one. */
      if ((start == 1) && (count == 1)) {
	    fprintf(vlog_out, "%*cinput _vlog95_dummy;", indent, ' ');
	    if (emit_file_line) fprintf(vlog_out, " /* no file/line */");
	    fprintf(vlog_out, "\n");
      }
      if (count) fprintf(vlog_out, "\n");
}

/*
 * Recursively look for the named block in the given statement.
 */
static int has_named_block(ivl_scope_t scope, ivl_statement_t stmt)
{
      unsigned idx, count;
      int rtn = 0;
      if (! stmt) return 0;
      switch (ivl_statement_type(stmt)) {
	  /* Block or fork items can contain a named block. */
	case IVL_ST_BLOCK:
	case IVL_ST_FORK:
	case IVL_ST_FORK_JOIN_ANY:
	case IVL_ST_FORK_JOIN_NONE:
	    if (ivl_stmt_block_scope(stmt) == scope) return 1;
	    count = ivl_stmt_block_count(stmt);
	    for (idx = 0; (idx < count) && ! rtn ; idx += 1) {
		  rtn |= has_named_block(scope,
		                         ivl_stmt_block_stmt(stmt, idx));
	    }
	    break;
	  /* Case items can contain a named block. */
	case IVL_ST_CASE:
	case IVL_ST_CASER:
	case IVL_ST_CASEX:
	case IVL_ST_CASEZ:
	    count = ivl_stmt_case_count(stmt);
	    for (idx = 0; (idx < count) && ! rtn; idx += 1) {
		  rtn |= has_named_block(scope,
		                         ivl_stmt_case_stmt(stmt, idx));
	    }
	    break;
	  /* Either the true or false clause may have a named block. */
	case IVL_ST_CONDIT:
	    rtn = has_named_block(scope, ivl_stmt_cond_true(stmt));
	    if (! rtn) {
		  rtn = has_named_block(scope, ivl_stmt_cond_false(stmt));
	    }
	    break;
	  /* The looping statements may have a named block. */
	case IVL_ST_DO_WHILE:
	case IVL_ST_FOREVER:
	case IVL_ST_REPEAT:
	case IVL_ST_WHILE:
	  /* The delay and wait statements may have a named block. */
	case IVL_ST_DELAY:
	case IVL_ST_DELAYX:
	case IVL_ST_WAIT:
	    rtn = has_named_block(scope, ivl_stmt_sub_stmt(stmt));
	    break;
	default: /* The rest cannot have a named block. */ ;
      }
      return rtn;
}

/*
 * Look at all the processes to see if we can find one with the expected
 * scope. If we don't find one then we can assume the block only has
 * variable definitions and needs to be emitted here in the scope code.
 */
static int no_stmts_in_process(ivl_process_t proc, ivl_scope_t scope)
{
      return has_named_block(scope, ivl_process_stmt(proc));
}

/*
 * If a named block has no statements then we may need to emit it here if
 * there are variable definitions in the scope. We translate all this to
 * an initial and named begin since that is enough to hold the variables.
 */
static void emit_named_block_scope(ivl_scope_t scope)
{
      unsigned idx, count = ivl_scope_events(scope);
      unsigned named_ev = 0;

	/* If there are no parameters, signals or named events then skip
	 * this block. */
      for (idx = 0; idx < count; idx += 1) {
	    ivl_event_t event = ivl_scope_event(scope, idx);
	      /* If this event has any type of edge sensitivity then it is
	       * not a named event. */
	    if (ivl_event_nany(event)) continue;
	    if (ivl_event_npos(event)) continue;
	    if (ivl_event_nneg(event)) continue;
	    named_ev = 1;
	    break;
      }
      if ((ivl_scope_params(scope) == 0) && (ivl_scope_sigs(scope) == 0) &&
	  (named_ev == 0)) return;
	/* Currently we only need to emit a named block for the variables
	 * if the parent scope is a module. This gets much more complicated
	 * if this is not true. */
      if (ivl_scope_type(ivl_scope_parent(scope)) != IVL_SCT_MODULE) return;
	/* Scan all the processes looking for one that matches this scope.
	 * If a match is found then this named block was already emitted by
	 * the process code. */
      if (ivl_design_process(design, (ivl_process_f)no_stmts_in_process,
                             scope)) return;
	/* A match was not found so emit the named block here to get the
	 * variable definitions. */
      fprintf(vlog_out, "\n%*cinitial begin: ", indent, ' ');
      emit_id(ivl_scope_tname(scope));
      emit_scope_file_line(scope);
      fprintf(vlog_out, "\n");
      indent += indent_incr;
      emit_scope_variables(scope);
      indent -= indent_incr;
      fprintf(vlog_out, "%*cend  /* ", indent, ' ');
      emit_id(ivl_scope_tname(scope));
      fprintf(vlog_out, " */\n");
}

/*
 * In SystemVerilog a task, function, or block can have a process to
 * initialize variables. SystemVerilog requires this to be before the
 * initial/always blocks are processed, but there's no way to express
 * this in Verilog-95.
 */
static int find_tfb_process(ivl_process_t proc, ivl_scope_t scope)
{
      if (scope == ivl_process_scope(proc)) {
	    ivl_scope_t mod_scope = scope;
	      /* A task or function or named block can only have initial
	       * processes that are used to set local variables. */
	    assert(ivl_process_type(proc) == IVL_PR_INITIAL);
	      /* Find the module scope for this task/function. */
	    while (ivl_scope_type(mod_scope) != IVL_SCT_MODULE &&
		   ivl_scope_type(mod_scope) != IVL_SCT_PACKAGE) {
		  mod_scope = ivl_scope_parent(mod_scope);
		  assert(mod_scope);
	    }
	      /* Emit the process in the module scope since that is where
	       * this all started. */
	    emit_process(mod_scope, proc);
      }
      return 0;
}

/*
 * Emit any initial blocks for the tasks/functions/named blocks in a module.
 */
static int emit_tfb_process(ivl_scope_t scope, ivl_scope_t parent)
{
      ivl_scope_type_t sc_type = ivl_scope_type(scope);
      (void)parent;  /* Parameter is not used. */
      if ((sc_type == IVL_SCT_FUNCTION) || (sc_type == IVL_SCT_TASK) ||
          (sc_type == IVL_SCT_BEGIN) || (sc_type == IVL_SCT_FORK)) {
	/* Output the initial/always blocks for this module. */
	    ivl_design_process(design, (ivl_process_f)find_tfb_process, scope);
      }
      return 0;
}

static void emit_path_delay(ivl_scope_t scope, ivl_delaypath_t dpath)
{
      unsigned idx, count = 6;
      uint64_t pdlys [12];
      pdlys[0] = ivl_path_delay(dpath, IVL_PE_01);
      pdlys[1] = ivl_path_delay(dpath, IVL_PE_10);
      pdlys[2] = ivl_path_delay(dpath, IVL_PE_0z);
      pdlys[3] = ivl_path_delay(dpath, IVL_PE_z1);
      pdlys[4] = ivl_path_delay(dpath, IVL_PE_1z);
      pdlys[5] = ivl_path_delay(dpath, IVL_PE_z0);
      pdlys[6] = ivl_path_delay(dpath, IVL_PE_0x);
      pdlys[7] = ivl_path_delay(dpath, IVL_PE_x1);
      pdlys[8] = ivl_path_delay(dpath, IVL_PE_1x);
      pdlys[9] = ivl_path_delay(dpath, IVL_PE_x0);
      pdlys[10] = ivl_path_delay(dpath, IVL_PE_xz);
      pdlys[11] = ivl_path_delay(dpath, IVL_PE_zx);
	/* If the first six pdlys match then this may be a 1 delay form. */
      if ((pdlys[0] == pdlys[1]) &&
          (pdlys[0] == pdlys[2]) &&
          (pdlys[0] == pdlys[3]) &&
          (pdlys[0] == pdlys[4]) &&
          (pdlys[0] == pdlys[5])) count = 1;
	/* Check to see if only a rise and fall value are given for the first
	 * six pdlys. */
      else if ((pdlys[0] == pdlys[2]) &&
               (pdlys[0] == pdlys[3]) &&
               (pdlys[1] == pdlys[4]) &&
               (pdlys[1] == pdlys[5])) count = 2;
	/* Check to see if a rise, fall and high-Z value are given for the
	 * first six pdlys. */
      else if ((pdlys[0] == pdlys[3]) &&
               (pdlys[1] == pdlys[5]) &&
               (pdlys[2] == pdlys[4])) count = 3;
	/* Now check to see if the 'bx related pdlys match the reduced
	 * delay form. If not then this is a twelve delay value. */
      if ((pdlys[6]  != ((pdlys[0] < pdlys[2]) ?  pdlys[0] : pdlys[2])) ||
          (pdlys[8]  != ((pdlys[1] < pdlys[4]) ?  pdlys[1] : pdlys[4])) ||
          (pdlys[11] != ((pdlys[3] < pdlys[5]) ?  pdlys[3] : pdlys[5])) ||
          (pdlys[7]  != ((pdlys[0] > pdlys[3]) ?  pdlys[0] : pdlys[3])) ||
          (pdlys[9]  != ((pdlys[1] > pdlys[5]) ?  pdlys[1] : pdlys[5])) ||
          (pdlys[10] != ((pdlys[2] > pdlys[4]) ?  pdlys[2] : pdlys[4]))) {
	    count = 12;
      }
      emit_scaled_delay(scope, pdlys[0]);
      for(idx = 1; idx < count; idx += 1) {
	    fprintf(vlog_out, ", ");
	    emit_scaled_delay(scope, pdlys[idx]);
      }
}

static void emit_specify_paths(ivl_scope_t scope, ivl_signal_t sig)
{
      unsigned idx, count = ivl_signal_npath(sig);
      for(idx = 0; idx < count; idx += 1) {
	    ivl_delaypath_t dpath = ivl_signal_path(sig, idx);
	    ivl_nexus_t cond = ivl_path_condit(dpath);
	    ivl_nexus_t source = ivl_path_source(dpath);
	    unsigned posedge = ivl_path_source_posedge(dpath);
	    unsigned negedge = ivl_path_source_negedge(dpath);
	    fprintf(vlog_out, "%*c", indent, ' ');
	    if (cond) {
		  const char*text = ivl_path_condition_text(dpath);
		  fprintf(vlog_out, "if (");
		  if (*text) fprintf(vlog_out, "%s", text);
		  else emit_nexus_as_ca(scope, cond, 0, 0);
		  fprintf(vlog_out, ") ");
	    } else if (ivl_path_is_condit(dpath)) {
		  fprintf(vlog_out, "ifnone ");
	    }
	    fprintf(vlog_out, "(");
	    if (posedge && !negedge) {
		  fprintf(vlog_out, "posedge ");
	    }
	    if (negedge && !posedge) {
		  fprintf(vlog_out, "negedge ");
	    }
	    int bit;
            ivl_signal_t port = ivl_path_source_bit(dpath, &bit);
            if (port) {
                  emit_id(ivl_signal_basename(port));
                  fprintf(vlog_out, "[%d]", bit);
            } else if ((port = ivl_path_scalar_source(dpath))) {
                  emit_id(ivl_signal_basename(port));
            } else emit_nexus_as_ca(scope, source, 0, 0);
	    if (ivl_path_is_parallel(dpath)) {
		  fprintf(vlog_out, " =>");
	    } else {
		  fprintf(vlog_out, " *>");
	    }
	      /* The compiler does not keep the source expression for an edge
	       * sensitive path so add a constant to get the syntax right. */
	    if (posedge || negedge) fprintf(vlog_out, "(");
	    emit_id(ivl_signal_basename(sig));
	    if (ivl_path_destination_index(dpath, &bit)) fprintf(vlog_out, "[%d]", bit);
	    if (posedge || negedge) fprintf(vlog_out, " : 1'bx /* Missing */)");
	    fprintf(vlog_out, ") = (");
	    emit_path_delay(scope, dpath);
	    fprintf(vlog_out, ");\n");
      }
}

/* The admitted timing qualifier has no generated helper net. Retain its HDL
 * source form so translation does not turn a conditional check unconditional. */
static void emit_tchk_condition(ivl_signal_t signal, ivl_tchk_cond_t kind)
{
      if (!signal) { assert(kind == IVL_TCHK_COND_NONE); return; }
      fprintf(vlog_out, " &&& (");
      if (kind == IVL_TCHK_COND_BIT_NOT) fprintf(vlog_out, "~");
      emit_id(ivl_signal_basename(signal));
      switch (kind) {
          case IVL_TCHK_COND_BARE:
          case IVL_TCHK_COND_BIT_NOT: break;
          case IVL_TCHK_COND_CASE_EQ0: fprintf(vlog_out, " === 1'b0"); break;
          case IVL_TCHK_COND_CASE_EQ1: fprintf(vlog_out, " === 1'b1"); break;
          case IVL_TCHK_COND_CASE_NE0: fprintf(vlog_out, " !== 1'b0"); break;
          case IVL_TCHK_COND_CASE_NE1: fprintf(vlog_out, " !== 1'b1"); break;
          case IVL_TCHK_COND_LOGIC_EQ0: fprintf(vlog_out, " == 1'b0"); break;
          case IVL_TCHK_COND_LOGIC_EQ1: fprintf(vlog_out, " == 1'b1"); break;
          case IVL_TCHK_COND_LOGIC_NE0: fprintf(vlog_out, " != 1'b0"); break;
          case IVL_TCHK_COND_LOGIC_NE1: fprintf(vlog_out, " != 1'b1"); break;
          default: assert(0);
      }
      fprintf(vlog_out, ")");
}

static void emit_width_checks(ivl_scope_t scope)
{
      unsigned idx;
      for (idx = 0; idx < ivl_scope_widths(scope); idx += 1) {
            ivl_width_t check = ivl_scope_width(scope, idx);
            ivl_signal_t notifier = ivl_width_notifier(check);
            fprintf(vlog_out, "%*c$width(%s ", indent, ' ',
                    ivl_width_posedge(check) ? "posedge" : "negedge");
            emit_id(ivl_signal_basename(ivl_width_reference(check)));
            emit_tchk_condition(ivl_width_condition(check),
                                ivl_width_condition_kind(check));
              /* The elaborated values are in this module's time units. */
            fprintf(vlog_out, ", %.17e, %.17e", ivl_width_limit(check),
                    ivl_width_threshold(check));
            if (notifier) {
                  fprintf(vlog_out, ", ");
                  emit_id(ivl_signal_basename(notifier));
            }
            fprintf(vlog_out, ");\n");
      }
}

static void emit_period_checks(ivl_scope_t scope)
{
      unsigned idx;
      for (idx = 0; idx < ivl_scope_periods(scope); idx += 1) {
            ivl_period_t check = ivl_scope_period(scope, idx);
            ivl_signal_t notifier = ivl_period_notifier(check);
            fprintf(vlog_out, "%*c$period(%s ", indent, ' ',
                    ivl_period_posedge(check) ? "posedge" : "negedge");
            emit_id(ivl_signal_basename(ivl_period_reference(check)));
            emit_tchk_condition(ivl_period_condition(check),
                                ivl_period_condition_kind(check));
            fprintf(vlog_out, ", %.17e", ivl_period_limit(check));
            if (notifier) {
                  fprintf(vlog_out, ", ");
                  emit_id(ivl_signal_basename(notifier));
            }
            fprintf(vlog_out, ");\n");
      }
}

static void emit_simple_timing_event(ivl_signal_t signal, int edge)
{
      if (edge == 1) fprintf(vlog_out, "posedge ");
      else if (edge == -1) fprintf(vlog_out, "negedge ");
      emit_id(ivl_signal_basename(signal));
}

static void emit_setup_checks(ivl_scope_t scope)
{
      unsigned idx;
      for (idx = 0; idx < ivl_scope_setups(scope); idx += 1) {
            ivl_setup_t check = ivl_scope_setup(scope, idx);
            ivl_signal_t notifier = ivl_setup_notifier(check);
            fprintf(vlog_out, "%*c$setup(", indent, ' ');
            emit_simple_timing_event(ivl_setup_data(check),
                                     ivl_setup_data_edge(check));
            int bit;
            if (ivl_setup_data_index(check, &bit)) fprintf(vlog_out, "[%d]", bit);
            emit_tchk_condition(ivl_setup_data_condition(check),
                                ivl_setup_data_condition_kind(check));
            fprintf(vlog_out, ", ");
            emit_simple_timing_event(ivl_setup_reference(check),
                                     ivl_setup_reference_edge(check));
            emit_tchk_condition(ivl_setup_reference_condition(check),
                                ivl_setup_reference_condition_kind(check));
            fprintf(vlog_out, ", %.17e", ivl_setup_limit(check));
            if (notifier) {
                  fprintf(vlog_out, ", ");
                  emit_id(ivl_signal_basename(notifier));
            }
            fprintf(vlog_out, ");\n");
      }
}

static void emit_hold_checks(ivl_scope_t scope)
{
      unsigned idx;
      for (idx = 0; idx < ivl_scope_holds(scope); idx += 1) {
            ivl_hold_t check = ivl_scope_hold(scope, idx);
            ivl_signal_t notifier = ivl_hold_notifier(check);
            fprintf(vlog_out, "%*c$hold(", indent, ' ');
            emit_simple_timing_event(ivl_hold_reference(check),
                                     ivl_hold_reference_edge(check));
            emit_tchk_condition(ivl_hold_reference_condition(check),
                                ivl_hold_reference_condition_kind(check));
            fprintf(vlog_out, ", ");
            emit_simple_timing_event(ivl_hold_data(check),
                                     ivl_hold_data_edge(check));
            int bit;
            if (ivl_hold_data_index(check, &bit)) fprintf(vlog_out, "[%d]", bit);
            emit_tchk_condition(ivl_hold_data_condition(check),
                                ivl_hold_data_condition_kind(check));
            fprintf(vlog_out, ", %.17e", ivl_hold_limit(check));
            if (notifier) {
                  fprintf(vlog_out, ", ");
                  emit_id(ivl_signal_basename(notifier));
            }
            fprintf(vlog_out, ");\n");
      }
}

static void emit_recovery_checks(ivl_scope_t scope)
{
      unsigned idx;
      for (idx = 0; idx < ivl_scope_recoveries(scope); idx += 1) {
            ivl_recovery_t check = ivl_scope_recovery(scope, idx);
            ivl_signal_t notifier = ivl_recovery_notifier(check);
            fprintf(vlog_out, "%*c$recovery(", indent, ' ');
            emit_simple_timing_event(ivl_recovery_reference(check),
                                     ivl_recovery_reference_edge(check));
            emit_tchk_condition(ivl_recovery_reference_condition(check),
                                ivl_recovery_reference_condition_kind(check));
            fprintf(vlog_out, ", ");
            emit_simple_timing_event(ivl_recovery_data(check),
                                     ivl_recovery_data_edge(check));
            emit_tchk_condition(ivl_recovery_data_condition(check),
                                ivl_recovery_data_condition_kind(check));
            fprintf(vlog_out, ", %.17e", ivl_recovery_limit(check));
            if (notifier) {
                  fprintf(vlog_out, ", ");
                  emit_id(ivl_signal_basename(notifier));
            }
            fprintf(vlog_out, ");\n");
      }
}

static void emit_removal_checks(ivl_scope_t scope)
{
      unsigned idx;
      for (idx = 0; idx < ivl_scope_removals(scope); idx += 1) {
            ivl_removal_t check = ivl_scope_removal(scope, idx);
            ivl_signal_t notifier = ivl_removal_notifier(check);
            fprintf(vlog_out, "%*c$removal(", indent, ' ');
            emit_simple_timing_event(ivl_removal_reference(check),
                                     ivl_removal_reference_edge(check));
            emit_tchk_condition(ivl_removal_reference_condition(check),
                                ivl_removal_reference_condition_kind(check));
            fprintf(vlog_out, ", ");
            emit_simple_timing_event(ivl_removal_data(check),
                                     ivl_removal_data_edge(check));
            emit_tchk_condition(ivl_removal_data_condition(check),
                                ivl_removal_data_condition_kind(check));
            fprintf(vlog_out, ", %.17e", ivl_removal_limit(check));
            if (notifier) {
                  fprintf(vlog_out, ", ");
                  emit_id(ivl_signal_basename(notifier));
            }
            fprintf(vlog_out, ");\n");
      }
}

static void emit_optional_gate(ivl_timing_gate_t gate)
{
      fprintf(vlog_out, ", ");
      if (gate.signal) emit_id(ivl_signal_basename(gate.signal));
      else if (gate.literal) fprintf(vlog_out, "1'b%c", gate.literal);
}

static void emit_timing_outputs(ivl_signal_t notifier, ivl_timing_gate_t stamp,
                                ivl_timing_gate_t enable, ivl_signal_t delayed_ref,
                                ivl_signal_t delayed_data)
{
      const bool have_delayed = delayed_ref || delayed_data;
      const bool emit_enable = enable.signal || enable.literal || have_delayed;
      const bool emit_stamp = stamp.signal || stamp.literal || emit_enable;

      if (!notifier && !emit_stamp) return;
      fprintf(vlog_out, ", ");
      if (notifier) emit_id(ivl_signal_basename(notifier));
      if (emit_stamp) emit_optional_gate(stamp);
      if (emit_enable) emit_optional_gate(enable);
      if (have_delayed) {
            fprintf(vlog_out, ", ");
            if (delayed_ref) emit_id(ivl_signal_basename(delayed_ref));
            if (delayed_data) {
                  fprintf(vlog_out, ", ");
                  emit_id(ivl_signal_basename(delayed_data));
            }
      }
}

static void emit_recrem_checks(ivl_scope_t scope)
{
      unsigned idx;
      for (idx = 0; idx < ivl_scope_recrems(scope); idx += 1) {
            ivl_recrem_t check = ivl_scope_recrem(scope, idx);
            ivl_signal_t notifier = ivl_recrem_notifier(check);
            fprintf(vlog_out, "%*c$recrem(", indent, ' ');
            emit_simple_timing_event(ivl_recrem_reference(check),
                                     ivl_recrem_reference_edge(check));
            emit_tchk_condition(ivl_recrem_reference_condition(check),
                                ivl_recrem_reference_condition_kind(check));
            fprintf(vlog_out, ", ");
            emit_simple_timing_event(ivl_recrem_data(check),
                                     ivl_recrem_data_edge(check));
            emit_tchk_condition(ivl_recrem_data_condition(check),
                                ivl_recrem_data_condition_kind(check));
            fprintf(vlog_out, ", %.17e, %.17e", ivl_recrem_recovery_limit(check),
                    ivl_recrem_removal_limit(check));
            emit_timing_outputs(notifier, ivl_recrem_timestamp_gate(check),
                                ivl_recrem_timecheck_gate(check),
                                ivl_recrem_delayed_reference(check),
                                ivl_recrem_delayed_data(check));
            fprintf(vlog_out, ");\n");
      }
}

static void emit_setuphold_checks(ivl_scope_t scope)
{
      unsigned idx;
      for (idx = 0; idx < ivl_scope_setupholds(scope); idx += 1) {
            ivl_setuphold_t check = ivl_scope_setuphold(scope, idx);
            ivl_signal_t notifier = ivl_setuphold_notifier(check);
            fprintf(vlog_out, "%*c$setuphold(", indent, ' ');
            emit_simple_timing_event(ivl_setuphold_reference(check),
                                     ivl_setuphold_reference_edge(check));
            emit_tchk_condition(ivl_setuphold_reference_condition(check),
                                ivl_setuphold_reference_condition_kind(check));
            fprintf(vlog_out, ", ");
            int bit;
            ivl_signal_t vector = ivl_setuphold_data_bit(check, &bit);
            emit_simple_timing_event(vector ? vector : ivl_setuphold_data(check),
                                     ivl_setuphold_data_edge(check));
            if (vector) fprintf(vlog_out, "[%d]", bit);
            emit_tchk_condition(ivl_setuphold_data_condition(check),
                                ivl_setuphold_data_condition_kind(check));
            fprintf(vlog_out, ", %.17e, %.17e", ivl_setuphold_setup_limit(check),
                    ivl_setuphold_hold_limit(check));
            emit_timing_outputs(notifier, ivl_setuphold_timestamp_gate(check),
                                ivl_setuphold_timecheck_gate(check),
                                ivl_setuphold_delayed_reference(check),
                                ivl_setuphold_delayed_data(check));
            fprintf(vlog_out, ");\n");
      }
}

/*
 * The path delay information from the specify block is attached to the
 * output ports.
 */
static void emit_specify(ivl_scope_t scope)
{
      unsigned word, idx, count = ivl_scope_ports(scope);
      unsigned need_specify = 0;
      if (has_timing_checks(scope)) {
            fprintf(vlog_out, "\n%*cspecify\n", indent, ' ');
            need_specify = 1;
            indent += indent_incr;
            emit_width_checks(scope);
            emit_period_checks(scope);
            emit_setup_checks(scope);
            emit_hold_checks(scope);
            emit_recovery_checks(scope);
            emit_removal_checks(scope);
            emit_recrem_checks(scope);
            emit_setuphold_checks(scope);
      }
      for (idx = 0; idx < count; idx += 1) {
	    ivl_nexus_t nex = ivl_scope_mod_port(scope, idx);
	    ivl_signal_t port = get_port_from_nexus(scope, nex, &word);
// HERE: Do we need to use word? See emit_module_port_def().
	    assert(port);
	    if (ivl_signal_npath(port)) {
		  if (! need_specify) {
			fprintf(vlog_out, "\n%*cspecify\n", indent, ' ');
			need_specify = 1;
			indent += indent_incr;
		  }
		  emit_specify_paths(scope, port);
	    }
      }
      if (need_specify) {
	    indent -= indent_incr;
	    fprintf(vlog_out, "%*cendspecify\n", indent, ' ');
      }
}

/*
 * Look for a disable in the statement (function body) for this scope.
 */
static unsigned has_func_disable(ivl_scope_t scope, ivl_statement_t stmt)
{
      unsigned idx, count, rtn = 0;
	/* If there is a statement then look to see if it is or has a
	 * disable for this function scope. */
      if (! stmt) return 0;
      assert(ivl_scope_type(scope) == IVL_SCT_FUNCTION);
      switch (ivl_statement_type(stmt)) {
	  /* These are not allowed in a function. */
	case IVL_ST_ASSIGN_NB:
	case IVL_ST_DELAY:
	case IVL_ST_DELAYX:
	case IVL_ST_FORK:
	case IVL_ST_FORK_JOIN_ANY:
	case IVL_ST_FORK_JOIN_NONE:
	case IVL_ST_WAIT:
	    assert(0);
	    break;
	  /* These are allowed in a function and cannot have a disable. */
	case IVL_ST_NOOP:
	case IVL_ST_ALLOC:
	case IVL_ST_ASSIGN:
        case IVL_ST_BREAK:
	case IVL_ST_CASSIGN:
        case IVL_ST_CONTINUE:
	case IVL_ST_DEASSIGN:
	case IVL_ST_FORCE:
	case IVL_ST_FREE:
	case IVL_ST_RELEASE:
	case IVL_ST_STASK:
	case IVL_ST_UTASK: // this will be generated for a SV void function
	case IVL_ST_TRIGGER:
	case IVL_ST_NB_TRIGGER:
	    break;
	  /* Look for a disable in each block statement. */
	case IVL_ST_BLOCK:
	    count = ivl_stmt_block_count(stmt);
	    for (idx = 0; (idx < count) && ! rtn; idx += 1) {
		  rtn |= has_func_disable(scope,
		                          ivl_stmt_block_stmt(stmt, idx));
	    }
	    break;
	  /* Look for a disable in each case branch. */
	case IVL_ST_CASE:
	case IVL_ST_CASER:
	case IVL_ST_CASEX:
	case IVL_ST_CASEZ:
	    count = ivl_stmt_case_count(stmt);
	    for (idx = 0; (idx < count) && ! rtn; idx += 1) {
		  rtn |= has_func_disable(scope,
		                          ivl_stmt_case_stmt(stmt, idx));
	    }
	    break;
	  /* Either the true or false clause may have a disable. */
	case IVL_ST_CONDIT:
	    rtn = has_func_disable(scope, ivl_stmt_cond_true(stmt));
	    if (! rtn) {
		  rtn = has_func_disable(scope, ivl_stmt_cond_false(stmt));
	    }
	    break;
	  /* These have a single sub-statement so look for a disable there. */
	case IVL_ST_DO_WHILE:
	case IVL_ST_FOREVER:
        case IVL_ST_FORLOOP:
	case IVL_ST_REPEAT:
	case IVL_ST_WHILE:
	    rtn = has_func_disable(scope, ivl_stmt_sub_stmt(stmt));
	    break;
	  /* The function has a disable if the disable scope matches the
	   * function scope. */
	case IVL_ST_DISABLE:
	    rtn = scope == ivl_stmt_call(stmt);
	    break;
	default:
	    fprintf(stderr, "%s:%u: vlog95 error: Unknown statement type (%d) "
	                    "in function disable check.\n",
	                    ivl_stmt_file(stmt),
	                    ivl_stmt_lineno(stmt),
	                    (int)ivl_statement_type(stmt));

	    vlog_errors += 1;
	    break;
      }
      return rtn;
}

/*
 * This is the block name used when a SystemVerilog return is used in a
 * function and the body does not already have an enclosing named block.
 * This is needed since the actual function cannot be disabled.
 */
static char *get_func_return_name(ivl_scope_t scope)
{
      const char *name_func = ivl_scope_basename(scope);
      const char *name_head = "_ivl_";
      const char *name_tail = "_return";
      char *name_return;
      name_return = (char *)malloc(strlen(name_head) +
                                   strlen(name_func) +
                                   strlen(name_tail) + 1);
      name_return[0] = 0;
      (void) strcpy(name_return, name_head);
      (void) strcat(name_return, name_func);
      (void) strcat(name_return, name_tail);
      return name_return;
}

/*
 * This search method may be slow for a large structural design with a
 * large number of gate types. That's not what this converter was built
 * for so this is probably OK. If this becomes an issue then we need a
 * better method/data structure.
 */
static const char **scopes_emitted = 0;
static unsigned num_scopes_emitted = 0;

static unsigned scope_has_been_emitted(ivl_scope_t scope)
{
      unsigned idx;
      for (idx = 0; idx < num_scopes_emitted; idx += 1) {
	    if (! strcmp(ivl_scope_tname(scope), scopes_emitted[idx])) return 1;
      }
      return 0;
}

static void add_scope_to_list(ivl_scope_t scope)
{
      num_scopes_emitted += 1;
      scopes_emitted = realloc(scopes_emitted, num_scopes_emitted *
                                               sizeof(char *));
      scopes_emitted[num_scopes_emitted-1] = ivl_scope_tname(scope);
}

void free_emitted_scope_list(void)
{
      for (unsigned idx = 0; idx < MODULE_NAME_BUCKETS; idx += 1) {
            while (module_names[idx]) {
                  struct module_name *cur = module_names[idx];
                  module_names[idx] = cur->next;
                  free(cur);
            }
      }
      names_reserved = false;
      free(scopes_emitted);
      scopes_emitted = 0;
      num_scopes_emitted = 0;
      while (buffers) {
            struct buffer_type *next = buffers->next;
            free(buffers);
            buffers = next;
      }
}

/*
 * A list of module scopes that need to have their definition emitted when
 * the current root scope (module) is finished is kept here.
 */
static ivl_scope_t *scopes_to_emit = 0;
static unsigned num_scopes_to_emit = 0;
static unsigned emitting_scopes = 0;

int emit_scope(ivl_scope_t scope, const ivl_scope_t parent)
{
      char *package_name = 0;
      ivl_scope_type_t sc_type = ivl_scope_type(scope);
      unsigned is_auto = ivl_scope_is_auto(scope);
      unsigned idx;

	/* Output the scope definition. */
      switch (sc_type) {
	case IVL_SCT_MODULE:
	    assert(!is_auto);
	      /* This is an instantiation. */
	    if (parent) {
		  assert(indent != 0);
		    /* Parameters or caller-specific aliases can require
		     * an instance-specific module definition. */
		  fprintf(vlog_out, "\n%*c", indent, ' ');
		  emit_mangled_name(scope, false);
		  fprintf(vlog_out, " ");
		  emit_id(ivl_scope_basename(scope));
		  fprintf(vlog_out, "(");
		  emit_module_call_expressions(scope);
		  fprintf(vlog_out, ");");
		  emit_scope_file_line(scope);
		  fprintf(vlog_out, "\n");
		  num_scopes_to_emit += 1;
		  scopes_to_emit = realloc(scopes_to_emit, num_scopes_to_emit *
		                                           sizeof(ivl_scope_t));
		  scopes_to_emit[num_scopes_to_emit-1] = scope;
		  return 0;
	    }
	    assert(indent == 0);
	      /* Set the time scale for this scope. */
	    fprintf(vlog_out, "\n`timescale %s/%s\n",
	                      get_time_const(ivl_scope_time_units(scope)),
	                      get_time_const(ivl_scope_time_precision(scope)));
	    if (ivl_scope_is_cell(scope)) {
		  fprintf(vlog_out, "`celldefine\n");
	    }
	    fprintf(vlog_out, "/* This module was originally defined in "
	                      "file %s at line %u. */\n",
	                      ivl_scope_def_file(scope),
	                      ivl_scope_def_lineno(scope));
	    fprintf(vlog_out, "module ");
	    emit_mangled_name(scope, !emitting_scopes);
	    emit_module_ports(scope);
	    break;
	case IVL_SCT_FUNCTION:
	      /* Root scope functions have already been emitted. */
	    if (! parent) return 0;
	    assert(indent != 0);
	    fprintf(vlog_out, "\n%*cfunction", indent, ' ');
	    if (ivl_scope_ports(scope) < 1) {
		  fprintf(stderr, "%s:%u: vlog95 error: Function (%s) has "
		                  "no return value.\n",
		                  ivl_scope_file(scope),
		                  ivl_scope_lineno(scope),
		                  ivl_scope_tname(scope));
		  vlog_errors += 1;
	    }
	      /* The function return information is the zero port. */
	    emit_func_return(ivl_scope_port(scope, 0));
	    fprintf(vlog_out, " ");
	    emit_id(ivl_scope_tname(scope));
	    if (is_auto) {
		  fprintf(stderr, "%s:%u: vlog95 error: Automatic functions "
	                    "(%s) are not supported.\n", ivl_scope_file(scope),
	                    ivl_scope_lineno(scope), ivl_scope_tname(scope));
		  vlog_errors += 1;
	    }
	    break;
	case IVL_SCT_TASK:
	      /* Root scope tasks have already been emitted. */
	    if (! parent) return 0;
	    assert(indent != 0);
	    fprintf(vlog_out, "\n%*ctask ", indent, ' ');
	    emit_id(ivl_scope_tname(scope));
	    if (is_auto) {
		  fprintf(stderr, "%s:%u: vlog95 error: Automatic tasks "
	                    "(%s) are not supported.\n", ivl_scope_file(scope),
	                    ivl_scope_lineno(scope), ivl_scope_tname(scope));
		  vlog_errors += 1;
	    }
	    break;
	case IVL_SCT_BEGIN:
	case IVL_SCT_FORK:
	    assert(indent != 0);
	    emit_named_block_scope(scope);
	    return 0; /* A named begin/fork is handled in line. */
	case IVL_SCT_GENERATE:
	    fprintf(stderr, "%s:%u: vlog95 sorry: generate scopes are not "
	                    "currently translated \"%s\".\n",
	                    ivl_scope_file(scope),
	                    ivl_scope_lineno(scope),
	                    ivl_scope_tname(scope));
	    vlog_errors += 1;
	    return 0;
	case IVL_SCT_PACKAGE:
	    assert(indent == 0);
	    assert(! parent);
	      /* Set the time scale for this scope. */
	    fprintf(vlog_out, "\n`timescale %s/%s\n",
	                      get_time_const(ivl_scope_time_units(scope)),
	                      get_time_const(ivl_scope_time_precision(scope)));
	      /* Emit a package as a module with a special name. */
	    fprintf(vlog_out, "/* This package (module) was originally "
	                      "defined in file %s at line %u. */\n",
	                      ivl_scope_def_file(scope),
	                      ivl_scope_def_lineno(scope));
	    fprintf(vlog_out, "module ");
	    package_name = get_package_name(scope);
	    emit_id(package_name);
	    break;
	case IVL_SCT_CLASS:
	    fprintf(stderr, "%s:%u: vlog95 sorry: class scopes are not "
	                    "currently translated \"%s\".\n",
	                    ivl_scope_file(scope),
	                    ivl_scope_lineno(scope),
	                    ivl_scope_tname(scope));
	    vlog_errors += 1;
	    return 0;
	default:
	    fprintf(stderr, "%s:%u: vlog95 error: Unsupported scope type "
	                    "(%d) named: %s.\n", ivl_scope_file(scope),
	                    ivl_scope_lineno(scope), sc_type,
	                    ivl_scope_tname(scope));
	    vlog_errors += 1;
	    return 0;
      }
      fprintf(vlog_out, ";");
      emit_scope_file_line(scope);
      fprintf(vlog_out, "\n");
      indent += indent_incr;

	/* Output the scope ports for this scope. */
      if (sc_type == IVL_SCT_MODULE) {
	    emit_module_port_defs(scope);
      } else {
	    emit_task_func_port_defs(scope);
      }

      emit_scope_variables(scope);

      if (sc_type == IVL_SCT_MODULE) {
	    unsigned count = ivl_scope_lpms(scope);
	      /* Output the LPM devices. */
	    for (idx = 0; idx < count; idx += 1) {
		  emit_lpm(scope, ivl_scope_lpm(scope, idx));
	    }

	      /* Output any logic devices. */
	    count = ivl_scope_logs(scope);
	    for (idx = 0; idx < count; idx += 1) {
		  emit_logic(scope, ivl_scope_log(scope, idx));
	    }

	      /* Output any switch (logic) devices. */
	    count = ivl_scope_switches(scope);
	    for (idx = 0; idx < count; idx += 1) {
		  ivl_switch_t sw = ivl_scope_switch(scope, idx);
                  if (!inout_part_wire(scope, sw)) emit_tran(scope, sw);
	    }
      }

      if (sc_type == IVL_SCT_MODULE || sc_type == IVL_SCT_PACKAGE) {
	      /* Output any initial blocks for tasks or functions or named
	       * blocks defined in this module. Used to initialize local
	       * variables. */
	    ivl_scope_children(scope, (ivl_scope_f*) emit_tfb_process, scope);

	      /* Output the initial/always blocks for this module. */
	    ivl_design_process(design, (ivl_process_f)find_process, scope);
      }

	/* Output the function body. */
      if (sc_type == IVL_SCT_FUNCTION) {
	    ivl_statement_t body = ivl_scope_def(scope);
	    assert(func_rtn_name == 0);
	      /* If the function disables itself then that is really a
	       * SystemVerilog return statement in disguise. A toplevel
	       * named begin is needed to make this work in standard Verilog
	       * so add one if it is needed. */
	    if (ivl_statement_type(body) == IVL_ST_BLOCK) {
		  ivl_scope_t blk_scope = ivl_stmt_block_scope(body);
		  if (blk_scope) {
			func_rtn_name = ivl_scope_basename(blk_scope);
			emit_stmt(scope, body);
			func_rtn_name = 0;
		  } else if (has_func_disable(scope, body)) {
			char *name_return = get_func_return_name(scope);
			unsigned count = ivl_stmt_block_count(body);
			fprintf(vlog_out, "%*cbegin: %s\n", indent, ' ',
			                  name_return);
			indent += indent_incr;
			func_rtn_name = name_return;
			for (idx = 0; idx < count; idx += 1) {
			      emit_stmt(scope, ivl_stmt_block_stmt(body, idx));
			}
			func_rtn_name = 0;
			indent -= indent_incr;
			fprintf(vlog_out, "%*cend /* %s */\n", indent, ' ',
			                  name_return);
			free(name_return);
		  } else emit_stmt(scope, body);
	      /* A non-block statement may need a named block for a return. */
	    } else if (has_func_disable(scope, body)) {
		  char *name_return = get_func_return_name(scope);
		  fprintf(vlog_out, "%*cbegin: %s\n", indent, ' ',
		                     name_return);
		  indent += indent_incr;
		  func_rtn_name = name_return;
		  emit_stmt(scope, body);
		  func_rtn_name = 0;
		  indent -= indent_incr;
		  fprintf(vlog_out, "%*cend /* %s */\n", indent, ' ',
		                    name_return);
		  free(name_return);
	    } else emit_stmt(scope, body);
      }
	/* Output the task body. */
      if (sc_type == IVL_SCT_TASK) emit_stmt(scope, ivl_scope_def(scope));

	/* Print any sub-scopes. */
      ivl_scope_children(scope, (ivl_scope_f*) emit_scope, scope);
      if (buffers && sc_type == IVL_SCT_MODULE && !emitting_scopes)
            emit_buffer_overrides(scope, scope);

	/* And finally print a specify block when needed. */
      if (sc_type == IVL_SCT_MODULE) emit_specify(scope);

	/* Output the scope ending. */
      assert(indent >= indent_incr);
      indent -= indent_incr;
      switch (sc_type) {
	case IVL_SCT_MODULE:
	    assert(indent == 0);
	    fprintf(vlog_out, "endmodule  /* ");
	    emit_mangled_name(scope, !parent && !emitting_scopes);
	    fprintf(vlog_out, " */\n");
	    if (ivl_scope_is_cell(scope)) {
		  fprintf(vlog_out, "`endcelldefine\n");
	    }
	      /* If this is a root scope then emit any saved instance scopes.
	       * Save any scope that does not have parameters/a mangled name
	       * to a list so we don't print duplicate module definitions. */
	    if (!emitting_scopes) {
		  emitting_scopes = 1;
		  for (idx =0; idx < num_scopes_to_emit; idx += 1) {
			ivl_scope_t scope_to_emit = scopes_to_emit[idx];
			if (scope_is_unique(scope_to_emit) &&
                            scope_has_been_emitted(scope_to_emit)) continue;
			(void) emit_scope(scope_to_emit, 0);
			  /* If we used a mangled name then the instance is
			   * unique so don't add it to the list. */
			if (!scope_is_unique(scope_to_emit)) continue;
			add_scope_to_list(scope_to_emit);
		  }
		  free(scopes_to_emit);
		  scopes_to_emit = 0;
		  num_scopes_to_emit = 0;
		  emitting_scopes = 0;
	    }
	    break;
	case IVL_SCT_FUNCTION:
	    fprintf(vlog_out, "%*cendfunction  /* %s */\n", indent, ' ',
	                      ivl_scope_tname(scope));
	    break;
	case IVL_SCT_TASK:
	    fprintf(vlog_out, "%*cendtask  /* %s */\n", indent, ' ',
	                      ivl_scope_tname(scope));
	    break;
	case IVL_SCT_PACKAGE:
	    fprintf(vlog_out, "endmodule  /* ");
	    emit_id(package_name);
	    free(package_name);
	    fprintf(vlog_out, " */\n");
	    break;
	default:
	    assert(0);
	    break;
      }
      return 0;
}

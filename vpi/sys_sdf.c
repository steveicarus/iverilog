/*
 * Copyright (c) 2007-2026 Stephen Williams (steve@icarus.com)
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

# include  "sys_priv.h"
# include  "sdf_priv.h"
# include  <math.h>
# include  <limits.h>
# include  <stdlib.h>
# include  <string.h>
# include  <assert.h>
# include  "ivl_alloc.h"

/*
 * These are static context
 */

int sdf_flag_warning = 0;
int sdf_flag_inform = 0;
int sdf_min_typ_max;

  /* Scope of the $sdf_annotate call. Annotation starts here. */
static vpiHandle sdf_scope;
static vpiHandle sdf_callh = 0;
  /* The cell in process. */
static vpiHandle sdf_cur_cell;
static vpiHandle*wildcard_cells;
static size_t wildcard_count, wildcard_capacity;
static enum {
      SDF_NO_INSTANCE,
      SDF_SINGLE_INSTANCE,
      SDF_WILDCARD_INSTANCE
} instance_kind;
/* New timing checks require the selected instance to match the SDF CELLTYPE. Keep
   existing annotation kinds' historical mismatch behavior unchanged. */
static int sdf_cur_cell_type_matches;

static void collect_wildcard_cells(vpiHandle scope, const char*celltype)
{
      int type = vpi_get(vpiType, scope);
      if (type == vpiModule && !strcmp(celltype, vpi_get_str(vpiDefName, scope))) {
            if (wildcard_count == wildcard_capacity) {
                  wildcard_capacity = wildcard_capacity ? 2 * wildcard_capacity : 8;
                  wildcard_cells = realloc(wildcard_cells, wildcard_capacity * sizeof *wildcard_cells);
            }
            wildcard_cells[wildcard_count++] = scope;
      }
      vpiHandle scopes = vpi_iterate(vpiInternalScope, scope);
      if (!scopes) return;
      vpiHandle child;
      while ((child = vpi_scan(scopes))) {
            int child_type = vpi_get(vpiType, child);
            if (child_type == vpiModule || child_type == vpiGenScope)
                  collect_wildcard_cells(child, celltype);
      }
}

/* A malformed INSTANCE has no targets. A legal empty INSTANCE selects
   the annotation scope. A wildcard selects all matching definitions. */
static bool select_record_target(size_t index)
{
      if (instance_kind == SDF_NO_INSTANCE) return false;
      if (instance_kind == SDF_SINGLE_INSTANCE) return index == 0;
      if (index >= wildcard_count) return false;
      sdf_cur_cell = wildcard_cells[index];
      return true;
}

static double sdf_timescale;
static double sdf_timescale_fs;

void sdf_set_timescale(double mult, double base)
{
      sdf_timescale = mult * base;
      /* Each unit from s to fs is a whole number of femtoseconds. */
      sdf_timescale_fs = mult * round(base * 1.0e15);
}

/* SDF delay values are expressed in the SDF file's own timescale, but
   vpi_put_delays() with vpiScaledRealTime interprets them in the time units
   of the module that contains the annotated object, so convert between the
   two. IOPATH uses the CELL being processed; INTERCONNECT uses the module
   containing its destination port. Neither need have the same `timescale
   as the scope passed to $sdf_annotate. */
static double sdf_delay_scale(vpiHandle scope)
{
      if (scope == 0) scope = sdf_scope;
      int unit = vpi_get(vpiTimeUnit, scope);
      return sdf_timescale / pow(10.0, (double)unit);
}

/* IOPATH and timing checks round to local ticks. INTERCONNECT retains
   the real delay for subsequent increments, so leave it unadjusted. */
static double sdf_delay_value(double value, vpiHandle scope)
{
      if (scope == 0) scope = sdf_scope;
      double delay = value * sdf_delay_scale(scope);
      int precision = vpi_get(vpiTimePrecision, scope);
      double scale = pow(10.0, vpi_get(vpiTimeUnit, scope) - precision);
      double ticks = fabs(delay) * scale;
      double half = floor(ticks) + 0.5;
      if (ticks >= half || sdf_timescale_fs <= 0.0) return delay;

      /* Only correct a half tick that converts back to the input value.
         Below 2^52 fs even half-femtosecond steps are exact in binary64. */
      double fs = half * pow(10.0, precision + 15);
      if (fs >= 0x1p52 || fs / sdf_timescale_fs != fabs(value)) return delay;

      /* Conversion back to module units can itself fall below the tie. */
      double real = half / scale;
      if (real * scale < half) real = nextafter(real, INFINITY);
      return copysign(real, value);
}

/* Round a delay in module units to the local precision, then scale it
   to simulation ticks. A null result only checks the range. */
static bool sdf_effective_delay_ticks(double value, vpiHandle scope, s_vpi_time *result)
{
      if (!isfinite(value)) return false;
      if (value < 0.0) value = 0.0;
      int precision = vpi_get(vpiTimePrecision, scope);
      int shift = vpi_get(vpiTimeUnit, scope) - precision;
      double rounded = value * pow(10.0, shift) + 0.5;
      if (!isfinite(rounded) || rounded >= 18446744073709551616.0)
            return false;
      PLI_UINT64 ticks = (PLI_UINT64)rounded;
      shift = precision - vpi_get(vpiTimePrecision, 0);
      for (int idx = 0; idx < shift; idx += 1) {
            if (ticks > (~(PLI_UINT64)0) / 10) return false;
            ticks *= 10;
      }
      if (result) {
            result->type = vpiSimTime;
            result->high = ticks >> 32;
            result->low = (PLI_UINT32)ticks;
      }
      return true;
}
static char* sdf_fname = NULL;

/* Hierarchy separators have been normalized to dots by the parser. Split
   before decoding escapes so a literal dot remains part of its local name.
   The lexer guarantees that a backslash is followed by a character. */
static char* next_component(char**cursor)
{
      char*name = *cursor;
      char*src = name;
      char*dst = name;
      while (*src && *src != '.') {
	    if (*src == '\\') src += 1;
	    *dst++ = *src++;
      }
      *cursor = *src ? src + 1 : 0;
      *dst = 0;
      return name;
}

static vpiHandle find_scope(vpiHandle scope, const char*name, int type)
{
      vpiHandle idx = vpi_iterate(type, scope);
	/* If this scope has no children of this type, it cannot contain
	 * the requested name. */
      if (idx == 0) return 0;

      vpiHandle cur;
      while ( (cur = vpi_scan(idx)) ) {

	    if ( strcmp(name, vpi_get_str(vpiName,cur)) == 0) {
		  vpi_free_object(idx);
		  return cur;
	    }
      }

      return 0;
}

void sdf_warn_file_line(const int sdf_lineno)
{
      vpi_printf("SDF WARNING: %s:%d: loaded from %s:%d: ",
                 sdf_fname, sdf_lineno,
                 vpi_get_str(vpiFile, sdf_callh),
                 (int)vpi_get(vpiLineNo, sdf_callh));
}

/*
 * These functions are called by the SDF parser during parsing to
 * handling items discovered in the parse.
 */

void sdf_clear_instance(void)
{
      instance_kind = SDF_NO_INSTANCE;
      sdf_cur_cell = NULL;
      sdf_cur_cell_type_matches = 0;
      wildcard_count = 0;
}

void sdf_select_instance(const char*celltype, const char*cellinst, const int sdf_lineno)
{
      sdf_clear_instance();
      if (!cellinst) {
            instance_kind = SDF_WILDCARD_INSTANCE;
            collect_wildcard_cells(sdf_scope, celltype);
            sdf_cur_cell_type_matches = wildcard_count != 0;
            if (!wildcard_count && sdf_flag_warning)
                  vpi_printf("SDF WARNING: %s:%d: No instance of %s in %s.\n",
                             sdf_fname, sdf_lineno, celltype, vpi_get_str(vpiFullName, sdf_scope));
            return;
      }

      instance_kind = SDF_SINGLE_INSTANCE;
	/* First follow the hierarchical parts of the cellinst name to
	   get to the cell that I'm looking for. */
      vpiHandle scope = sdf_scope;
      char*buffer = strdup(cellinst);
      char*cursor = cellinst[0] ? buffer : 0;
      const char*src = cellinst;
      while (cursor) {
	    src = next_component(&cursor);
	    vpiHandle tmp_scope = find_scope(scope, src, vpiModule);
	    if (tmp_scope == 0) {
		  vpi_printf("SDF ERROR: %s:%d: Cannot find %s in scope %s.\n",
		             sdf_fname, sdf_lineno, src, vpi_get_str(vpiFullName, scope));
		  scope = 0;
		  break;
	    }
	    assert(tmp_scope);
	    scope = tmp_scope;
      }

      sdf_cur_cell = scope;
      if (sdf_cur_cell == 0) {
	    vpi_printf("SDF ERROR: %s:%d: Unable to find %s in scope %s.\n",
	               sdf_fname, sdf_lineno, cellinst, vpi_get_str(vpiFullName, sdf_scope));
	    free(buffer);
	    return;
      }

	/* The scope that matches should be a module. */
      if (vpi_get(vpiType,sdf_cur_cell) != vpiModule) {
	    vpi_printf("SDF ERROR: %s:%d: Scope %s in %s is not a module.\n",
	               sdf_fname, sdf_lineno, src, vpi_get_str(vpiFullName, scope));
      }

	/* The matching scope (a module) should have the expected type. */
      if (strcmp(celltype,vpi_get_str(vpiDefName,sdf_cur_cell)) != 0) {
	    vpi_printf("SDF ERROR: %s:%d: Module %s in %s is not a %s; it is a ",
	               sdf_fname, sdf_lineno, src, vpi_get_str(vpiFullName, scope), celltype);
	    vpi_printf("%s\n", vpi_get_str(vpiDefName, sdf_cur_cell));
      } else {
            sdf_cur_cell_type_matches =
                  vpi_get(vpiType, sdf_cur_cell) == vpiModule;
      }
      free(buffer);
}

static const char*edge_str(int vpi_edge)
{
      if (vpi_edge == vpiNoEdge)
	    return "";
      if (vpi_edge == vpiPosedge)
	    return "posedge ";
      if (vpi_edge == vpiNegedge)
	    return "negedge ";
      return "edge.. ";
}

static vpiHandle get_port_handle(char* port_name, const int sdf_lineno)
{
      vpiHandle scope = sdf_cur_cell;
      if (!scope) return 0;
      char*cursor = port_name;
      char*token = next_component(&cursor);

	// Resolve exact local scope names without parsing literal dots again.
      while (cursor) {
	    scope = find_scope(scope, token, vpiInternalScope);
	    if (!scope) {
		  vpi_printf("SDF ERROR: %s:%d: Submodule %s in port path not found!\n", sdf_fname, sdf_lineno, token);
		  return 0;
	    }
	    token = next_component(&cursor);
      }

	// Iterate over ports
      vpiHandle port_i = vpi_iterate(vpiPort, scope) ;
      vpiHandle port;
      vpiHandle port_handle = NULL;

      if (!port_i) return 0;

      while ((port=vpi_scan(port_i)) != NULL) {
	    const char *port_name_ = vpi_get_str(vpiName, port) ;

	    if (strcmp(port_name_, token) == 0) {
		  if (port_handle != NULL) {
			if (sdf_flag_warning) vpi_printf("SDF WARNING: %s:%d: Found multiple matching ports for %s !\n", sdf_fname, sdf_lineno, token);
		  }
		  port_handle = port;
	    }
      }

      return port_handle;
}


/* Expand the increment, not the sum with the existing delays. In particular,
 * min(old_a + inc_a, old_b + inc_b) is not old_x + min(inc_a, inc_b).
 * A derived increment needs both operands; a null operand supplies no data,
 * so leave that transition unchanged rather than treating null as zero.
 */
static bool expand_interconnect_increment(const struct sdf_delval_list_s*in,
                                         struct sdf_delval_list_s*out,
                                         const int sdf_lineno)
{
      static const unsigned map1[6] = {0, 0, 0, 0, 0, 0};
      static const unsigned map2[6] = {0, 1, 0, 0, 1, 1};
      static const unsigned map3[6] = {0, 1, 2, 0, 2, 1};
      static const unsigned map6[6] = {0, 1, 2, 3, 4, 5};
      /* 0X, X1, 1X, X0, XZ, ZX from the six non-X transitions. */
      static const unsigned left[6] = {0, 0, 1, 1, 2, 3};
      static const unsigned right[6] = {2, 3, 4, 5, 4, 5};
      static const bool use_max[6] = {false, true, false, true, true, false};
      const unsigned*map = 0;

      switch (in->count) {
          case 1: map = map1; break;
          case 2: map = map2; break;
          case 3: map = map3; break;
          case 6: map = map6; break;
          case 12: *out = *in; return true;
          default:
            vpi_printf("SDF ERROR: %s:%d: INCREMENT INTERCONNECT with %d delay "
                       "value(s) is not supported; delays unchanged.\n",
                       sdf_fname, sdf_lineno, in->count);
            return false;
      }
      out->count = 12;
      for (unsigned idx = 0; idx < 6; idx += 1)
            out->val[idx] = in->val[map[idx]];
      for (unsigned idx = 0; idx < 6; idx += 1) {
            struct sdf_delay_s a = out->val[left[idx]];
            struct sdf_delay_s b = out->val[right[idx]];
            struct sdf_delay_s*value = &out->val[6 + idx];
            value->defined = a.defined && b.defined;
            value->value = 0.0;
            if (value->defined)
                  value->value = use_max[idx] ? fmax(a.value, b.value)
                                             : fmin(a.value, b.value);
      }
      return true;
}

static vpiHandle selected_interconnect_bit(vpiHandle port, struct interconnect_port_s endpoint,
                                           const int sdf_lineno)
{
      if (!endpoint.has_index) return port;
      vpiHandle bit = endpoint.index <= INT_MAX
                    ? vpi_handle_by_index(port, (int)endpoint.index) : 0;
      if (!bit)
            vpi_printf("SDF ERROR: %s:%d: INTERCONNECT port %s has no bit [%lu].\n",
                       sdf_fname, sdf_lineno, endpoint.name, endpoint.index);
      return bit;
}

static bool sdf_fill_interconnect(vpiHandle scope, s_vpi_time *values,
                                  const struct sdf_delval_list_s *list,
                                  bool increment, int lineno)
{
      double scale = sdf_delay_scale(scope);
      for (int idx = 0; idx < list->count; ++idx) {
            values[idx].type = vpiScaledRealTime;
            if (!list->val[idx].defined) continue;

            double value = list->val[idx].value * scale;
            if (increment) value += values[idx].real;
            if (sdf_flag_inform)
                  vpi_printf("SDF INFO: %s:%d: Putting delay: %f for index %d\n",
                             sdf_fname, lineno, value, idx);
            if (increment && !sdf_effective_delay_ticks(value, scope, NULL)) {
                  vpi_printf("SDF WARNING: %s:%d: INTERCONNECT increment "
                             "is outside the simulation time range; delays unchanged.\n",
                             sdf_fname, lineno);
                  return false;
            }
            values[idx].real = value;
      }
      return true;
}

/* For a vector read/modify/write, read each matching receiver bit. A word
 * read cannot express different retained values. Stage every new value so
 * one out-of-range increment cannot partially update the receiving port. */
static bool sdf_update_interconnect_bits(vpiHandle path, vpiHandle src, vpiHandle dst,
                                         vpiHandle scope, const s_vpi_delay *layout,
                                         const struct sdf_delval_list_s *list,
                                         bool increment, int lineno)
{
      struct bit_update {
            vpiHandle path;
            s_vpi_time values[12];
      };
      unsigned width = vpi_get(vpiSize, dst);
      struct bit_update *bits = calloc(width, sizeof *bits);
      if (!bits) {
            vpi_printf("SDF ERROR: %s:%d: Cannot allocate INTERCONNECT bit delays.\n",
                       sdf_fname, lineno);
            return true;
      }
      vpiHandle src_bits = vpi_iterate(vpiBit, src);
      vpiHandle dst_bits = vpi_iterate(vpiBit, dst);
      bool handled = false;
      bool uniform = true;
      s_vpi_delay delays = *layout;
      for (unsigned idx = 0; idx < width; ++idx) {
            vpiHandle a = src_bits ? vpi_scan(src_bits) : NULL;
            vpiHandle b = dst_bits ? vpi_scan(dst_bits) : NULL;
            if (!a) src_bits = NULL;
            if (!b) dst_bits = NULL;
            bits[idx].path = a && b ? vpi_handle_multi(vpiInterModPath, a, b) : NULL;
            if (!bits[idx].path) goto done;
      }
      handled = true;
      for (unsigned idx = 0; idx < width; ++idx) {
            delays.da = bits[idx].values;
            vpi_get_delays(bits[idx].path, &delays);
            if (!sdf_fill_interconnect(scope, delays.da, list, increment, lineno))
                  goto done;
            for (int slot = 0; slot < list->count; ++slot)
                  if (delays.da[slot].real != bits[0].values[slot].real) uniform = false;
      }
      if (uniform) {
            delays.da = bits[0].values;
            vpi_put_delays(path, &delays);
      } else {
            for (unsigned idx = 0; idx < width; ++idx) {
                  delays.da = bits[idx].values;
                  vpi_put_delays(bits[idx].path, &delays);
            }
      }
done:
      if (src_bits) vpi_free_object(src_bits);
      if (dst_bits) vpi_free_object(dst_bits);
      free(bits);
      return handled;
}

static void sdf_interconnect_delays_cell(struct interconnect_port_s port1, struct interconnect_port_s port2,
                             const struct sdf_delval_list_s*delval_list,
                             bool increment,
                             const int sdf_lineno)
{
      struct sdf_delval_list_s expanded;
      bool any_defined = true;
      if (increment) {
            any_defined = false;
            if (!expand_interconnect_increment(delval_list, &expanded, sdf_lineno))
                  return;
            for (int idx = 0; idx < expanded.count; idx += 1)
                  any_defined = any_defined || expanded.val[idx].defined;
            delval_list = &expanded;
      }


	// Get handles for both ports
      char*name1 = strdup(port1.name);
      char*name2 = strdup(port2.name);
      vpiHandle port1_handle = get_port_handle(name1, sdf_lineno);
      vpiHandle port2_handle = get_port_handle(name2, sdf_lineno);
      free(name1);
      free(name2);
      if (!port1_handle || !port2_handle) {
	    vpi_printf("SDF ERROR: %s:%d: Could not find handles for both ports!\n", sdf_fname, sdf_lineno);
	    return;
      }

      port1_handle = selected_interconnect_bit(port1_handle, port1, sdf_lineno);
      port2_handle = selected_interconnect_bit(port2_handle, port2, sdf_lineno);
      if (!port1_handle || !port2_handle) return;

      /* Keep endpoint/index validation even when there is nothing to update.
       * Do not create or rewrite a delay object for an all-null increment. */
      if (!any_defined) return;

      vpiHandle path = vpi_handle_multi(vpiInterModPath, port1_handle, port2_handle);
      if (!path) {
            vpi_printf("SDF ERROR: %s:%d: Could not find intermodpath!\n", sdf_fname, sdf_lineno);
            return;
      }
      if (sdf_flag_inform)
            vpi_printf("SDF INFO: %s:%d: Created a vpiInterModPath\n", sdf_fname, sdf_lineno);

      vpiHandle scope = vpi_handle(vpiScope, path);
      s_vpi_time values[12] = {{0}};
      s_vpi_delay delays = {0};
      delays.da = values;
      delays.no_of_delays = delval_list->count;
      delays.time_type = vpiScaledRealTime;

      bool needs_old = increment;
      for (int idx = 0; idx < delval_list->count; ++idx)
            if (!delval_list->val[idx].defined) needs_old = true;
      if (needs_old) {
            if (!port1.has_index && !port2.has_index &&
                vpi_get(vpiSize, port2_handle) > 1 &&
                vpi_get(vpiSize, port1_handle) == vpi_get(vpiSize, port2_handle) &&
                sdf_update_interconnect_bits(path, port1_handle, port2_handle, scope, &delays,
                                             delval_list, increment, sdf_lineno)) return;
            /* A vector without individual paths can still be a single
             * representable delay object. Preserve its existing fields. */
            values[0].real = NAN;
            vpi_get_delays(path, &delays);
            if (!isfinite(values[0].real)) {
                  vpi_printf("SDF ERROR: %s:%d: Cannot read INTERCONNECT; delays unchanged.\n",
                             sdf_fname, sdf_lineno);
                  return;
            }
      }
      if (sdf_fill_interconnect(scope, values, delval_list, increment, sdf_lineno))
            vpi_put_delays(path, &delays);
}

void sdf_interconnect_delays(struct interconnect_port_s port1, struct interconnect_port_s port2,
                             const struct sdf_delval_list_s*delval_list,
                             bool increment,
                             const int sdf_lineno)
{
      for (size_t idx = 0; select_record_target(idx); idx += 1)
            sdf_interconnect_delays_cell(port1, port2, delval_list, increment, sdf_lineno);
}

static bool path_terminal_matches(struct sdf_path_port port, vpiHandle expr)
{
      if (!expr) return false;
      int type = vpi_get(vpiType, expr);
      bool is_bit = type == vpiNetBit || type == vpiRegBit;
      if (port.selected != is_bit) return false;
      if (is_bit) {
            if (vpi_get(vpiIndex, expr) != port.index) return false;
            expr = vpi_handle(vpiParent, expr);
      }
      const char*name = expr ? vpi_get_str(vpiName, expr) : 0;
      return name && strcmp(port.name, name) == 0;
}

/* Add the declared bit to diagnostics only for indexed terminals. */
static const char* path_index_suffix(struct sdf_path_port port, char buf[32])
{
      if (!port.selected) return "";
      snprintf(buf, 32, "[%d]", port.index);
      return buf;
}

static void sdf_cond_iopath_delays_cell(const char*key, bool ifnone, struct sdf_path_port src, struct sdf_path_port dst,
                       const struct sdf_delval_list_s*delval_list,
                       const int sdf_lineno)
{
      vpiHandle iter, path;
      int match_count = 0;

      if (sdf_cur_cell == 0)
	    return;

      iter = vpi_iterate(vpiModPath, sdf_cur_cell);

	/* Search for the modpath that matches the IOPATH by looking
	   for the modpath that uses the same ports as the ports that
	   the parser has found. */
      if (iter) while ( (path = vpi_scan(iter)) ) {
	    s_vpi_delay delays;
	    struct t_vpi_time delay_vals[12];
	    bool has_value = false;
	    int idx;

	    vpiHandle path_t_in = vpi_handle(vpiModPathIn,path);
	    vpiHandle path_t_out = vpi_handle(vpiModPathOut,path);

	    vpiHandle path_in = vpi_handle(vpiExpr,path_t_in);
	    vpiHandle path_out = vpi_handle(vpiExpr,path_t_out);

	    if (!path_terminal_matches(src, path_in))
		  continue;
	      /* The edge type must match too. But note that if this
	         IOPATH has no edge, then it matches with all edges of
	         the modpath object. */
/* --> Is this correct in the context of the 10, 01, etc. edges? */
	    if (src.edge != vpiNoEdge && vpi_get(vpiEdge,path_t_in) != src.edge)
		  continue;

	      /* If the dst name doesn't match, go on. */
	    if (!path_terminal_matches(dst, path_out))
		  continue;

            /* A COND names the original source condition, independently of
               its current value. Never fall back to an endpoint-only match. */
            if (ifnone && !vpi_get(vpiModPathHasIfNone, path)) continue;
            if (key) {
                  const char*condition = vpi_get_str(_vpiModPathCondition, path);
                  if (!condition || strcmp(key, condition) != 0) continue;
            }

	      /* Ah, this must be a match! */
	    delays.da = delay_vals;
	    delays.no_of_delays = delval_list->count;
	    delays.time_type = vpiSimTime;
	    delays.mtm_flag = 0;
	    delays.append_flag = 0;
	    delays.pulsere_flag = 0;
	    vpi_get_delays(path, &delays);

	    /* Omitted fields already contain exact simulation ticks. */
	    for (idx = 0 ; idx < delval_list->count ; idx += 1) {
		  if (!delval_list->val[idx].defined) continue;
		  double value = sdf_delay_value(delval_list->val[idx].value, sdf_cur_cell);
		  if (!sdf_effective_delay_ticks(value, sdf_cur_cell, &delay_vals[idx])) {
			char src_suffix[32], dst_suffix[32];
			vpi_printf("SDF WARNING: %s:%d: IOPATH %s%s -> %s%s in %s is outside "
			           "the simulation time range; delays unchanged.\n",
			           sdf_fname, sdf_lineno, src.name, path_index_suffix(src, src_suffix),
			           dst.name, path_index_suffix(dst, dst_suffix),
			           vpi_get_str(vpiFullName, sdf_cur_cell));
			break;
		  }
		  has_value = true;
	    }

	    /* A short replacement can regenerate X/Z delays even when
	       its rise/fall values are unchanged. */
	    if (has_value && idx == delval_list->count) vpi_put_delays(path, &delays);
	    match_count += 1;
      }

      if (match_count == 0) {
	    char src_suffix[32], dst_suffix[32];
            vpi_printf("SDF ERROR: %s:%d: Unable to match %sModPath %s%s%s -> %s%s in %s\n",
	               sdf_fname, sdf_lineno,
	               ifnone ? "CONDELSE " : "", edge_str(src.edge), src.name, path_index_suffix(src, src_suffix),
	               dst.name, path_index_suffix(dst, dst_suffix),
	               vpi_get_str(vpiFullName, sdf_cur_cell));
      }
}

void sdf_cond_iopath_delays(const char*key, bool ifnone, struct sdf_path_port src, struct sdf_path_port dst,
                       const struct sdf_delval_list_s*delval_list,
                       const int sdf_lineno)
{
      if (instance_kind == SDF_WILDCARD_INSTANCE && sdf_increment) {
            vpi_printf("SDF WARNING: %s:%d: INCREMENT IOPATH is not supported for a wildcard instance.\n",
                       sdf_fname, sdf_lineno);
            return;
      }
      for (size_t idx = 0; select_record_target(idx); idx += 1)
            sdf_cond_iopath_delays_cell(key, ifnone, src, dst, delval_list, sdf_lineno);
}

static void check_command_line_args(void)
{
      struct t_vpi_vlog_info vlog_info;
      int idx;

      static int sdf_command_line_done = 0;
      if (sdf_command_line_done)
	    return;

      vpi_get_vlog_info(&vlog_info);

      for (idx = 0 ;  idx < vlog_info.argc ;  idx += 1) {
	    if (strcmp(vlog_info.argv[idx],"-sdf-warn") == 0) {
		  sdf_flag_warning = 1;

	    } else if (strcmp(vlog_info.argv[idx],"-sdf-info") == 0) {
		  sdf_flag_inform = 1;

	    } else if (strcmp(vlog_info.argv[idx],"-sdf-verbose") == 0) {
		  sdf_flag_warning = 1;
		  sdf_flag_inform = 1;
	    }
      }

      sdf_command_line_done = 1;
}

static PLI_INT32 sys_sdf_annotate_compiletf(ICARUS_VPI_CONST PLI_BYTE8*name)
{
      vpiHandle callh = vpi_handle(vpiSysTfCall,0);
      vpiHandle argv = vpi_iterate(vpiArgument, callh);
      vpiHandle module;

      check_command_line_args();

	/* Check that we have a file name argument. */
      if (argv == 0) {
	    vpi_printf("SDF ERROR: %s:%d: ", vpi_get_str(vpiFile, callh),
	               (int)vpi_get(vpiLineNo, callh));
	    vpi_printf("%s requires a file name argument.\n", name);
	    vpip_set_return_value(1);
	    vpi_control(vpiFinish, 1);
	    return 0;
      }
      if (! is_string_obj(vpi_scan(argv))) {
	    vpi_printf("SDF ERROR: %s:%d: ", vpi_get_str(vpiFile, callh),
	               (int)vpi_get(vpiLineNo, callh));
	    vpi_printf("%s's file name must be a string.\n", name);
	    vpip_set_return_value(1);
	    vpi_control(vpiFinish, 1);
      }

	/* The module argument is optional. */
      module = vpi_scan(argv);
      if (module == 0) return 0;
      if (vpi_get(vpiType, module) != vpiModule) {
	    vpi_printf("SDF ERROR: %s:%d: ", vpi_get_str(vpiFile, callh),
	               (int)vpi_get(vpiLineNo, callh));
	    vpi_printf("%s's second argument must be a module instance.\n",
	               name);
	    vpip_set_return_value(1);
	    vpi_control(vpiFinish, 1);
      }

	/* Warn the user that we only use the first two arguments. */
      if (vpi_scan(argv) != 0) {
	    vpi_printf("SDF WARNING: %s:%d: ", vpi_get_str(vpiFile, callh),
	               (int)vpi_get(vpiLineNo, callh));
	    vpi_printf("%s currently only uses the first two argument.\n",
	               name);
	    vpi_free_object(argv);
      }

      return 0;
}

/* Check the same scope-precision rounding and global tick range used by
 * the single-limit timing object's vpi_put_delays implementation. The VPI setter returns
 * void, so reject an unrepresentable SDF value before reporting annotation. */
static int sdf_tchk_limit_valid(double value, vpiHandle scope)
{
      if (!scope || !isfinite(value) || value < 0) return 0;
      int precision = vpi_get(vpiTimePrecision, scope);
      int local_shift = vpi_get(vpiTimeUnit, scope) - precision;
      int global_shift = precision - vpi_get(vpiTimePrecision, 0);
      if (local_shift < 0 || global_shift < 0) return 0;
      double scaled = value * pow(10.0, local_shift);
      if (!isfinite(scaled)) return 0;
      double rounded = floor(scaled + 0.5);
      long double total = (long double)rounded * powl(10.0L, global_shift);
      return isfinite(total) && total < ldexpl(1.0L, 64);
}

/* Match the supported source expression, not its value at annotation time.
 * An absent SDF condition is a wildcard; an explicit one requires the same
 * local scalar signal and expression form on that timing-check terminal. */
static int sdf_tchk_condition_matches(vpiHandle term,
                                     struct sdf_tchk_condition_s condition)
{
      if (condition.kind == SDF_TCHK_COND_NONE) return 1;
      vpiHandle expression = vpi_handle(vpiCondition, term);
      if (!expression) return 0;
      vpiHandle signal = expression;
      if (condition.kind == SDF_TCHK_COND_EQ0 ||
          condition.kind == SDF_TCHK_COND_EQ1) {
            if (vpi_get(vpiType, expression) != vpiOperation ||
                vpi_get(vpiOpType, expression) != vpiCaseEqOp) return 0;
            vpiHandle operands = vpi_iterate(vpiOperand, expression);
            vpiHandle operand, pair[2];
            unsigned count = 0;
            while (operands && (operand = vpi_scan(operands))) {
                  if (count == 2) {
                        vpi_free_object(operands);
                        return 0;
                  }
                  pair[count++] = operand;
            }
            if (count != 2 || vpi_get(vpiType, pair[1]) != vpiConstant ||
                vpi_get(vpiSize, pair[1]) != 1) return 0;
            s_vpi_value value;
            value.format = vpiScalarVal;
            vpi_get_value(pair[1], &value);
            int wanted = condition.kind == SDF_TCHK_COND_EQ0 ? vpi0 : vpi1;
            if (value.value.scalar != wanted) return 0;
            signal = pair[0];
      } else if (condition.kind != SDF_TCHK_COND_BARE) return 0;
      int type = vpi_get(vpiType, signal);
      if ((type != vpiNet && type != vpiReg) || vpi_get(vpiSize, signal) != 1)
            return 0;
      const char* name = vpi_get_str(vpiName, signal);
      return name && !strcmp(condition.name, name);
}

static int sdf_tchk_terminal_matches(vpiHandle check, int role,
                                    struct sdf_tchk_port_s event)
{
      struct port_with_edge_s port = event.port;
      vpiHandle term = vpi_handle(role, check);
      if (!term || (port.vpi_edge != vpiNoEdge &&
                    vpi_get(vpiEdge, term) != port.vpi_edge)) return 0;
      vpiHandle signal = vpi_handle(vpiExpr, term);
      struct sdf_path_port endpoint = {port.string_val, port.selected, port.index, port.vpi_edge};
      return signal && port.string_val && path_terminal_matches(endpoint, signal) &&
            sdf_tchk_condition_matches(term, event.condition);
}

/* Single-limit matching follows the timing-check object/terminal scheme
 * introduced by Leo Moser's timingcheck-width work. Values use the SDF header
 * timescale; object type prevents WIDTH/PERIOD cross-binding. */
static void sdf_single_limit_cell(int check_type, const char* check_name,
                             struct sdf_tchk_port_s event,
                             struct sdf_delay_s limit, int lineno)
{
      int edge = event.port.vpi_edge;
      const char* reference = event.port.string_val;
      if (!reference || event.condition.kind == SDF_TCHK_COND_UNSUPPORTED) {
            vpi_printf("SDF WARNING: %s:%d: Unsupported event form for %s. Skipping this entry.\n",
                       sdf_fname, lineno, check_name);
            return;
      }
      if (!sdf_cur_cell || !limit.defined ||
          (check_type == vpiPeriod && !sdf_cur_cell_type_matches)) return;
      if (!isfinite(limit.value) || limit.value < 0) {
            vpi_printf("SDF ERROR: %s:%d: invalid %s limit\n", sdf_fname, lineno, check_name);
            return;
      }
      vpiHandle checks = vpi_iterate(vpiTchk, sdf_cur_cell);
      vpiHandle check;
      unsigned matches = 0;
      while (checks && (check = vpi_scan(checks))) {
            if (vpi_get(vpiTchkType, check) != check_type ||
                !sdf_tchk_terminal_matches(check, vpiTchkRefTerm, event)) continue;
            /* Count object bindings, not successful value updates. */
            matches += 1;
            vpiHandle scope = vpi_handle(vpiScope, check);
            double scaled_limit = sdf_delay_value(limit.value, scope);
            if (!sdf_tchk_limit_valid(scaled_limit, scope)) {
                  vpi_printf("SDF ERROR: %s:%d: unrepresentable %s limit for %s\n",
                             sdf_fname, lineno, check_name, reference);
                  continue;
            }
            s_vpi_time value;
            s_vpi_delay delays;
            memset(&value, 0, sizeof value);
            memset(&delays, 0, sizeof delays);
            value.type = vpiScaledRealTime;
            value.real = scaled_limit;
            delays.da = &value;
            delays.no_of_delays = 1;
            delays.time_type = vpiScaledRealTime;
            vpi_put_delays(check, &delays);
            if (sdf_flag_inform)
                  vpi_printf("SDF INFO: %s:%d: %s %s limit %g\n",
                             sdf_fname, lineno, check_name, reference, value.real);
      }
      if (!matches)
            vpi_printf("SDF ERROR: %s:%d: Unable to match %s %s%s in %s\n",
                       sdf_fname, lineno, check_name, edge_str(edge), reference,
                       vpi_get_str(vpiFullName, sdf_cur_cell));
}

static void sdf_single_limit(int check_type, const char* check_name,
                             struct sdf_tchk_port_s event,
                             struct sdf_delay_s limit, int lineno)
{
      for (size_t idx = 0; select_record_target(idx); idx += 1)
            sdf_single_limit_cell(check_type, check_name, event, limit, lineno);
}

void sdf_width_limits(struct sdf_tchk_port_s reference,
                      struct sdf_delay_s limit, int lineno)
{
      sdf_single_limit(vpiWidth, "WIDTH", reference, limit, lineno);
}

void sdf_period_limits(struct sdf_tchk_port_s reference,
                       struct sdf_delay_s limit, int lineno)
{
      sdf_single_limit(vpiPeriod, "PERIOD", reference, limit, lineno);
}

/* Convert an already validated limit using the same local rounding and
 * integer global scaling as vpi_put_delays. Keeping omitted slots in simulation
 * ticks avoids a lossy round trip through double precision. */
static void sdf_tchk_limit_time(double value, vpiHandle scope, p_vpi_time time)
{
      int precision = vpi_get(vpiTimePrecision, scope);
      int local_shift = vpi_get(vpiTimeUnit, scope) - precision;
      int global_shift = precision - vpi_get(vpiTimePrecision, 0);
      PLI_UINT64 ticks = (PLI_UINT64)(value * pow(10.0, local_shift) + 0.5);
      for (int idx = 0; idx < global_shift; idx += 1) ticks *= 10;
      time->type = vpiSimTime;
      time->high = ticks >> 32;
      time->low = ticks & 0xffffffff;
}

static PLI_UINT64 sdf_ticks(const s_vpi_time *time)
{
      return ((PLI_UINT64)time->high << 32) | time->low;
}

/* A single entry can match both standalone and combined checks. Report
 * each negative component once per target kind in this instance. */
struct sdf_negative_reports {
      bool standalone[2];
      bool combined[2];
};

static void sdf_report_negative_limits(int target, vpiHandle scope, int lineno,
                                       double first, double second,
                                       struct sdf_negative_reports *reported,
                                       bool pair_unchanged)
{
      if (first >= 0.0 && second >= 0.0) return;
      bool sh = target == vpiSetupHold || target == vpiSetup || target == vpiHold;
      bool combined = target == vpiSetupHold || target == vpiRecrem;
      unsigned standalone_slot = target == vpiHold || target == vpiRemoval;
      const char *component[] = {sh ? "SETUP" : "RECOVERY", sh ? "HOLD" : "REMOVAL"};
      const double limit[] = {first, second};
      for (unsigned slot = 0; slot < 2; ++slot) {
            if (limit[slot] >= 0.0) continue;
            if (combined && !reported->combined[slot]) {
                  vpi_printf("SDF WARNING: %s:%d: sorry: negative %s limit on combined %s in %s is not currently supported; %s.\n",
                             sdf_fname, lineno, component[slot], sh ? "SETUPHOLD" : "RECREM",
                             vpi_get_str(vpiFullName, scope),
                             pair_unchanged ? "effective limit remains zero" : "using zero");
                  reported->combined[slot] = true;
            } else if (!combined && slot == standalone_slot && !reported->standalone[slot]) {
                  vpi_printf("SDF ERROR: %s:%d: negative %s limit on standalone %s in %s; using zero.\n",
                             sdf_fname, lineno, component[slot], component[slot],
                             vpi_get_str(vpiFullName, scope));
                  reported->standalone[slot] = true;
            }
      }
}

/* The same record can update standalone and combined checks differently.
 * Describe the components actually set to zero on this target. */
struct sdf_tchk_update {
      bool zero_first;  /* SETUP or RECOVERY */
      bool zero_second; /* HOLD or REMOVAL */
      bool unchanged;
};

static void sdf_tchk_info(int lineno, const char *name, const char *from, const char *to,
                          int target, vpiHandle scope, struct sdf_tchk_update update,
                          const double *limit)
{
      const char *kind;
      switch (target) {
          case vpiSetup:     kind = "$setup";     break;
          case vpiHold:      kind = "$hold";      break;
          case vpiSetupHold: kind = "$setuphold"; break;
          case vpiRecovery:  kind = "$recovery";  break;
          case vpiRemoval:   kind = "$removal";   break;
          case vpiRecrem:    kind = "$recrem";    break;
          default: assert(0); return;
      }
      bool sh = target == vpiSetup || target == vpiHold || target == vpiSetupHold;
      const char *component = NULL;
      if (update.zero_first && update.zero_second)
            component = sh ? "SETUP and HOLD" : "RECOVERY and REMOVAL";
      else if (update.zero_first)
            component = sh ? "SETUP" : "RECOVERY";
      else if (update.zero_second)
            component = sh ? "HOLD" : "REMOVAL";

      vpi_printf("SDF INFO: %s:%d: %s %s -> %s ", sdf_fname, lineno, name, from, to);
      if (limit && !update.unchanged)
            vpi_printf("requested limit %g%s", *limit, component ? ", " : "");
      if (component) {
            vpi_printf("negative %s set to zero", component);
            if (update.unchanged) vpi_printf(", limits unchanged");
      } else if (update.unchanged) {
            vpi_printf("limits unchanged");
      } else if (!limit) {
            vpi_printf("annotated");
      }
      vpi_printf(" (%s in %s)\n", kind, vpi_get_str(vpiFullName, scope));
}

struct sdf_signed_limit {
      PLI_UINT64 magnitude;
      double real;
      bool negative;
};

static bool sdf_real_magnitude(double value, vpiHandle scope, PLI_UINT64 *magnitude)
{
      s_vpi_time t;
      if (!sdf_tchk_limit_valid(fabs(value), scope)) return false;
      sdf_tchk_limit_time(fabs(value), scope, &t);
      *magnitude = sdf_ticks(&t);
      return true;
}

/* Unsigned reads retain every tick of positive limits. A zero slot can
 * also represent a negative limit, whose magnitude is available as a real. */
static bool sdf_get_limit_pair(vpiHandle check, vpiHandle scope, bool need_real,
                               struct sdf_signed_limit limits[2])
{
      s_vpi_time values[2] = {{0}};
      s_vpi_delay delays = {0};
      delays.da = values;
      delays.no_of_delays = 2;
      delays.time_type = vpiSimTime;
      vpi_get_delays(check, &delays);
      for (unsigned i = 0; i < 2; ++i) {
            limits[i].magnitude = sdf_ticks(&values[i]);
            need_real |= !limits[i].magnitude;
      }
      if (need_real) {
            delays.time_type = vpiScaledRealTime;
            vpi_get_delays(check, &delays);
            for (unsigned i = 0; i < 2; ++i) {
                  limits[i].real = values[i].real;
                  limits[i].negative = values[i].real < 0;
                  if (limits[i].negative &&
                      !sdf_real_magnitude(limits[i].real, scope, &limits[i].magnitude))
                        return false;
            }
      }
      return true;
}

static bool sdf_same_limit(struct sdf_signed_limit a, struct sdf_signed_limit b)
{
      return a.negative == b.negative && a.magnitude == b.magnitude;
}

/*
 * Not every combination of negative limits can be applied. To know what the
 * checks really do in the end, keep the limits that the file asks for, and
 * compare them with those in use when the whole file is done.
 */
struct sdf_limit_request {
      vpiHandle check;
      bool defined[2];
      struct sdf_signed_limit limit[2];
      int lineno;
};
static struct sdf_limit_request*limit_requests;
static size_t limit_request_count, limit_request_capacity;
static size_t*limit_request_table; /* 1 + index of the request, or 0 */
static size_t limit_request_mask;

static size_t limit_request_slot(vpiHandle check)
{
      size_t slot = ((size_t)check >> 4) * 2654435761u & limit_request_mask;
      while (limit_request_table[slot] &&
             limit_requests[limit_request_table[slot]-1].check != check)
            slot = (slot + 1) & limit_request_mask;
      return slot;
}

/* The first limit of a check is SETUP or RECOVERY, the second is HOLD or
 * REMOVAL, whether or not the check has both. The value is in module units. */
static void sdf_note_request(vpiHandle check, vpiHandle scope, unsigned which,
                             const struct sdf_delay_s*value, int lineno)
{
      if (!value->defined) return;
      struct sdf_signed_limit limit = {0};
      limit.real = value->value;
      if (!sdf_real_magnitude(value->value, scope, &limit.magnitude)) return;
      limit.negative = limit.magnitude && value->value < 0;

      if (limit_request_count == limit_request_capacity) {
            limit_request_capacity = limit_request_capacity ? 2*limit_request_capacity : 64;
            limit_requests = realloc(limit_requests,
                                     limit_request_capacity * sizeof *limit_requests);
            free(limit_request_table);
            limit_request_mask = 4*limit_request_capacity - 1;
            limit_request_table = calloc(limit_request_mask + 1, sizeof *limit_request_table);
            for (size_t idx = 0; idx < limit_request_count; idx += 1)
                  limit_request_table[limit_request_slot(limit_requests[idx].check)] = idx + 1;
      }
      size_t slot = limit_request_slot(check);
      if (!limit_request_table[slot]) {
            struct sdf_limit_request empty = {0};
            empty.check = check;
            limit_requests[limit_request_count++] = empty;
            limit_request_table[slot] = limit_request_count;
      }
      struct sdf_limit_request*req = &limit_requests[limit_request_table[slot]-1];
      req->defined[which] = true;
      req->limit[which] = limit;
      req->lineno = lineno;
}

static bool sdf_is_pair(int type)
{
      return type == vpiSetupHold || type == vpiRecrem;
}

/* Get the limits in use, in the places that sdf_note_request uses. */
static bool sdf_limits_in_use(vpiHandle check, struct sdf_signed_limit limits[2])
{
      int type = vpi_get(vpiTchkType, check);
      if (sdf_is_pair(type))
            return sdf_get_limit_pair(check, vpi_handle(vpiScope, check), true, limits);
      s_vpi_time value = {0};
      s_vpi_delay delays = {0};
      value.type = vpiSimTime;
      delays.da = &value;
      delays.no_of_delays = 1;
      delays.time_type = vpiSimTime;
      vpi_get_delays(check, &delays);
      limits[type == vpiHold || type == vpiRemoval].magnitude = sdf_ticks(&value);
      return true;
}

static int sdf_compare_limits(struct sdf_signed_limit a, struct sdf_signed_limit b)
{
      if (a.negative != b.negative) return a.negative ? -1 : 1;
      if (a.magnitude == b.magnitude) return 0;
      return (a.magnitude < b.magnitude) != a.negative ? -1 : 1;
}

/* A limit below the requested one can miss a violation. One above it can
 * report a violation where there is none. */
static void sdf_judge_request(const struct sdf_limit_request*req,
                              const struct sdf_signed_limit in_use[2],
                              bool*weaker, bool*stricter)
{
      *weaker = *stricter = false;
      for (unsigned idx = 0; idx < 2; idx += 1) {
            if (!req->defined[idx]) continue;
            int cmp = sdf_compare_limits(in_use[idx], req->limit[idx]);
            if (cmp < 0) *weaker = true;
            if (cmp > 0) *stricter = true;
      }
      if (!*weaker) return;
      /* A window that is empty as requested has nothing to miss. */
      if (sdf_is_pair(vpi_get(vpiTchkType, req->check)) &&
          req->defined[0] && req->defined[1]) {
            struct sdf_signed_limit end = req->limit[1];
            end.negative = !end.negative && end.magnitude;
            if (sdf_compare_limits(req->limit[0], end) <= 0) *weaker = false;
      }
}

static void sdf_put_ticks(vpiHandle check, PLI_UINT64 first, PLI_UINT64 second)
{
      s_vpi_time values[2] = {{0}};
      s_vpi_delay delays = {0};
      values[0].type = values[1].type = vpiSimTime;
      values[0].high = first >> 32;
      values[0].low = first & 0xffffffff;
      values[1].high = second >> 32;
      values[1].low = second & 0xffffffff;
      delays.da = values;
      delays.no_of_delays = 2;
      delays.time_type = vpiSimTime;
      vpi_put_delays(check, &delays);
}

/*
 * All the $setuphold checks of one data signal share its delayed copy. The
 * negative HOLD of one can need a delay that leaves no room for the limits
 * of another, which then keeps limits that are too weak and misses
 * violations. In that case use zero for the negative HOLD. That check may
 * then report a violation too many, but none is missed.
 */
static void sdf_resolve_setuphold(const struct sdf_limit_request*req)
{
      vpiHandle scope = vpi_handle(vpiScope, req->check);
      vpiHandle data = vpi_handle(vpiExpr, vpi_handle(vpiTchkDataTerm, req->check));
      vpiHandle checks = vpi_iterate(vpiTchk, scope);
      vpiHandle other;
      bool changed = false;
      while (checks && (other = vpi_scan(checks))) {
            struct sdf_signed_limit limits[2] = {{0}};
            if (other == req->check || vpi_get(vpiTchkType, other) != vpiSetupHold ||
                vpi_handle(vpiExpr, vpi_handle(vpiTchkDataTerm, other)) != data ||
                !sdf_get_limit_pair(other, scope, true, limits) || !limits[1].negative)
                  continue;
            sdf_put_ticks(other, limits[0].magnitude, 0);
            if (!sdf_get_limit_pair(other, scope, true, limits) || limits[1].negative)
                  continue;
            changed = true;
            vpi_printf("SDF WARNING: %s:%d: negative HOLD on combined SETUPHOLD in %s "
                       "conflicts with the limits of another check on the same data; "
                       "using zero.\n", sdf_fname, req->lineno, vpi_get_str(vpiFullName, scope));
      }
      if (!changed) return;

      struct sdf_signed_limit use[2] = {{0}};
      if (!sdf_get_limit_pair(req->check, scope, true, use)) return;
      for (unsigned idx = 0; idx < 2; idx += 1) {
            if (req->defined[idx]) use[idx] = req->limit[idx];
            if (use[idx].negative) use[idx].magnitude = 0;
      }
      sdf_put_ticks(req->check, use[0].magnitude, use[1].magnitude);
}

static void sdf_report_limits(const struct sdf_limit_request*req,
                              const struct sdf_signed_limit in_use[2], const char*effect)
{
      static const struct { int type; const char*name; const char*limit[2]; } names[] = {
            { vpiSetupHold, "$setuphold", { "setup", "hold" } },
            { vpiRecrem, "$recrem", { "recovery", "removal" } },
            { vpiSetup, "$setup", { "setup", 0 } },
            { vpiHold, "$hold", { 0, "hold" } },
            { vpiRecovery, "$recovery", { "recovery", 0 } },
            { vpiRemoval, "$removal", { 0, "removal" } },
      };
      const int type = vpi_get(vpiTchkType, req->check);
      unsigned kind = 0;
      while (kind < sizeof names / sizeof *names && names[kind].type != type) kind += 1;
      if (kind == sizeof names / sizeof *names) return;

      vpi_printf("SDF WARNING: %s in %s %s:", names[kind].name,
                 vpi_get_str(vpiFullName, vpi_handle(vpiScope, req->check)), effect);
      vpiHandle data = vpi_handle(vpiTchkDataTerm, req->check);
      if (data) vpi_printf(" %s%s,", edge_str(vpi_get(vpiEdge, data)),
                           vpi_get_str(vpiName, vpi_handle(vpiExpr, data)));
      const char*sep = "";
      for (unsigned idx = 0; idx < 2; idx += 1) {
            if (!req->defined[idx] || !names[kind].limit[idx] ||
                sdf_same_limit(req->limit[idx], in_use[idx])) continue;
            vpi_printf("%s %s is %s%llu and not %s%llu ticks", sep, names[kind].limit[idx],
                       in_use[idx].negative ? "-" : "",
                       (unsigned long long)in_use[idx].magnitude,
                       req->limit[idx].negative ? "-" : "",
                       (unsigned long long)req->limit[idx].magnitude);
            sep = ",";
      }
      vpi_printf(".\n");
}

static void sdf_finish_limits(void)
{
      unsigned long weaker_count = 0, stricter_count = 0;
      for (size_t idx = 0; idx < limit_request_count; idx += 1) {
            const struct sdf_limit_request*req = &limit_requests[idx];
            struct sdf_signed_limit in_use[2] = {{0}};
            bool weaker, stricter;
            if (vpi_get(vpiTchkType, req->check) != vpiSetupHold ||
                !sdf_limits_in_use(req->check, in_use)) continue;
            sdf_judge_request(req, in_use, &weaker, &stricter);
            if (weaker) sdf_resolve_setuphold(req);
      }
      for (size_t idx = 0; idx < limit_request_count; idx += 1) {
            const struct sdf_limit_request*req = &limit_requests[idx];
            struct sdf_signed_limit in_use[2] = {{0}};
            bool weaker, stricter;
            if (!sdf_limits_in_use(req->check, in_use)) continue;
            sdf_judge_request(req, in_use, &weaker, &stricter);
            if (weaker) {
                  weaker_count += 1;
                  sdf_report_limits(req, in_use, "may miss violations");
            } else if (stricter) {
                  stricter_count += 1;
                  if (sdf_flag_warning)
                        sdf_report_limits(req, in_use, "may report violations that are none");
            }
      }
      if (weaker_count || (stricter_count && sdf_flag_warning))
            vpi_printf("SDF WARNING: %s: %lu timing checks may miss violations, and %lu "
                       "may report violations that are none.\n",
                       sdf_fname, weaker_count, stricter_count);
      free(limit_requests);
      free(limit_request_table);
      limit_requests = NULL;
      limit_request_table = NULL;
      limit_request_count = limit_request_capacity = limit_request_mask = 0;
}

static bool sdf_prepare_pair(vpiHandle scope, const struct sdf_signed_limit old[2],
                             const struct sdf_delay_s input[2], struct sdf_signed_limit next[2])
{
      for (unsigned i = 0; i < 2; ++i) {
            next[i] = old[i];
            if (!input[i].defined) continue;
            next[i].real = input[i].value;
            if (!sdf_real_magnitude(next[i].real, scope, &next[i].magnitude)) return false;
            next[i].negative = next[i].magnitude && next[i].real < 0;
      }
      return true;
}

/* The standard setter returns void. These outcomes describe both observed
 * slots, not whether the setter accepted an idempotent request. */
enum sdf_pair_result { PAIR_CHANGED, PAIR_SAME, PAIR_RETAINED, PAIR_ERROR };

static enum sdf_pair_result sdf_write_pair(vpiHandle check, vpiHandle scope, int lineno,
            const struct sdf_delay_s input[2], const struct sdf_signed_limit old[2],
            const struct sdf_signed_limit next[2])
{
      s_vpi_time values[2] = {{0}};
      s_vpi_delay delays = {0};
      delays.da = values;
      delays.no_of_delays = 2;
      delays.time_type = next[0].negative || next[1].negative ? vpiScaledRealTime : vpiSimTime;
      for (unsigned i = 0; i < 2; ++i) {
            values[i].type = delays.time_type;
            if (delays.time_type == vpiScaledRealTime) {
                  /* A VPI pair has one time format for both slots. */
                  PLI_UINT64 magnitude;
                  if (!input[i].defined && (!sdf_real_magnitude(next[i].real, scope, &magnitude) ||
                                            magnitude != next[i].magnitude)) {
                        const bool sh = vpi_get(vpiTchkType, check) == vpiSetupHold;
                        vpi_printf("SDF ERROR: %s:%d: signed %s update cannot preserve "
                                   "the omitted %s limit exactly in %s.\n", sdf_fname, lineno,
                                   sh ? (i ? "SETUP" : "HOLD") : "RECREM",
                                   sh ? (i ? "HOLD" : "SETUP") : (i ? "REMOVAL" : "RECOVERY"),
                                   vpi_get_str(vpiFullName, scope));
                        return PAIR_ERROR;
                  }
                  values[i].real = next[i].real;
            } else {
                  values[i].high = next[i].magnitude >> 32;
                  values[i].low = next[i].magnitude & 0xffffffff;
            }
      }

      vpi_put_delays(check, &delays);
      struct sdf_signed_limit actual[2] = {{0}};
      if (sdf_get_limit_pair(check, scope, false, actual)) {
            bool retained = sdf_same_limit(old[0], actual[0]) && sdf_same_limit(old[1], actual[1]);
            if (sdf_same_limit(next[0], actual[0]) && sdf_same_limit(next[1], actual[1]))
                  return retained ? PAIR_SAME : PAIR_CHANGED;
            if (retained) return PAIR_RETAINED;
      }
      vpi_printf("SDF ERROR: %s:%d: cannot verify %s limit pair in %s.\n",
                 sdf_fname, lineno, vpi_get(vpiTchkType, check) == vpiSetupHold ?
                 "SETUPHOLD" : "RECREM", vpi_get_str(vpiFullName, scope));
      return PAIR_ERROR;
}

/* A rising RECREM needs two SETUPHOLD checks on its clock. Avoid
 * issuing a speculative negative VPI write when that pair is absent.
 * VVP checks the remaining transport and event constraints. */
static bool sdf_has_recrem_clock_pair(vpiHandle scope, vpiHandle term)
{
      vpiHandle clock = vpi_handle(vpiExpr, term);
      vpiHandle checks = vpi_iterate(vpiTchk, scope);
      vpiHandle check;
      unsigned matches = 0;
      while (checks && (check = vpi_scan(checks))) {
            if (vpi_get(vpiTchkType, check) != vpiSetupHold) continue;
            vpiHandle ref = vpi_handle(vpiTchkRefTerm, check);
            if (!ref || vpi_get(vpiEdge, ref) != vpiPosedge) continue;
            vpiHandle signal = vpi_handle(vpiExpr, ref);
            if (signal && vpi_compare_objects(clock, signal) && ++matches == 2) {
                  vpi_free_object(checks);
                  return true;
            }
      }
      return false;
}

/* On a shared rising clock the VPI pair holds the requested limits.
 * An omitted field must survive a temporary zero approximation. */
static enum sdf_pair_result sdf_try_recrem(vpiHandle check, vpiHandle scope, bool single,
            const struct sdf_delay_s input[2], const struct sdf_signed_limit old[2],
            int lineno, struct sdf_negative_reports *reported,
            struct sdf_tchk_update *update)
{
      vpiHandle release = vpi_handle(vpiTchkRefTerm, check);
      vpiHandle clock = vpi_handle(vpiTchkDataTerm, check);
      if (!release || !clock || vpi_get(vpiEdge, release) != vpiPosedge ||
          vpi_handle(vpiCondition, release) || vpi_handle(vpiCondition, clock))
            return PAIR_RETAINED;
      const bool falling = vpi_get(vpiEdge, clock) == vpiNegedge;
      const bool was_signed = old[0].negative || old[1].negative;
      if (falling) {
            // A falling clock permits only an initial, complete RECREM.
            if (was_signed || !input[0].defined || !input[1].defined ||
                input[0].value < 0 || input[1].value >= 0) return PAIR_RETAINED;
      } else if (vpi_get(vpiEdge, clock) != vpiPosedge) return PAIR_RETAINED;

      s_vpi_time now = {0};
      now.type = vpiSimTime;
      vpi_get_time(NULL, &now);
      if (!falling && (!was_signed || single) &&
          (now.high || now.low || !sdf_has_recrem_clock_pair(scope, clock)))
            return PAIR_RETAINED;

      struct sdf_signed_limit next[2];
      if (!sdf_prepare_pair(scope, old, input, next)) {
            if (falling) return PAIR_RETAINED;
            vpi_printf("SDF ERROR: %s:%d: unrepresentable RECREM limit in %s.\n",
                       sdf_fname, lineno, vpi_get_str(vpiFullName, scope));
            return PAIR_ERROR;
      }
      const bool has_negative = next[0].negative || next[1].negative;
      if (!was_signed && !has_negative) return PAIR_RETAINED;

      /* Compare magnitudes before subtracting. A window one tick wide
       * has distinct endpoints but no place for the delayed event. */
      const unsigned neg = next[0].negative ? 0 : 1;
      const struct sdf_signed_limit *other = &next[1 - neg];
      const bool closed = has_negative &&
                          (other->negative || other->magnitude <= next[neg].magnitude);
      const bool narrow = has_negative && !closed &&
                          other->magnitude - next[neg].magnitude == 1;
      if (falling && (closed || narrow)) return PAIR_RETAINED;
      if (falling && (now.high || now.low)) {
            if (!reported->combined[1]) {
                  vpi_printf("SDF WARNING: %s:%d: cannot establish negative REMOVAL "
                             "on combined RECREM in %s after time zero; using zero.\n",
                             sdf_fname, lineno, vpi_get_str(vpiFullName, scope));
                  reported->combined[1] = true;
            }
            return PAIR_RETAINED;
      }
      enum sdf_pair_result result = sdf_write_pair(check, scope, lineno, input, old, next);
      if (result == PAIR_RETAINED && was_signed) {
            vpi_printf("SDF ERROR: %s:%d: RECREM limit update did not take effect in %s; "
                       "limits unchanged.\n", sdf_fname, lineno, vpi_get_str(vpiFullName, scope));
            return PAIR_ERROR;
      }
      if ((result == PAIR_CHANGED || result == PAIR_SAME) && (closed || narrow)) {
            update->zero_first = next[0].negative;
            update->zero_second = next[1].negative;
            const char *component = neg ? "REMOVAL" : "RECOVERY";
            if (other->negative) component = "RECOVERY and REMOVAL";
            vpi_printf("SDF %s: %s:%d: RECREM window in %s has no interior tick; "
                       "using zero for %s and retaining the requested limits.\n",
                       closed ? "ERROR" : "WARNING", sdf_fname, lineno,
                       vpi_get_str(vpiFullName, scope), component);
      }
      return result;
}

/* SDF lists asynchronous reference before clock/data for RECOVERY, REMOVAL
 * and RECREM.
 * Standard cross-mapping updates standalone checks and the corresponding
 * combined limit slots. An omitted slot retains the existing object value. */
static void sdf_recovery_removal_values_cell(int check_type, struct sdf_tchk_port_s reference,
                                  struct sdf_tchk_port_s data,
                                  struct sdf_delay_s recovery,
                                  struct sdf_delay_s removal, int lineno)
{
      const char* name = check_type == vpiRecovery ? "RECOVERY" :
                         check_type == vpiRemoval ? "REMOVAL" : "RECREM";
      assert(check_type == vpiRecovery || check_type == vpiRemoval ||
             check_type == vpiRecrem);
      if (!data.port.string_val || !reference.port.string_val ||
          data.condition.kind == SDF_TCHK_COND_UNSUPPORTED ||
          reference.condition.kind == SDF_TCHK_COND_UNSUPPORTED) {
            vpi_printf("SDF WARNING: %s:%d: conditional or hierarchical %s event not supported.\n",
                       sdf_fname, lineno, name);
            return;
      }
      if (!sdf_cur_cell || !sdf_cur_cell_type_matches ||
          (!recovery.defined && !removal.defined)) return;
      if ((recovery.defined && !isfinite(recovery.value)) ||
          (removal.defined && !isfinite(removal.value))) {
            vpi_printf("SDF ERROR: %s:%d: invalid %s limit\n",
                       sdf_fname, lineno, name);
            return;
      }
      vpiHandle checks = vpi_iterate(vpiTchk, sdf_cur_cell);
      vpiHandle check;
      unsigned matches = 0;
      struct sdf_negative_reports reported = {0};
      while (checks && (check = vpi_scan(checks))) {
            int target = vpi_get(vpiTchkType, check);
            if (target != vpiRecrem && target != vpiRecovery && target != vpiRemoval)
                  continue;
            if (check_type != vpiRecrem && target != check_type &&
                target != vpiRecrem) continue;
            if ((target == vpiRecovery && !recovery.defined) ||
                (target == vpiRemoval && !removal.defined)) continue;
            if (!sdf_tchk_terminal_matches(check, vpiTchkDataTerm, data) ||
                !sdf_tchk_terminal_matches(check, vpiTchkRefTerm, reference))
                  continue;
            matches += 1;
            vpiHandle scope = vpi_handle(vpiScope, check);
            double scaled_recovery = sdf_delay_value(fmax(0.0, recovery.value), scope);
            double scaled_removal = sdf_delay_value(fmax(0.0, removal.value), scope);
            // Validate the record before any write, including both supplied
            // values when the record also addresses a standalone peer.
            if ((recovery.defined && !sdf_tchk_limit_valid(scaled_recovery, scope)) ||
                (removal.defined && !sdf_tchk_limit_valid(scaled_removal, scope))) {
                  vpi_printf("SDF ERROR: %s:%d: unrepresentable %s limit\n",
                             sdf_fname, lineno, name);
                  continue;
            }
            const struct sdf_delay_s asked_recovery = {recovery.defined, sdf_delay_value(recovery.value, scope)};
            const struct sdf_delay_s asked_removal = {removal.defined, sdf_delay_value(removal.value, scope)};
            if (target != vpiRemoval)
                  sdf_note_request(check, scope, 0, &asked_recovery, lineno);
            if (target != vpiRecovery)
                  sdf_note_request(check, scope, 1, &asked_removal, lineno);
            s_vpi_time values[2];
            s_vpi_delay delays;
            memset(values, 0, sizeof values);
            memset(&delays, 0, sizeof delays);
            delays.da = values;
            delays.no_of_delays = target == vpiRecrem ? 2 : 1;
            delays.time_type = vpiScaledRealTime;
            const double *limit = NULL;
            if (check_type == vpiRecovery && recovery.value >= 0)
                  limit = &scaled_recovery;
            if (check_type == vpiRemoval && removal.value >= 0)
                  limit = &scaled_removal;
            if (target == vpiRecrem) {
                  const bool negative = (recovery.defined && recovery.value < 0) ||
                                        (removal.defined && removal.value < 0);
                  struct sdf_signed_limit old[2] = {{0}};
                  if (!sdf_get_limit_pair(check, scope, negative, old)) {
                        vpi_printf("SDF ERROR: %s:%d: cannot read RECREM limits in %s.\n",
                                   sdf_fname, lineno, vpi_get_str(vpiFullName, scope));
                        continue;
                  }
                  const bool was_signed = old[0].negative || old[1].negative;
                  /* A single RECOVERY or REMOVAL may update a signed pair at
                   * startup. Only RECREM can supply a negative limit. */
                  if (negative ? check_type == vpiRecrem : was_signed) {
                        const struct sdf_delay_s input[] = {
                              {recovery.defined, sdf_delay_value(recovery.value, scope)},
                              {removal.defined, sdf_delay_value(removal.value, scope)}
                        };
                        struct sdf_tchk_update update = {0};
                        enum sdf_pair_result result = sdf_try_recrem(check, scope,
                              check_type != vpiRecrem, input, old, lineno, &reported, &update);
                        if (sdf_flag_inform && (result == PAIR_CHANGED || result == PAIR_SAME)) {
                              update.unchanged = result == PAIR_SAME;
                              sdf_tchk_info(lineno, name, reference.port.string_val,
                                            data.port.string_val, target, scope, update, limit);
                        }
                        if (result != PAIR_RETAINED) continue;
                  }
                  if (was_signed) {
                        vpi_printf("SDF ERROR: %s:%d: cannot replace the bound signed "
                                   "RECREM in %s; limits unchanged.\n",
                                   sdf_fname, lineno, vpi_get_str(vpiFullName, scope));
                        continue;
                  }
                  delays.time_type = vpiSimTime;
                  for (unsigned i = 0; i < 2; ++i) {
                        values[i].type = vpiSimTime;
                        values[i].high = old[i].magnitude >> 32;
                        values[i].low = old[i].magnitude & 0xffffffff;
                  }
                  if (recovery.defined)
                        sdf_tchk_limit_time(scaled_recovery, scope, &values[0]);
                  if (removal.defined)
                        sdf_tchk_limit_time(scaled_removal, scope, &values[1]);
            } else {
                  values[0].type = vpiScaledRealTime;
                  values[0].real = target == vpiRecovery ? scaled_recovery : scaled_removal;
            }
            sdf_report_negative_limits(target, scope, lineno, recovery.value,
                                       removal.value, &reported, false);
            vpi_put_delays(check, &delays);
            if (sdf_flag_inform) {
                  struct sdf_tchk_update update = {0};
                  update.zero_first = target != vpiRemoval &&
                                      recovery.defined && recovery.value < 0;
                  update.zero_second = target != vpiRecovery &&
                                       removal.defined && removal.value < 0;
                  sdf_tchk_info(lineno, name, reference.port.string_val, data.port.string_val,
                                target, scope, update, limit);
            }
      }
      if (!matches)
            vpi_printf("SDF ERROR: %s:%d: Unable to match %s %s -> %s in %s\n",
                       sdf_fname, lineno, name, reference.port.string_val,
                       data.port.string_val, vpi_get_str(vpiFullName, sdf_cur_cell));
}

static void sdf_recovery_removal_values(int check_type, struct sdf_tchk_port_s reference,
                                  struct sdf_tchk_port_s data,
                                  struct sdf_delay_s recovery,
                                  struct sdf_delay_s removal, int lineno)
{
      for (size_t idx = 0; select_record_target(idx); idx += 1)
            sdf_recovery_removal_values_cell(check_type, reference, data, recovery, removal, lineno);
}

static void sdf_recovery_removal_limits(int check_type, struct sdf_tchk_port_s reference,
                           struct sdf_tchk_port_s data,
                           struct sdf_delay_s limit, int lineno)
{
      struct sdf_delay_s omitted = {0, 0.0};
      assert(check_type == vpiRecovery || check_type == vpiRemoval);
      sdf_recovery_removal_values(check_type, reference, data,
                            check_type == vpiRecovery ? limit : omitted,
                            check_type == vpiRemoval ? limit : omitted, lineno);
}

void sdf_recrem_limits(struct sdf_tchk_port_s reference,
                          struct sdf_tchk_port_s data,
                          struct sdf_delay_s recovery,
                          struct sdf_delay_s removal, int lineno)
{
      sdf_recovery_removal_values(vpiRecrem, reference, data, recovery, removal, lineno);
}

static bool sdf_put_setuphold_pair(vpiHandle check, vpiHandle scope,
                                   struct sdf_delay_s setup, struct sdf_delay_s *hold,
                                   int lineno, bool allow_signed_hold, bool late_qualified,
                                   struct sdf_tchk_update *update)
{
      struct sdf_signed_limit old[2] = {{0}}, next[2];
      const struct sdf_delay_s input[2] = {setup, *hold};
      if (!sdf_get_limit_pair(check, scope, setup.value < 0 || hold->value < 0, old)) {
            vpi_printf("SDF ERROR: %s:%d: cannot read SETUPHOLD limits in %s.\n",
                       sdf_fname, lineno, vpi_get_str(vpiFullName, scope));
            return false;
      }
      if (!sdf_prepare_pair(scope, old, input, next)) return false;
      if (next[0].negative && next[1].negative) {
            if (old[0].negative) {
                  vpi_printf("SDF ERROR: %s:%d: SETUPHOLD cannot have two negative limits "
                             "in %s; limits unchanged.\n",
                             sdf_fname, lineno, vpi_get_str(vpiFullName, scope));
                  return false;
            }
            // An unsigned SETUP used to be clamped before verifying HOLD.
            // Preserve that recovery when both supplied limits are negative.
            vpi_printf("SDF ERROR: %s:%d: SETUPHOLD cannot have two negative limits "
                       "in %s; using zero for both.\n",
                       sdf_fname, lineno, vpi_get_str(vpiFullName, scope));
            next[0] = (struct sdf_signed_limit){0};
            next[1] = (struct sdf_signed_limit){0};
            update->zero_first = true;
            update->zero_second = true;
      }
      if (next[0].negative && next[0].magnitude >= next[1].magnitude) {
            vpi_printf("SDF ERROR: %s:%d: nonpositive SETUPHOLD window in %s; "
                       "negative SETUP exceeds or equals HOLD%s.\n", sdf_fname, lineno,
                       vpi_get_str(vpiFullName, scope), old[0].negative ? "; limits unchanged" : "; using zero");
            if (old[0].negative) return false;
            update->zero_first = true;
            next[0] = (struct sdf_signed_limit){0};
      }
      /* A positive window of one tick cannot accommodate a reference
       * shift. Preserve an installed signed pair. Otherwise verify the
       * zero approximation before reporting it. */
      const bool narrow_setup = next[0].negative &&
            next[1].magnitude - next[0].magnitude == 1;
      if (narrow_setup) {
            if (old[0].negative || old[1].negative) {
                  vpi_printf("SDF ERROR: %s:%d: SETUPHOLD window in %s has no interior tick; "
                             "limits unchanged.\n", sdf_fname, lineno, vpi_get_str(vpiFullName, scope));
                  return false;
            }
            next[0] = (struct sdf_signed_limit){0};
      }
      if (next[1].negative) {
            if (next[0].magnitude <= next[1].magnitude) {
                  vpi_printf("SDF ERROR: %s:%d: nonpositive SETUPHOLD window in %s; "
                             "negative HOLD must be zero.\n", sdf_fname, lineno,
                             vpi_get_str(vpiFullName, scope));
                  next[1] = (struct sdf_signed_limit){0};
                  update->zero_second = true;
            } else if (hold->defined && (!allow_signed_hold ||
                       (late_qualified && !old[1].negative))) {
                  /* Keep the unsigned qualified check's late zero-HOLD fallback. */
                  update->zero_second = true;
                  hold->value = 0;
                  next[1] = (struct sdf_signed_limit){0};
            } else if (next[0].magnitude - next[1].magnitude == 1) {
                  vpi_printf("SDF WARNING: %s:%d: SETUPHOLD window in %s contains "
                             "no simulation tick; these limits cannot trigger a violation.\n",
                             sdf_fname, lineno, vpi_get_str(vpiFullName, scope));
            }
      }

      enum sdf_pair_result result = sdf_write_pair(check, scope, lineno, input, old, next);
      if (result == PAIR_ERROR) return false;
      update->unchanged = result != PAIR_CHANGED;
      if (result != PAIR_RETAINED) {
            if (narrow_setup) {
                  vpi_printf("SDF WARNING: %s:%d: SETUPHOLD window in %s has no interior tick; "
                             "using zero for negative SETUP.\n",
                             sdf_fname, lineno, vpi_get_str(vpiFullName, scope));
                  update->zero_first = true;
                  return true;
            }
            if (!next[0].magnitude && !next[1].magnitude)
                  vpi_printf("SDF WARNING: %s:%d: both SETUPHOLD limits in %s are zero; "
                             "these limits cannot trigger a violation.\n", sdf_fname, lineno,
                             vpi_get_str(vpiFullName, scope));
            return true;
      }
      // SDF historically applies the nonnegative companion on an unsigned
      // object. Direct VPI has no such fallback. Never retry a signed pair.
      if (next[0].negative && !old[0].negative && !old[1].negative) {
            next[0] = (struct sdf_signed_limit){0};
            result = sdf_write_pair(check, scope, lineno, input, old, next);
            if (result == PAIR_ERROR) return false;
            if (result != PAIR_RETAINED) {
                  vpi_printf("SDF WARNING: %s:%d: negative SETUP on combined SETUPHOLD in %s "
                             "is zero; effective HOLD is %llu ticks.\n",
                             sdf_fname, lineno, vpi_get_str(vpiFullName, scope),
                             (unsigned long long)next[1].magnitude);
                  update->zero_first = true;
                  update->unchanged = result == PAIR_SAME;
                  return true;
            }
      }
      // VVP could not shift the shared delayed data for a negative HOLD:
      // the data had already been delivered or queued, or the shift does
      // not fit another check on the same data. The check keeps its
      // previous limits, so with SETUP annotated first this is the zero
      // HOLD that IEEE 1800 uses for an unsatisfiable negative limit.
      // Report it like the other unsupported negative limits.
      if (next[1].negative && !next[0].negative) {
            struct sdf_signed_limit kept[2] = {{0}};
            if (sdf_get_limit_pair(check, scope, false, kept) &&
                !kept[0].negative && !kept[1].negative) {
                  vpi_printf("SDF WARNING: %s:%d: sorry: negative HOLD on combined "
                             "SETUPHOLD in %s cannot shift its delayed data; keeping "
                             "SETUP %llu and HOLD %llu ticks.\n",
                             sdf_fname, lineno, vpi_get_str(vpiFullName, scope),
                             (unsigned long long)kept[0].magnitude,
                             (unsigned long long)kept[1].magnitude);
                  update->unchanged = true;
                  return true;
            }
      }
      vpi_printf("SDF ERROR: %s:%d: SETUPHOLD limit update did not take effect in %s.\n",
                 sdf_fname, lineno, vpi_get_str(vpiFullName, scope));
      return false;
}

/* A standalone check on the same clock always needs the original event.
 * Skip the signed trial write in this case, even when the standalone
 * check follows the combined one in the iterator. VVP checks aliases,
 * other timing roles and any pending delivery when it receives a write. */
static bool sdf_has_standalone_clock_check(vpiHandle scope, vpiHandle ref)
{
      vpiHandle clock = vpi_handle(vpiExpr, ref);
      vpiHandle checks = vpi_iterate(vpiTchk, scope);
      vpiHandle check;
      while (checks && (check = vpi_scan(checks))) {
            int type = vpi_get(vpiTchkType, check);
            if (type != vpiSetup && type != vpiHold) continue;
            vpiHandle term = vpi_handle(vpiTchkRefTerm, check);
            vpiHandle signal = term ? vpi_handle(vpiExpr, term) : NULL;
            if (signal && vpi_compare_objects(clock, signal)) {
                  vpi_free_object(checks);
                  return true;
            }
      }
      return false;
}

/* SDF lists data before reference for SETUP, HOLD and SETUPHOLD.
 * Standard cross-mapping updates standalone checks and the corresponding
 * combined limit slots. Use the existing limit for an omitted slot when
 * checking the resulting window. A nonpositive window can clear a retained
 * negative HOLD even when the record supplies only SETUP. */
static void sdf_setup_hold_values_cell(int check_type, struct sdf_tchk_port_s data,
                                  struct sdf_tchk_port_s reference,
                                  struct sdf_delay_s setup,
                                  struct sdf_delay_s hold, int lineno)
{
      const char* name = check_type == vpiSetup ? "SETUP" :
                         check_type == vpiHold ? "HOLD" : "SETUPHOLD";
      assert(check_type == vpiSetup || check_type == vpiHold ||
             check_type == vpiSetupHold);
      if (!data.port.string_val || !reference.port.string_val ||
          data.condition.kind == SDF_TCHK_COND_UNSUPPORTED ||
          reference.condition.kind == SDF_TCHK_COND_UNSUPPORTED) {
            vpi_printf("SDF WARNING: %s:%d: conditional or hierarchical %s event not supported.\n",
                       sdf_fname, lineno, name);
            return;
      }
      if (!sdf_cur_cell || !sdf_cur_cell_type_matches ||
          (!setup.defined && !hold.defined)) return;
      if ((setup.defined && !isfinite(setup.value)) ||
          (hold.defined && !isfinite(hold.value))) {
            vpi_printf("SDF ERROR: %s:%d: invalid %s limit\n",
                       sdf_fname, lineno, name);
            return;
      }
      vpiHandle checks = vpi_iterate(vpiTchk, sdf_cur_cell);
      vpiHandle check;
      unsigned matches = 0;
      struct sdf_negative_reports reported = {0};
      while (checks && (check = vpi_scan(checks))) {
            int target = vpi_get(vpiTchkType, check);
            if (target != vpiSetupHold && target != vpiSetup && target != vpiHold)
                  continue;
            if (check_type != vpiSetupHold && target != check_type &&
                target != vpiSetupHold) continue;
            if ((target == vpiSetup && !setup.defined) ||
                (target == vpiHold && !hold.defined)) continue;
            if (!sdf_tchk_terminal_matches(check, vpiTchkDataTerm, data) ||
                !sdf_tchk_terminal_matches(check, vpiTchkRefTerm, reference))
                  continue;
            matches += 1;
            vpiHandle scope = vpi_handle(vpiScope, check);
            double scaled_setup = sdf_delay_value(fmax(0.0, setup.value), scope);
            double scaled_hold = sdf_delay_value(fmax(0.0, hold.value), scope);
            bool signed_hold = false;
            bool late_qualified = false;
            if (target == vpiSetupHold && (setup.value < 0 || hold.value < 0)) {
                  vpiHandle ref = vpi_handle(vpiTchkRefTerm, check);
                  vpiHandle dat = vpi_handle(vpiTchkDataTerm, check);
                  bool qualified = vpi_handle(vpiCondition, ref) || vpi_handle(vpiCondition, dat);
                  bool edges = vpi_get(vpiEdge, ref) != vpiNoEdge &&
                               vpi_get(vpiEdge, dat) != vpiNoEdge;
                  if (setup.value < 0 && !qualified && edges &&
                      !sdf_has_standalone_clock_check(scope, ref))
                        scaled_setup = sdf_delay_value(setup.value, scope);
                  scaled_hold = sdf_delay_value(hold.value, scope);
                  signed_hold = setup.value >= 0 && (!qualified || edges);
                  if (signed_hold && qualified) {
                        s_vpi_time now = {0};
                        now.type = vpiSimTime;
                        vpi_get_time(NULL, &now);
                        late_qualified = now.high || now.low;
                  }
            }
            if ((setup.defined && !sdf_tchk_limit_valid(fabs(scaled_setup), scope)) ||
                (hold.defined && !sdf_tchk_limit_valid(fabs(scaled_hold), scope))) {
                  vpi_printf("SDF ERROR: %s:%d: unrepresentable %s limit\n",
                             sdf_fname, lineno, name);
                  continue;
            }
            const struct sdf_delay_s asked_setup = {setup.defined, sdf_delay_value(setup.value, scope)};
            const struct sdf_delay_s asked_hold = {hold.defined, sdf_delay_value(hold.value, scope)};
            if (target != vpiHold)
                  sdf_note_request(check, scope, 0, &asked_setup, lineno);
            if (target != vpiSetup)
                  sdf_note_request(check, scope, 1, &asked_hold, lineno);
            struct sdf_tchk_update update = {0};
            update.zero_first = target != vpiHold && setup.defined &&
                                setup.value < 0 && scaled_setup >= 0;
            if (target == vpiSetupHold) {
                  struct sdf_delay_s setup_limit = {setup.defined, scaled_setup};
                  struct sdf_delay_s hold_limit = {hold.defined, scaled_hold};
                  if (!sdf_put_setuphold_pair(check, scope, setup_limit, &hold_limit,
                                              lineno, signed_hold, late_qualified, &update))
                        continue;
                  scaled_hold = hold_limit.value;
                  sdf_report_negative_limits(target, scope, lineno,
                                             scaled_setup < 0 ? 0.0 : setup.value,
                                             scaled_hold < 0 ? 0.0 : hold.value,
                                             &reported, update.unchanged);
            } else {
                  update.zero_second = target == vpiHold && hold.defined && hold.value < 0;
                  sdf_report_negative_limits(target, scope, lineno, setup.value,
                                             hold.value, &reported, false);
                  s_vpi_time value = {0};
                  s_vpi_delay delays = {0};
                  value.type = vpiScaledRealTime;
                  value.real = target == vpiSetup ? scaled_setup : scaled_hold;
                  delays.da = &value;
                  delays.no_of_delays = 1;
                  delays.time_type = vpiScaledRealTime;
                  vpi_put_delays(check, &delays);
            }
            if (sdf_flag_inform) {
                  const double *limit = NULL;
                  if (check_type == vpiSetup && !update.zero_first)
                        limit = &scaled_setup;
                  if (check_type == vpiHold && !update.zero_second)
                        limit = &scaled_hold;
                  sdf_tchk_info(lineno, name, data.port.string_val, reference.port.string_val,
                                target, scope, update, limit);
            }
      }
      if (!matches)
            vpi_printf("SDF ERROR: %s:%d: Unable to match %s %s -> %s in %s\n",
                       sdf_fname, lineno, name, data.port.string_val,
                       reference.port.string_val, vpi_get_str(vpiFullName, sdf_cur_cell));
}

static void sdf_setup_hold_values(int check_type, struct sdf_tchk_port_s data,
                                  struct sdf_tchk_port_s reference,
                                  struct sdf_delay_s setup,
                                  struct sdf_delay_s hold, int lineno)
{
      for (size_t idx = 0; select_record_target(idx); idx += 1)
            sdf_setup_hold_values_cell(check_type, data, reference, setup, hold, lineno);
}

static void sdf_setup_hold_limits(int check_type, struct sdf_tchk_port_s data,
                           struct sdf_tchk_port_s reference,
                           struct sdf_delay_s limit, int lineno)
{
      struct sdf_delay_s omitted = {0, 0.0};
      assert(check_type == vpiSetup || check_type == vpiHold);
      sdf_setup_hold_values(check_type, data, reference,
                            check_type == vpiSetup ? limit : omitted,
                            check_type == vpiHold ? limit : omitted, lineno);
}

void sdf_setuphold_limits(struct sdf_tchk_port_s data,
                          struct sdf_tchk_port_s reference,
                          struct sdf_delay_s setup,
                          struct sdf_delay_s hold, int lineno)
{
      sdf_setup_hold_values(vpiSetupHold, data, reference, setup, hold, lineno);
}

/* SETUP/HOLD SDF records list data before reference. RECOVERY/REMOVAL
 * records list the asynchronous reference before the clock/data event. */
void sdf_two_event_limits(int check_type, struct sdf_tchk_port_s first,
                          struct sdf_tchk_port_s second,
                          struct sdf_delay_s limit, int lineno)
{
      if (check_type == vpiRecovery || check_type == vpiRemoval)
            sdf_recovery_removal_limits(check_type, first, second, limit, lineno);
      else
            sdf_setup_hold_limits(check_type, first, second, limit, lineno);
}

static PLI_INT32 sys_sdf_annotate_calltf(ICARUS_VPI_CONST PLI_BYTE8*name)
{
	/* IEEE 1497: a file with no (TIMESCALE ...) entry defaults to 1ns. Reset
	   here so a second $sdf_annotate cannot inherit the previous file's
	   timescale. */
      sdf_set_timescale(1.0, 1.0e-9);

      vpiHandle callh = vpi_handle(vpiSysTfCall, 0);
      vpiHandle argv = vpi_iterate(vpiArgument, callh);
      FILE *sdf_fd;
      char *fname = get_filename(callh, name, vpi_scan(argv));

      if (fname == 0) {
	    vpi_free_object(argv);
	    return 0;
      }

      if (sdf_flag_inform) {
	    vpi_printf("SDF INFO: Loading %s from %s:%d\n",
	               fname,
	               vpi_get_str(vpiFile, callh),
	               (int)vpi_get(vpiLineNo, callh));
      }

      sdf_fd = fopen(fname, "r");
      if (sdf_fd == 0) {
	    vpi_printf("SDF WARNING: %s:%d: ", vpi_get_str(vpiFile, callh),
	               (int)vpi_get(vpiLineNo, callh));
	    vpi_printf("Unable to open SDF file \"%s\"."
		       " Skipping this annotation.\n", fname);
	    vpi_free_object(argv);
	    free(fname);
	    return 0;
      }
      sdf_fname = fname;

	/* The optional second argument is the scope to annotate. */
      sdf_scope = vpi_scan(argv);
      if (sdf_scope) vpi_free_object(argv);
      else sdf_scope = vpi_handle(vpiScope, callh);

	/* Select which delay to use. */
      sdf_min_typ_max = vpi_get(_vpiDelaySelection, 0);

      sdf_callh = callh;
      sdf_process_file(sdf_fd, fname);
      sdf_callh = 0;
      sdf_finish_limits();
      free(wildcard_cells);
      wildcard_cells = NULL;
      wildcard_capacity = 0;
      sdf_clear_instance();

      fclose(sdf_fd);
      sdf_fname = NULL;
      free(fname);
      return 0;
}

void sys_sdf_register(void)
{
      s_vpi_systf_data tf_data;
      vpiHandle res;

      tf_data.type      = vpiSysTask;
      tf_data.tfname    = "$sdf_annotate";
      tf_data.calltf    = sys_sdf_annotate_calltf;
      tf_data.compiletf = sys_sdf_annotate_compiletf;
      tf_data.sizetf    = 0;
      tf_data.user_data = "$sdf_annotate";
      res = vpi_register_systf(&tf_data);
      vpip_make_systf_system_defined(res);
}

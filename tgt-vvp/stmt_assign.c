/*
 * Copyright (c) 2011-2026 Stephen Williams (steve@icarus.com)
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
# include  <assert.h>
# include  <stdlib.h>
# include  <limits.h>

/*
 * These functions handle the blocking assignment. Use the %set
 * instruction to perform the actual assignment, and calculate any
 * lvalues and rvalues that need calculating.
 *
 * The set_to_lvariable function takes a particular nexus and generates
 * the %set statements to assign the value.
 *
 * The show_stmt_assign function looks at the assign statement, scans
 * the l-values, and matches bits of the r-value with the correct
 * nexus.
 */

struct vec_slice_info {
      unsigned long use_word;
      long part_off;
      int word_idx_reg;
      int part_idx_reg;
	/* Zero when unused, 4 for a live flag, or an allocated flag. */
      unsigned int x_flag;
	/* Queue/dynamic-array property type when the index was captured. */
      ivl_type_t prop_type;
};

static ivl_type_t draw_lval_expr(ivl_lval_t lval);
static void store_prop_darray_elem(ivl_lval_t lval, ivl_type_t prop_type,
				   const char*suffix, unsigned wid,
				   int idx_reg, unsigned x_flag);

/*
 * Store the top vector to a dynamic array or queue element. The element
 * index and its undefined flag are already in word 3 and flag 4.
 */
static void store_vec4_to_dynamic_array(ivl_signal_t sig, unsigned wid)
{
      if (ivl_signal_data_type(sig) == IVL_VT_QUEUE) {
	    int max_size = allocate_word();
	    fprintf(vvp_out, "    %%ix/load %d, %u, 0;\n",
		    max_size, ivl_signal_array_count(sig));
	    fprintf(vvp_out, "    %%store/qdar/v v%p_0, %d, %u;\n",
		    sig, max_size, wid);
	    clr_word(max_size);
      } else {
	    fprintf(vvp_out, "    %%store/dar/vec4 v%p_0;\n", sig);
      }
}

/*
 * The vector that contains the l-value is on the stack. Replace it with the
 * bits that the l-value selects, and save the offset for the writeback. The
 * full_wid is the width of the vector.
 */
static void get_part_from_lval_slice(ivl_lval_t lval, struct vec_slice_info*slice,
				     unsigned int wid, unsigned int full_wid)
{
      ivl_expr_t part_ex = ivl_lval_part_off(lval);
      if (part_ex == NULL ||
	  (number_is_immediate(part_ex, 32, 1) &&
	   !number_is_unknown(part_ex))) {
	    slice->part_off = part_ex ? get_number_immediate(part_ex) : 0;
	    if (slice->part_off != 0 || wid != full_wid) {
		  fprintf(vvp_out, "    %%parti/u %u, %lu, 32;\n",
			  wid, (unsigned long)slice->part_off);
	    }
      } else {
	    const char*sign = ivl_expr_signed(part_ex) ? "/s" : "";
	    slice->part_idx_reg = allocate_word();
	    if (slice->x_flag == 0) slice->x_flag = allocate_flag();
	    draw_eval_vec4(part_ex);
	    fprintf(vvp_out, "    %%dup/vec4;\n");
	    fprintf(vvp_out, "    %%ix/vec4%s %d;\n", sign, slice->part_idx_reg);
	      /* Keep either unknown index from enabling the write. */
	    if (slice->word_idx_reg) {
		  fprintf(vvp_out, "    %%flag_or 4, %u;\n", slice->x_flag);
	    }
	    fprintf(vvp_out, "    %%flag_mov %u, 4;\n", slice->x_flag);
	    fprintf(vvp_out, "    %%part/%c %u;\n",
		    ivl_expr_signed(part_ex) ? 's' : 'u', wid);
      }
}

static void get_vec_from_lval_slice(ivl_lval_t lval, struct vec_slice_info*slice,
				    unsigned int wid)
{
      ivl_signal_t sig = ivl_lval_sig(lval);
      ivl_expr_t word_ex = ivl_lval_idx(lval);

      if (ivl_lval_property_idx(lval) >= 0) {
	    ivl_type_t sig_type = draw_lval_expr(lval);
	    ivl_type_t prop_type = ivl_type_prop_type(sig_type,
						      ivl_lval_property_idx(lval));
	    if (word_ex) {
		  slice->prop_type = prop_type;
		  slice->word_idx_reg = allocate_word();
		  slice->x_flag = allocate_flag();
		  draw_eval_expr_into_integer(word_ex, slice->word_idx_reg);
		  fprintf(vvp_out, "    %%flag_mov %u, 4;\n", slice->x_flag);
		  fprintf(vvp_out, "    %%ix/mov 3, %d;\n", slice->word_idx_reg);
		  fprintf(vvp_out, "    %%load/prop/dar/vec4 %d, %u;\n",
			  ivl_lval_property_idx(lval), wid);
		  return;
	    }
	    fprintf(vvp_out, "    %%prop/v %d;\n", ivl_lval_property_idx(lval));
	    if (ivl_lval_part_off(lval))
		  get_part_from_lval_slice(lval, slice, wid,
					   ivl_type_packed_width(prop_type));
	    return;
      }

      if (ivl_signal_data_type(sig) == IVL_VT_STRING) {
	    assert(!word_ex);
	    slice->part_idx_reg = allocate_word();
	    slice->x_flag = allocate_flag();
	    draw_eval_expr_into_integer(ivl_lval_part_off(lval), slice->part_idx_reg);
	    fprintf(vvp_out, "    %%flag_mov %u, 4;\n", slice->x_flag);
	    if (signal_is_return_value(sig)) {
		  fprintf(vvp_out, "    %%retload/str 0;\n");
	    } else {
		  fprintf(vvp_out, "    %%load/str v%p_0;\n", sig);
	    }
	    fprintf(vvp_out, "    %%substr/vec4 %d, %u;\n", slice->part_idx_reg, wid);
	    fprintf(vvp_out, "    %%pop/str 1;\n");
	    return;
      }

      if (ivl_signal_data_type(sig) == IVL_VT_DARRAY ||
	  ivl_signal_data_type(sig) == IVL_VT_QUEUE) {
	    assert(word_ex);
	    assert(!ivl_lval_part_off(lval));
	    slice->word_idx_reg = allocate_word();
	    slice->x_flag = allocate_flag();
	    draw_eval_darray_word(sig, word_ex, slice->word_idx_reg,
				  DARRAY_WORD_WRITE);
	    fprintf(vvp_out, "    %%flag_mov %u, 4;\n", slice->x_flag);
	    fprintf(vvp_out, "    %%ix/mov 3, %d;\n", slice->word_idx_reg);
	    fprintf(vvp_out, "    %%load/dar/vec4 v%p_0;\n", sig);
	    return;
      }

	/* Load the complete vector or array word. */
      assert(ivl_signal_dimensions(sig) == 0 || !signal_is_return_value(sig));
      if (ivl_signal_dimensions(sig) == 0) {
	    assert(word_ex == NULL);
	    if (signal_is_return_value(sig)) {
		  fprintf(vvp_out, "    %%retload/vec4 0;\n");
	    } else {
		  fprintf(vvp_out, "    %%load/vec4 v%p_0;\n", sig);
	    }
      } else if (word_ex != NULL &&
		 !number_is_immediate(word_ex, IMM_WID, 0)) {
	    slice->word_idx_reg = allocate_word();
	    slice->x_flag = allocate_flag();
	    draw_eval_expr_into_integer(word_ex, slice->word_idx_reg);
	    fprintf(vvp_out, "    %%flag_mov %u, 4;\n", slice->x_flag);
	    fprintf(vvp_out, "    %%load/vec4a v%p, %d;\n",
		    sig, slice->word_idx_reg);
      } else {
	    if (word_ex != NULL) {
		  slice->use_word = number_is_unknown(word_ex)
			? ULONG_MAX
			: (unsigned long)get_number_immediate(word_ex);
	    }
	    if (slice->use_word < ivl_signal_array_count(sig)) {
		  fprintf(vvp_out, "    %%ix/load 3, %lu, 0;\n", slice->use_word);
		  fprintf(vvp_out, "    %%flag_set/imm 4, 0;\n");
		  fprintf(vvp_out, "    %%load/vec4a v%p, 3;\n", sig);
	    } else {
		  unsigned int word_wid = ivl_signal_width(sig);
		  fprintf(vvp_out, "    %%pushi/vec4 4294967295, 4294967295, %u;\n",
			  word_wid <= 32 ? word_wid : 32);
		  if (word_wid > 32) {
			fprintf(vvp_out, "    %%pad/s %u;\n", word_wid);
		  }
	    }
      }

	/* Apply any packed selection and save its offset for writeback. */
      get_part_from_lval_slice(lval, slice, wid, ivl_signal_width(sig));
}

/*
 * This loads the l-value values into the top of the stack, and also
 * leaves in the slices the information needed to store the slice
 * results back.
 */
static void get_vec_from_lval(ivl_statement_t net, struct vec_slice_info*slices)
{
      unsigned lidx;
      unsigned cur_bit;

      unsigned wid = ivl_stmt_lwidth(net);

      cur_bit = 0;
      for (lidx = ivl_stmt_lvals(net) ; lidx > 0 ; lidx -= 1) {
	    ivl_lval_t lval;
	    unsigned bit_limit = wid - cur_bit;

	    lval = ivl_stmt_lval(net, lidx-1);

	    if (bit_limit > ivl_lval_width(lval))
		  bit_limit = ivl_lval_width(lval);

	    get_vec_from_lval_slice(lval, slices+lidx-1, bit_limit);
	    if (cur_bit > 0) {
		  fprintf(vvp_out, "    %%concat/vec4;\n");
	    }

	    cur_bit += bit_limit;
      }

}

/*
 * Return the index register with the offset of the selected part, or 0 if
 * the offset is 0. A constant offset is loaded into a new register.
 */
static int load_part_idx_from_slice(const struct vec_slice_info*slice)
{
      int part_idx = slice->part_idx_reg;
      if (part_idx == 0 && slice->part_off != 0) {
	    uint64_t part_off = slice->part_off;
	    unsigned long low = part_off % UINT64_C(0x100000000);
	    unsigned long high = part_off / UINT64_C(0x100000000);
	    part_idx = allocate_word();
	    fprintf(vvp_out, "    %%ix/load %d, %lu, %lu;\n", part_idx, low, high);
	    fprintf(vvp_out, "    %%flag_set/imm 4, 0;\n");
      }
      return part_idx;
}

static void put_vec_to_lval_slice(ivl_lval_t lval, const struct vec_slice_info*slice,
				  unsigned int wid)
{
      ivl_signal_t sig = ivl_lval_sig(lval);
      if (ivl_lval_property_idx(lval) >= 0) {
	    if (slice->prop_type) {
		  store_prop_darray_elem(lval, slice->prop_type, "vec4", wid,
					 slice->word_idx_reg, slice->x_flag);
		  clr_word(slice->word_idx_reg);
		  clr_flag(slice->x_flag);
		  return;
	    }
	    if (ivl_lval_part_off(lval)) {
		  int off_reg = load_part_idx_from_slice(slice);
		  if (slice->x_flag && slice->x_flag != 4)
			fprintf(vvp_out, "    %%flag_mov 4, %u;\n", slice->x_flag);
		  fprintf(vvp_out, "    %%store/prop/v/off %d, %d, %u;\n",
			  ivl_lval_property_idx(lval), off_reg, wid);
		  if (off_reg) clr_word(off_reg);
		  if (slice->x_flag) clr_flag(slice->x_flag);
	    } else {
		  fprintf(vvp_out, "    %%store/prop/v %d, %u;\n",
			  ivl_lval_property_idx(lval), wid);
	    }
	    fprintf(vvp_out, "    %%pop/obj 1, 0;\n");
	    return;
      }

      bool is_array = ivl_signal_dimensions(sig) > 0;
      int word_idx = slice->word_idx_reg;
      int part_idx = slice->part_idx_reg;

      if (is_array && word_idx == 0 &&
	  slice->use_word >= ivl_signal_array_count(sig)) {
	    fprintf(vvp_out, "    %%pop/vec4 1;\n");
	    if (part_idx) clr_word(part_idx);
	    if (slice->x_flag) clr_flag(slice->x_flag);
	    return;
      }

      if (is_array && word_idx == 0) {
	    word_idx = allocate_word();
	    fprintf(vvp_out, "    %%ix/load %d, %lu, 0;\n", word_idx, slice->use_word);
      }
      part_idx = load_part_idx_from_slice(slice);
      if (slice->x_flag == 0) {
	    if (is_array && part_idx == 0) {
		  fprintf(vvp_out, "    %%flag_set/imm 4, 0;\n");
	    }
      } else if (slice->x_flag != 4) {
	    fprintf(vvp_out, "    %%flag_mov 4, %u;\n", slice->x_flag);
      }

      if (ivl_signal_data_type(sig) == IVL_VT_DARRAY ||
	  ivl_signal_data_type(sig) == IVL_VT_QUEUE) {
	    if (word_idx != 3) {
		  fprintf(vvp_out, "    %%ix/mov 3, %d;\n", word_idx);
	    }
	    store_vec4_to_dynamic_array(sig, wid);
      } else if (ivl_signal_data_type(sig) == IVL_VT_STRING) {
	    if (signal_is_return_value(sig)) {
		  fprintf(vvp_out, "    %%ret/putc/vec4 0, %d;\n", part_idx);
	    } else {
		  fprintf(vvp_out, "    %%putc/str/vec4 v%p_0, %d;\n",
			  sig, part_idx);
	    }
      } else if (is_array) {
	    fprintf(vvp_out, "    %%store/vec4a v%p, %d, %d;\n", sig, word_idx, part_idx);
      } else if (signal_is_return_value(sig)) {
	    fprintf(vvp_out, "    %%ret/vec4 0, %d, %u;\n", part_idx, wid);
      } else if (ivl_signal_type(sig) == IVL_SIT_UWIRE) {
	    assert(ivl_lval_part_off(lval) != NULL);
	    fprintf(vvp_out, "    %%force/vec4/off v%p_0, %d;\n", sig, part_idx);
      } else {
	    fprintf(vvp_out, "    %%store/vec4 v%p_0, %d, %u;\n", sig, part_idx, wid);
      }

      if (word_idx && word_idx != 3) clr_word(word_idx);
      if (part_idx) clr_word(part_idx);
      if (slice->x_flag) clr_flag(slice->x_flag);
}

static ivl_type_t draw_lval_expr(ivl_lval_t lval)
{
      ivl_lval_t lval_nest = ivl_lval_nest(lval);
      ivl_signal_t lval_sig = ivl_lval_sig(lval);

      if (lval_sig) {
	    fprintf(vvp_out, "    %%load/obj v%p_0;\n", lval_sig);
	    return ivl_signal_net_type(lval_sig);
      }

      assert (lval_nest);
      ivl_type_t sub_type = draw_lval_expr(lval_nest);
      assert(ivl_type_base(sub_type) == IVL_VT_CLASS);

      if (ivl_lval_idx(lval_nest)) {
	    fprintf(vvp_out, " ; XXXX Don't know how to handle ivl_lval_idx values here.\n");
      }

      int prop_idx = ivl_lval_property_idx(lval_nest);

      fprintf(vvp_out, "    %%prop/obj %d, 0; Load property %s\n", prop_idx,
	      ivl_type_prop_name(sub_type, prop_idx));
      fprintf(vvp_out, "    %%pop/obj 1, 1;\n");

      return ivl_type_prop_type(sub_type, prop_idx);
}

static ivl_type_t lval_property_type(ivl_lval_t lval)
{
      int pidx = ivl_lval_property_idx(lval);
      if (pidx < 0) return 0;

      ivl_type_t owner_type = 0;
      ivl_signal_t sig = ivl_lval_sig(lval);
      if (sig) {
	    owner_type = ivl_signal_net_type(sig);
      } else if (ivl_lval_nest(lval)) {
	    owner_type = lval_property_type(ivl_lval_nest(lval));
      }
      if (!owner_type || ivl_type_base(owner_type) != IVL_VT_CLASS)
	    return 0;
      return ivl_type_prop_type(owner_type, pidx);
}

static int is_whole_fixed_array_lval(ivl_lval_t lval)
{
      if (ivl_lval_property_idx(lval) < 0) return 0;
      if (ivl_lval_idx(lval) || ivl_lval_part_off(lval)) return 0;
      ivl_type_t type = lval_property_type(lval);
      return type && ivl_type_array_words(type) > 0;
}

static ivl_type_t expr_property_type(ivl_expr_t expr)
{
      ivl_type_t owner_type = property_object_type(expr);
      if (!owner_type || ivl_type_base(owner_type) != IVL_VT_CLASS)
	    return 0;
      return ivl_type_prop_type(owner_type, ivl_expr_property_idx(expr));
}

static int is_whole_fixed_array_expr(ivl_expr_t expr)
{
      if (ivl_expr_type(expr) != IVL_EX_PROPERTY) return 0;
      if (ivl_expr_oper1(expr) != 0) return 0;
      ivl_type_t type = expr_property_type(expr);
      return type && ivl_type_array_words(type) > 0;
}

static int is_whole_array_rval(ivl_expr_t expr)
{
      if (ivl_expr_type(expr) == IVL_EX_ARRAY) return 1;
      return is_whole_fixed_array_expr(expr);
}

/*
 * If the l-value is an element of an array property (a queue, dynamic or
 * fixed size array) of a class object, store the value on the top of the
 * value stack into it and return true. The object holding the property is
 * on the object stack. The wid is the width of a vector element, or 0 for
 * a real or string.
 */
/* Store into an array property element. The object is on the object
   stack. A nonzero idx_reg reuses an index captured before the RHS. */
static void store_prop_darray_elem(ivl_lval_t lval, ivl_type_t prop_type,
				   const char*suffix, unsigned wid,
				   int idx_reg, unsigned x_flag)
{
      int prop_idx = ivl_lval_property_idx(lval);
      if (idx_reg) {
	    if (x_flag && x_flag != 4)
		  fprintf(vvp_out, "    %%flag_mov 4, %u;\n", x_flag);
	    fprintf(vvp_out, "    %%ix/mov 3, %d;\n", idx_reg);
      } else {
	    draw_eval_expr_into_integer(ivl_lval_idx(lval), 3);
      }
      if (ivl_type_base(prop_type) == IVL_VT_QUEUE) {
	    int max_idx = allocate_word();
	    fprintf(vvp_out, "    %%ix/load %d, %u, 0;\n", max_idx,
		    ivl_type_queue_max(prop_type));
	    if (wid)
		  fprintf(vvp_out, "    %%store/prop/qdar/v %d, %d, %u;\n",
			  prop_idx, max_idx, wid);
	    else
		  fprintf(vvp_out, "    %%store/prop/qdar/%s %d, %d;\n",
			  suffix, prop_idx, max_idx);
	    clr_word(max_idx);
      } else {
	    fprintf(vvp_out, "    %%store/prop/dar/%s %d;\n", suffix, prop_idx);
      }
      fprintf(vvp_out, "    %%pop/obj 1, 0;\n");
}

static bool store_prop_darray_word(ivl_lval_t lval, ivl_type_t sig_type,
				   const char*suffix, unsigned wid)
{
      if (ivl_lval_idx(lval) == 0)
	    return false;

      ivl_type_t prop_type = ivl_type_prop_type(sig_type,
						ivl_lval_property_idx(lval));
      store_prop_darray_elem(lval, prop_type, suffix, wid, 0, 0);
      return true;
}

/*
 * Store the top vector in one statement l-value. For compound assignments,
 * slice holds the indices captured before evaluating the RHS.
 *
 * NOTE TO SELF: The %store/vec4 takes a width, but the %assign/vec4
 * instructions do not, instead relying on the expression width. I
 * think that it the proper way to do it, so soon I should change the
 * %store/vec4 to not include the width operand.
 */
static void store_vec4_to_lval(ivl_lval_t lval, struct vec_slice_info*slice)
{
      struct vec_slice_info local_slice = {0};
      if (slice == NULL) {
	    slice = &local_slice;
	    if (ivl_lval_property_idx(lval) >= 0) {
		  ivl_type_t sig_type = draw_lval_expr(lval);
		  if (store_prop_darray_word(lval, sig_type, "vec4",
					   ivl_lval_width(lval)))
			return;
		  ivl_expr_t part_ex = ivl_lval_part_off(lval);
		  if (part_ex) {
			slice->x_flag = 4;
			slice->part_idx_reg = allocate_word();
			draw_eval_expr_into_integer(part_ex, slice->part_idx_reg);
		  }
	    } else {
		  ivl_signal_t sig = ivl_lval_sig(lval);
		  ivl_expr_t word_ex = ivl_lval_idx(lval);
		  ivl_expr_t part_ex = ivl_lval_part_off(lval);
		  if (word_ex || part_ex) slice->x_flag = 4;
		  if (word_ex) {
			bool is_dynamic = ivl_signal_data_type(sig) == IVL_VT_DARRAY ||
			      ivl_signal_data_type(sig) == IVL_VT_QUEUE;
			assert(!is_dynamic || part_ex == NULL);
			slice->word_idx_reg = is_dynamic ? 3 : allocate_word();
			if (is_dynamic)
			      draw_eval_darray_word(sig, word_ex, 3, DARRAY_WORD_WRITE);
			else
			      draw_eval_expr_into_integer(word_ex, slice->word_idx_reg);
		  }
		  if (part_ex) {
			unsigned flag = 0;
			if (word_ex) {
			      flag = allocate_flag();
			      fprintf(vvp_out, "    %%flag_mov %u, 4;\n", flag);
			}
			slice->part_idx_reg = allocate_word();
			draw_eval_expr_into_integer(part_ex, slice->part_idx_reg);
			if (word_ex) {
			      fprintf(vvp_out, "    %%flag_or 4, %u;\n", flag);
			      clr_flag(flag);
			}
		  }
	    }
      }

      put_vec_to_lval_slice(lval, slice, ivl_lval_width(lval));
}

/* Evaluate every element against the old destination. Flatten nested
   patterns in source order, then consume the values in reverse order. */
static int draw_pattern_values(ivl_variable_type_t type, ivl_expr_t pattern,
                               unsigned*count, unsigned vec_wid)
{
      int errors = 0;
      for (unsigned idx = 0; idx < ivl_expr_parms(pattern); idx += 1) {
	    ivl_expr_t expr = ivl_expr_parm(pattern, idx);
	    if (ivl_expr_type(expr) == IVL_EX_ARRAY_PATTERN) {
		  errors += draw_pattern_values(type, expr, count, vec_wid);
		  continue;
	    }

	    switch (type) {
		case IVL_VT_BOOL:
		case IVL_VT_LOGIC:
		  draw_eval_vec4(expr);
		  if (vec_wid) resize_vec4_wid(expr, vec_wid);
		  break;
		case IVL_VT_REAL:
		  draw_eval_real(expr);
		  break;
		case IVL_VT_STRING:
		  draw_eval_string(expr);
		  break;
		case IVL_VT_CLASS:
		  errors += draw_eval_object(expr);
		  break;
		default:
		  fprintf(stderr, "%s:%u: sorry: unsupported array pattern element type %d.\n",
		          ivl_expr_file(expr), ivl_expr_lineno(expr), type);
		  return 1;
	    }
	    *count += 1;
      }
      return errors;
}

/* Class handles share the object stack with the destination object. Keep
   a destination handle directly below each value so each store can see it. */
static int draw_property_object_pattern_values(ivl_lval_t lval,
                                               ivl_expr_t pattern,
                                               unsigned*count)
{
      int errors = 0;
      for (unsigned idx = 0; idx < ivl_expr_parms(pattern); idx += 1) {
	    ivl_expr_t expr = ivl_expr_parm(pattern, idx);
	    if (ivl_expr_type(expr) == IVL_EX_ARRAY_PATTERN) {
		  errors += draw_property_object_pattern_values(lval, expr,
								count);
		  continue;
	    }
	    draw_lval_expr(lval);
	    errors += draw_eval_object(expr);
	    *count += 1;
      }
      return errors;
}

static int draw_array_pattern(ivl_lval_t lval, ivl_expr_t rval)
{
      if (is_whole_fixed_array_lval(lval)) {
	    ivl_type_t prop_type = lval_property_type(lval);
	    ivl_type_t elem_type = ivl_type_element(prop_type);
	    ivl_variable_type_t type = ivl_type_base(elem_type);
	    int prop_idx = ivl_lval_property_idx(lval);
	    unsigned vec_wid = 0;
	    unsigned count = 0;
	    int errors;

	    if (type == IVL_VT_BOOL || type == IVL_VT_LOGIC)
		  vec_wid = ivl_type_packed_width(elem_type);

	    if (type == IVL_VT_CLASS) {
		  errors = draw_property_object_pattern_values(lval, rval,
							       &count);
		  if (errors) return errors;
		  while (count > 0) {
			fprintf(vvp_out, "    %%ix/load 3, %u, 0;\n", --count);
			fprintf(vvp_out, "    %%flag_set/imm 4, 0;\n");
			fprintf(vvp_out, "    %%store/prop/obj %d, 3;\n",
				prop_idx);
			fprintf(vvp_out, "    %%pop/obj 1, 0;\n");
		  }
		  return 0;
	    }

	    draw_lval_expr(lval);
	    errors = draw_pattern_values(type, rval, &count, vec_wid);
	    if (errors) return errors;

	    while (count > 0) {
		  fprintf(vvp_out, "    %%ix/load 3, %u, 0;\n", --count);
		  fprintf(vvp_out, "    %%flag_set/imm 4, 0;\n");
		  switch (type) {
		      case IVL_VT_BOOL:
		      case IVL_VT_LOGIC:
			fprintf(vvp_out, "    %%store/prop/dar/vec4 %d;\n",
				prop_idx);
			break;
		      case IVL_VT_REAL:
			fprintf(vvp_out, "    %%store/prop/dar/r %d;\n",
				prop_idx);
			break;
		      case IVL_VT_STRING:
			fprintf(vvp_out, "    %%store/prop/dar/str %d;\n",
				prop_idx);
			break;
		      default:
			assert(0);
		  }
	    }
	    fprintf(vvp_out, "    %%pop/obj 1, 0;\n");
	    return 0;
      }

      ivl_signal_t var = ivl_lval_sig(lval);
      ivl_variable_type_t type = ivl_type_base(ivl_signal_net_type(var));
      unsigned count = 0;
      int errors = draw_pattern_values(type, rval, &count, 0);
      if (errors) return errors;

      while (count > 0) {
	    fprintf(vvp_out, "    %%ix/load 3, %u, 0;\n", --count);
	    fprintf(vvp_out, "    %%flag_set/imm 4, 0;\n");
	    switch (type) {
		case IVL_VT_BOOL:
		case IVL_VT_LOGIC:
		  fprintf(vvp_out, "    %%store/vec4a v%p, 3, 0;\n", var);
		  break;
		case IVL_VT_REAL:
		  fprintf(vvp_out, "    %%store/reala v%p, 3;\n", var);
		  break;
		case IVL_VT_STRING:
		  fprintf(vvp_out, "    %%store/stra v%p, 3;\n", var);
		  break;
		case IVL_VT_CLASS:
		  fprintf(vvp_out, "    %%store/obja v%p, 3;\n", var);
		  break;
		default:
		  assert(0);
	    }
      }
      return 0;
}

static void draw_stmt_assign_real_opcode(unsigned char opcode);

static void draw_stmt_assign_vector_op(ivl_statement_t net)
{
      unsigned char opcode = ivl_stmt_opcode(net);
      ivl_expr_t rval = ivl_stmt_rval(net);
      bool is_signed = ivl_expr_signed(rval);
      bool is_shift = opcode == 'l' || opcode == 'r' || opcode == 'R';
      unsigned lwidth = ivl_stmt_lwidth(net);
      unsigned width = lwidth;
      int idx_reg;

	/*
	 * The compound operation is not part of the elaborated RHS, so
	 * convert the loaded target and the completed result here.
	 */
      if (ivl_expr_value(rval) == IVL_VT_REAL) {
	    bool lsign = ivl_stmt_lval_signed(net);
	    fprintf(vvp_out, "    %%cvt/rv%s;\n", lsign ? "/s" : "");
	    draw_eval_real(rval);
	    draw_stmt_assign_real_opcode(opcode);
	    fprintf(vvp_out, "    %%cvt/vr %u;\n", lwidth);
	    return;
      }

	/*
	 * The l-value is already on the stack. Extend it to the common
	 * operand width before evaluating an arithmetic or bitwise operator.
	 * Shift counts keep their own width.
	 */
      if (!is_shift && ivl_expr_width(rval) > width) {
	    width = ivl_expr_width(rval);
	    fprintf(vvp_out, "    %%pad/%c %u;\n", is_signed ? 's' : 'u', width);
      }
      draw_eval_vec4(rval);
      if (!is_shift) resize_vec4_wid(rval, width);

      switch (opcode) {
	  case '+':
	    fprintf(vvp_out, "    %%add;\n");
	    break;

	  case '-':
	    fprintf(vvp_out, "    %%sub;\n");
	    break;

	  case '*':
	    fprintf(vvp_out, "    %%mul;\n");
	    break;

	  case '/':
	    fprintf(vvp_out, "    %%div%s;\n", is_signed ? "/s":"");
	    break;

	  case '%':
	    fprintf(vvp_out, "    %%mod%s;\n", is_signed ? "/s":"");
	    break;

	  case '&':
	    fprintf(vvp_out, "    %%and;\n");
	    break;

	  case '|':
	    fprintf(vvp_out, "    %%or;\n");
	    break;

	  case '^':
	    fprintf(vvp_out, "    %%xor;\n");
	    break;

	  case 'l': /* lval <<= expr */
	    idx_reg = allocate_word();
	    fprintf(vvp_out, "    %%ix/vec4 %d;\n", idx_reg);
	    fprintf(vvp_out, "    %%shiftl %d;\n", idx_reg);
	    clr_word(idx_reg);
	    break;

	  case 'r': /* lval >>= expr */
	    idx_reg = allocate_word();
	    fprintf(vvp_out, "    %%ix/vec4 %d;\n", idx_reg);
	    fprintf(vvp_out, "    %%shiftr %d;\n", idx_reg);
	    clr_word(idx_reg);
	    break;

	  case 'R': /* lval >>>= expr */
	    idx_reg = allocate_word();
	    fprintf(vvp_out, "    %%ix/vec4 %d;\n", idx_reg);
	    fprintf(vvp_out, "    %%shiftr/s %d;\n", idx_reg);
	    clr_word(idx_reg);
	    break;

	  default:
	    fprintf(vvp_out, "; UNSUPPORTED ASSIGNMENT OPCODE: %c\n", opcode);
	    assert(0);
	    break;
      }

	/*
	 * Convert the completed result to the assignment width. The compound
	 * operation is not part of the elaborated RHS expression, so its
	 * result conversion must be emitted here.
	 */
      if (width != lwidth) {
	    fprintf(vvp_out, "    %%pad/u %u;\n", lwidth);
      }
}

/*
 * Elements of the source and destination arrays correspond by their
 * left-to-right order in each dimension, not by their index values (IEEE
 * 1800-2017 7.6). The canonical word address counts up from the lowest
 * index, so if a dimension is declared in opposite directions in the two
 * arrays, that dimension must be traversed in reverse order in the source.
 * Given the canonical address of a word in the destination array, return
 * the canonical address of the corresponding word in the source array.
 */
struct array_shape_s {
      ivl_signal_t sig;
      ivl_type_t type;
};

static unsigned array_shape_words(const struct array_shape_s*shape)
{
      if (shape->sig)
	    return ivl_signal_array_count(shape->sig);
      return ivl_type_array_words(shape->type);
}

static unsigned array_shape_dims(const struct array_shape_s*shape)
{
      if (shape->sig)
	    return ivl_signal_dimensions(shape->sig);
      return ivl_type_array_dimensions(shape->type);
}

static int array_shape_msb(const struct array_shape_s*shape, unsigned dim)
{
      if (shape->sig)
	    return ivl_signal_array_msb(shape->sig, dim);
      return ivl_type_array_msb(shape->type, dim);
}

static int array_shape_lsb(const struct array_shape_s*shape, unsigned dim)
{
      if (shape->sig)
	    return ivl_signal_array_lsb(shape->sig, dim);
      return ivl_type_array_lsb(shape->type, dim);
}

static unsigned array_copy_src_word_shape(const struct array_shape_s*dst,
					  const struct array_shape_s*src,
					  unsigned dst_word)
{
      unsigned dims = array_shape_dims(dst);
      unsigned src_word = 0;
      unsigned stride = 1;

      if (array_shape_dims(src) != dims)
	    return dst_word;

	/* The last dimension varies fastest in the canonical address. */
      for (unsigned dim = dims ; dim > 0 ; dim -= 1) {
	    int dst_msb = array_shape_msb(dst, dim-1);
	    int dst_lsb = array_shape_lsb(dst, dim-1);
	    int src_msb = array_shape_msb(src, dim-1);
	    int src_lsb = array_shape_lsb(src, dim-1);
	    unsigned width = (dst_msb < dst_lsb) ? dst_lsb - dst_msb + 1
						 : dst_msb - dst_lsb + 1;
	    unsigned off = dst_word % width;
	    dst_word /= width;

	    if ((dst_msb < dst_lsb) != (src_msb < src_lsb))
		  off = width - 1 - off;

	    src_word += off * stride;
	    stride *= width;
      }

      return src_word;
}

unsigned array_copy_src_word(ivl_signal_t dst, ivl_signal_t src,
			     unsigned dst_word)
{
      struct array_shape_s dst_shape = { dst, 0 };
      struct array_shape_s src_shape = { src, 0 };
      return array_copy_src_word_shape(&dst_shape, &src_shape, dst_word);
}

struct array_copy_src_s {
      struct array_shape_s shape;
      ivl_expr_t prop;
      ivl_variable_type_t base;
      unsigned vec_width;
};

struct array_copy_dst_s {
      struct array_shape_s shape;
      ivl_lval_t lval;
      ivl_variable_type_t base;
      unsigned vec_width;
};

static void get_array_copy_src(ivl_expr_t rval, struct array_copy_src_s*src)
{
      memset(src, 0, sizeof *src);
      if (ivl_expr_type(rval) == IVL_EX_ARRAY) {
	    src->shape.sig = ivl_expr_signal(rval);
	    src->base = ivl_signal_data_type(src->shape.sig);
	    src->vec_width = ivl_signal_width(src->shape.sig);
      } else {
	    src->prop = rval;
	    src->shape.type = expr_property_type(rval);
	    src->base = ivl_type_base(src->shape.type);
	    if (src->base == IVL_VT_BOOL || src->base == IVL_VT_LOGIC)
		  src->vec_width = ivl_type_packed_width(
			ivl_type_element(src->shape.type));
      }
}

static void get_array_copy_dst_lval(ivl_lval_t lval, struct array_copy_dst_s*dst)
{
      memset(dst, 0, sizeof *dst);
      if (is_whole_fixed_array_lval(lval)) {
	    dst->lval = lval;
	    dst->shape.type = lval_property_type(lval);
	    dst->base = ivl_type_base(dst->shape.type);
	    if (dst->base == IVL_VT_BOOL || dst->base == IVL_VT_LOGIC)
		  dst->vec_width = ivl_type_packed_width(
			ivl_type_element(dst->shape.type));
      } else if (ivl_lval_property_idx(lval) < 0) {
	    ivl_signal_t sig = ivl_lval_sig(lval);
	    if (sig && ivl_signal_dimensions(sig) > 0) {
		  dst->shape.sig = sig;
		  dst->base = ivl_signal_data_type(sig);
		  dst->vec_width = ivl_signal_width(sig);
	    }
      }
}

static int draw_array_copy_load(const struct array_copy_src_s*src,
				unsigned word)
{
      if (src->shape.sig) {
	    fprintf(vvp_out, "    %%ix/load 3, %u, 0;\n", word);
	    fprintf(vvp_out, "    %%flag_set/imm 4, 0;\n");
	    switch (src->base) {
		case IVL_VT_BOOL:
		case IVL_VT_LOGIC:
		  fprintf(vvp_out, "    %%load/vec4a v%p, 3;\n", src->shape.sig);
		  return 0;
		case IVL_VT_REAL:
		  fprintf(vvp_out, "    %%load/ar v%p, 3;\n", src->shape.sig);
		  return 0;
		case IVL_VT_STRING:
		  fprintf(vvp_out, "    %%load/stra v%p, 3;\n", src->shape.sig);
		  return 0;
		case IVL_VT_CLASS:
		  fprintf(vvp_out, "    %%load/obja v%p, 3;\n", src->shape.sig);
		  return 0;
		default:
		  return 1;
	    }
      }

      unsigned pidx = ivl_expr_property_idx(src->prop);
      draw_property_object_base(src->prop);
      fprintf(vvp_out, "    %%ix/load 3, %u, 0;\n", word);
      fprintf(vvp_out, "    %%flag_set/imm 4, 0;\n");
      switch (src->base) {
	  case IVL_VT_BOOL:
	  case IVL_VT_LOGIC:
	    fprintf(vvp_out, "    %%load/prop/dar/vec4 %u, %u;\n",
		    pidx, src->vec_width);
	    fprintf(vvp_out, "    %%pop/obj 1, 0;\n");
	    return 0;
	  case IVL_VT_REAL:
	    fprintf(vvp_out, "    %%load/prop/dar/r %u;\n", pidx);
	    fprintf(vvp_out, "    %%pop/obj 1, 0;\n");
	    return 0;
	  case IVL_VT_STRING:
	    fprintf(vvp_out, "    %%load/prop/dar/str %u;\n", pidx);
	    fprintf(vvp_out, "    %%pop/obj 1, 0;\n");
	    return 0;
	  case IVL_VT_CLASS:
	    fprintf(vvp_out, "    %%prop/obj %u, 3;\n", pidx);
	    fprintf(vvp_out, "    %%pop/obj 1, 1;\n");
	    return 0;
	  default:
	    return 1;
      }
}

static int draw_array_copy_store(const struct array_copy_dst_s*dst,
				 const struct array_copy_src_s*src,
				 unsigned word)
{
      if (dst->shape.sig) {
	    fprintf(vvp_out, "    %%ix/load 3, %u, 0;\n", word);
	    fprintf(vvp_out, "    %%flag_set/imm 4, 0;\n");
	    switch (dst->base) {
		case IVL_VT_BOOL:
		case IVL_VT_LOGIC:
		  fprintf(vvp_out, "    %%store/vec4a v%p, 3, 0;\n", dst->shape.sig);
		  return 0;
		case IVL_VT_REAL:
		  fprintf(vvp_out, "    %%store/reala v%p, 3;\n", dst->shape.sig);
		  return 0;
		case IVL_VT_STRING:
		  fprintf(vvp_out, "    %%store/stra v%p, 3;\n", dst->shape.sig);
		  return 0;
		case IVL_VT_CLASS:
		  fprintf(vvp_out, "    %%store/obja v%p, 3;\n", dst->shape.sig);
		  return 0;
		default:
		  return 1;
	    }
      }

      if (dst->base == IVL_VT_BOOL && src->base != IVL_VT_BOOL)
	    fprintf(vvp_out, "    %%cast2;\n");
      if ((dst->base == IVL_VT_BOOL || dst->base == IVL_VT_LOGIC)
	  && src->vec_width != dst->vec_width)
	    fprintf(vvp_out, "    %%pad/u %u;\n", dst->vec_width);
      fprintf(vvp_out, "    %%ix/load 3, %u, 0;\n", word);
      fprintf(vvp_out, "    %%flag_set/imm 4, 0;\n");
      unsigned pidx = ivl_lval_property_idx(dst->lval);
      switch (dst->base) {
	  case IVL_VT_BOOL:
	  case IVL_VT_LOGIC:
	    fprintf(vvp_out, "    %%store/prop/dar/vec4 %u;\n", pidx);
	    return 0;
	  case IVL_VT_REAL:
	    fprintf(vvp_out, "    %%store/prop/dar/r %u;\n", pidx);
	    return 0;
	  case IVL_VT_STRING:
	    fprintf(vvp_out, "    %%store/prop/dar/str %u;\n", pidx);
	    return 0;
	  case IVL_VT_CLASS:
	    fprintf(vvp_out, "    %%store/prop/obj %u, 3;\n", pidx);
	    return 0;
	  default:
	    return 1;
      }
}

/* Copy a whole unpacked array into another, element by element. */
static int draw_array_copy_impl(ivl_lval_t dst_lval, ivl_signal_t dst_sig,
				ivl_expr_t rval, bool across_contexts)
{
      struct array_copy_dst_s dst;
      struct array_copy_src_s src;
      unsigned count;

      memset(&dst, 0, sizeof dst);
      memset(&src, 0, sizeof src);

      if (dst_lval) {
	    get_array_copy_dst_lval(dst_lval, &dst);
      } else {
	    dst.shape.sig = dst_sig;
	    dst.base = ivl_signal_data_type(dst_sig);
	    dst.vec_width = ivl_signal_width(dst_sig);
      }
      get_array_copy_src(rval, &src);

      if (src.shape.sig == 0 && src.prop == 0) {
	    fprintf(stderr, "%s:%u: sorry: only a whole array variable can be "
		    "copied to an unpacked array.\n",
		    ivl_expr_file(rval), ivl_expr_lineno(rval));
	    return 1;
      }
      if (dst.shape.sig == 0 && dst.shape.type == 0) {
	    fprintf(stderr, "%s:%u: sorry: the destination is not a whole "
		    "unpacked array.\n", ivl_expr_file(rval),
		    ivl_expr_lineno(rval));
	    return 1;
      }
      count = array_shape_words(&dst.shape);
      if (array_shape_words(&src.shape) != count) {
	    fprintf(stderr, "%s:%u: error: unpacked array copy needs matching "
		    "sizes (%u versus %u).\n",
		    ivl_expr_file(rval), ivl_expr_lineno(rval),
		    array_shape_words(&src.shape), count);
	    return 1;
      }

      if (dst.lval) {
	    if (across_contexts)
		  fprintf(vvp_out, "    %%swctx/rd;\n");
	    draw_lval_expr(dst.lval);
	    if (across_contexts)
		  fprintf(vvp_out, "    %%swctx/rd;\n");
      }

      for (unsigned idx = 0 ; idx < count ; idx += 1) {
	    unsigned src_word = array_copy_src_word_shape(&dst.shape, &src.shape,
							  idx);
	    if (draw_array_copy_load(&src, src_word)
		|| draw_array_copy_store(&dst, &src, idx)) {
		  fprintf(stderr, "%s:%u: sorry: copying an unpacked array of "
			  "this element type is not supported.\n",
			  ivl_expr_file(rval), ivl_expr_lineno(rval));
		  return 1;
	    }
      }

      if (dst.lval)
	    fprintf(vvp_out, "    %%pop/obj 1, 0;\n");

      return 0;
}

static int draw_array_copy_lval(ivl_lval_t lval, ivl_expr_t rval,
				bool across_contexts)
{
      return draw_array_copy_impl(lval, 0, rval, across_contexts);
}

int draw_array_copy(ivl_signal_t dst, ivl_expr_t rval)
{
      return draw_array_copy_impl(0, dst, rval, false);
}

static int show_stmt_assign_vector(ivl_statement_t net)
{
      ivl_expr_t rval = ivl_stmt_rval(net);

      if (ivl_expr_type(rval) == IVL_EX_ARRAY_PATTERN) {
	    ivl_lval_t lval = ivl_stmt_lval(net, 0);
	    return draw_array_pattern(lval, rval);
      }

	/* A whole unpacked array as the r-value is an array-to-array copy.
	   There is no bulk opcode for it, so copy word by word. */
      if (is_whole_array_rval(rval)) {
	    ivl_lval_t lval = ivl_stmt_lval(net, 0);
	    return draw_array_copy_lval(lval, rval,
					 ivl_stmt_across_contexts(net));
      }

      struct vec_slice_info*slices = NULL;

	/* Compound assignments read the l-values and capture their indices
	   before evaluating the RHS. */
      if (ivl_stmt_opcode(net) != 0) {
	    slices = calloc(ivl_stmt_lvals(net), sizeof(struct vec_slice_info));
	    fprintf(vvp_out, "    ; show_stmt_assign_vector: Get l-value for compressed %c= operand\n", ivl_stmt_opcode(net));
	    get_vec_from_lval(net, slices);
      }

      char opcode = ivl_stmt_opcode(net);
      if (opcode) {
	    draw_stmt_assign_vector_op(net);
      } else {
	    draw_eval_vec4(rval);
	    resize_vec4_wid(rval, ivl_stmt_lwidth(net));
      }

	// This catches the case of copying an automatic task output into
	// another automatic scope. Temporarily switch the thread rd_context
	// to the destination scope in case the LHS includes a variable index.
	// NOTE: This could be further optimised by observing whether the LHS
	// requires any variables to be read, and skipping if not.
      if (ivl_stmt_across_contexts(net))
	    fprintf(vvp_out, "    %%swctx/rd;\n");

      for (unsigned lidx = 0 ; lidx < ivl_stmt_lvals(net) ; lidx += 1) {
	    ivl_lval_t lval = ivl_stmt_lval(net, lidx);
	    if (lidx+1 < ivl_stmt_lvals(net)) {
		  fprintf(vvp_out, "    %%split/vec4 %u;\n", ivl_lval_width(lval));
	    }
	    if (ivl_lval_data_type(lval) == IVL_VT_BOOL &&
		(opcode || ivl_expr_value(rval) != IVL_VT_BOOL)) {
		  fprintf(vvp_out, "    %%cast2;\n");
	    }
	    store_vec4_to_lval(lval, slices ? slices+lidx : NULL);
      }
      free(slices);

      if (ivl_stmt_across_contexts(net))
	    fprintf(vvp_out, "    %%swctx/rd;\n");

      return 0;
}

enum real_lval_type_e {
      REAL_NO_TYPE = 0,
      REAL_SIMPLE_WORD,
      REAL_MEMORY_WORD_STATIC,
      REAL_MEMORY_WORD_DYNAMIC,
      REAL_DYNAMIC_ARRAY_WORD,
      REAL_PROPERTY,
      REAL_PROPERTY_ELEMENT
};

struct real_lval_info {
      enum real_lval_type_e type;

      union {
	    struct {
		  unsigned long use_word;
	    } simple_word;

	    struct {
		  unsigned long use_word;
	    } memory_word_static;

	    struct {
		    /* Index reg that holds the memory word index */
		  int word_idx_reg;
		    /* Stored x/non-x flag */
		  unsigned x_flag;
		    /* Queue/dynamic-array property type, for elements. */
		  ivl_type_t prop_type;
	    } memory_word_dynamic;
      } u_;
};

static void get_real_from_lval(ivl_lval_t lval, struct real_lval_info*slice)
{
      ivl_signal_t sig = ivl_lval_sig(lval);
      ivl_expr_t word_ix = ivl_lval_idx(lval);
      unsigned long use_word = 0;

      if (ivl_lval_property_idx(lval) >= 0) {
	    ivl_type_t sig_type = draw_lval_expr(lval);
	    ivl_type_t prop_type = ivl_type_prop_type(sig_type,
						      ivl_lval_property_idx(lval));
	    if (word_ix) {
		  slice->type = REAL_PROPERTY_ELEMENT;
		  slice->u_.memory_word_dynamic.prop_type = prop_type;
		  int index = allocate_word();
		  unsigned flag = allocate_flag();
		  slice->u_.memory_word_dynamic.word_idx_reg = index;
		  slice->u_.memory_word_dynamic.x_flag = flag;
		  draw_eval_expr_into_integer(word_ix, index);
		  fprintf(vvp_out, "    %%flag_mov %u, 4;\n", flag);
		  fprintf(vvp_out, "    %%ix/mov 3, %d;\n", index);
		  fprintf(vvp_out, "    %%load/prop/dar/r %d;\n",
			  ivl_lval_property_idx(lval));
		  return;
	    }
	    slice->type = REAL_PROPERTY;
	    fprintf(vvp_out, "    %%prop/r %d;\n", ivl_lval_property_idx(lval));
	    return;
      }

      if (ivl_signal_data_type(sig) == IVL_VT_DARRAY ||
	  ivl_signal_data_type(sig) == IVL_VT_QUEUE) {
	    assert(word_ix);
	    slice->type = REAL_DYNAMIC_ARRAY_WORD;
	    int index = allocate_word();
	    unsigned flag = allocate_flag();
	    slice->u_.memory_word_dynamic.word_idx_reg = index;
	    slice->u_.memory_word_dynamic.x_flag = flag;
	    draw_eval_darray_word(sig, word_ix, index, DARRAY_WORD_WRITE);
	    fprintf(vvp_out, "    %%flag_mov %u, 4;\n", flag);
	    fprintf(vvp_out, "    %%ix/mov 3, %d;\n", index);
	    fprintf(vvp_out, "    %%load/dar/r v%p_0;\n", sig);
	    return;
      }

	/* If the word index is a constant expression, then evaluate
	   it to select the word, and pay no further heed to the
	   expression itself. */
      if (word_ix && number_is_immediate(word_ix, IMM_WID, 0)) {
	    if (number_is_unknown(word_ix))
		  use_word = ULONG_MAX; // The largest valid index is ULONG_MAX - 1
	    else
		  use_word = get_number_immediate(word_ix);
	    word_ix = 0;
      }

      if (ivl_signal_dimensions(sig)==0 && word_ix==0) {

	    slice->type = REAL_SIMPLE_WORD;
	    slice->u_.simple_word.use_word = use_word;
	    if (signal_is_return_value(sig)) {
		  assert(use_word==0);
		  fprintf(vvp_out, "    %%retload/real 0;\n");
	    } else {
		  fprintf(vvp_out, "    %%load/real v%p_%lu;\n", sig, use_word);
	    }

      } else if (ivl_signal_dimensions(sig) > 0 && word_ix == 0) {

	    assert(!signal_is_return_value(sig)); // NOT IMPLEMENTED

	    slice->type = REAL_MEMORY_WORD_STATIC;
	    slice->u_.memory_word_static.use_word = use_word;
	    if (use_word < ivl_signal_array_count(sig)) {
		  fprintf(vvp_out, "    %%ix/load 3, %lu, 0;\n",
			  use_word);
		  fprintf(vvp_out, "    %%flag_set/imm 4, 0;\n");
		  fprintf(vvp_out, "    %%load/ar v%p, 3;\n", sig);
	    } else {
		  fprintf(vvp_out, "    %%pushi/real 0, 0;\n");
	    }

      } else if (ivl_signal_dimensions(sig) > 0 && word_ix != 0) {

	    assert(!signal_is_return_value(sig)); // NOT IMPLEMENTED
	    slice->type = REAL_MEMORY_WORD_DYNAMIC;

	    slice->u_.memory_word_dynamic.word_idx_reg = allocate_word();
	    slice->u_.memory_word_dynamic.x_flag = allocate_flag();

	    draw_eval_expr_into_integer(word_ix, slice->u_.memory_word_dynamic.word_idx_reg);
	    fprintf(vvp_out, "    %%flag_mov %u, 4;\n", slice->u_.memory_word_dynamic.x_flag);
	    fprintf(vvp_out, "    %%load/ar v%p, %d;\n", sig, slice->u_.memory_word_dynamic.word_idx_reg);

      } else {
	    assert(0);
      }
}

static void store_to_dynamic_array(ivl_signal_t sig, const char*suffix)
{
      if (ivl_signal_data_type(sig) == IVL_VT_QUEUE) {
	    int max_size = allocate_word();
	    fprintf(vvp_out, "    %%ix/load %d, %u, 0;\n",
		    max_size, ivl_signal_array_count(sig));
	    fprintf(vvp_out, "    %%store/qdar/%s v%p_0, %d;\n",
		    suffix, sig, max_size);
	    clr_word(max_size);
      } else {
	    fprintf(vvp_out, "    %%store/dar/%s v%p_0;\n", suffix, sig);
      }
}

static void put_real_to_lval(ivl_lval_t lval, struct real_lval_info*slice)
{
      if (slice->type == REAL_PROPERTY_ELEMENT) {
	    store_prop_darray_elem(lval, slice->u_.memory_word_dynamic.prop_type,
				   "r", 0,
				   slice->u_.memory_word_dynamic.word_idx_reg,
				   slice->u_.memory_word_dynamic.x_flag);
	    clr_word(slice->u_.memory_word_dynamic.word_idx_reg);
	    clr_flag(slice->u_.memory_word_dynamic.x_flag);
	    return;
      }

      if (slice->type == REAL_PROPERTY) {
	    fprintf(vvp_out, "    %%store/prop/r %d;\n",
		    ivl_lval_property_idx(lval));
	    fprintf(vvp_out, "    %%pop/obj 1, 0;\n");
	    return;
      }

      ivl_signal_t sig = ivl_lval_sig(lval);

	/* Special Case: If the l-value signal is named after its scope,
	   and the scope is a function, then this is an assign to a return
	   value and should be handled differently. */
      if (signal_is_return_value(sig)) {
	    assert(slice->u_.simple_word.use_word == 0);
	    fprintf(vvp_out, "    %%ret/real 0;\n");
	    return;
      }

      switch (slice->type) {
	  default:
	    fprintf(vvp_out, " ; XXXX slice->type=%d\n", slice->type);
	    assert(0);
	    break;

	  case REAL_SIMPLE_WORD:
	    fprintf(vvp_out, "    %%store/real v%p_%lu;\n",
		    sig, slice->u_.simple_word.use_word);
	    break;

	  case REAL_MEMORY_WORD_STATIC:
	    if (slice->u_.memory_word_static.use_word < ivl_signal_array_count(sig)) {
		  int word_idx = allocate_word();
		  fprintf(vvp_out,"    %%flag_set/imm 4, 0;\n");
		  fprintf(vvp_out,"    %%ix/load %d, %lu, 0;\n", word_idx, slice->u_.memory_word_static.use_word);
		  fprintf(vvp_out,"    %%store/reala v%p, %d;\n", sig, word_idx);
		  clr_word(word_idx);
	    } else {
		  fprintf(vvp_out," ; Skip this slice write to v%p [%lu]\n", sig, slice->u_.memory_word_static.use_word);
		  fprintf(vvp_out,"    %%pop/real 1;\n");
	    }
	    break;

	  case REAL_MEMORY_WORD_DYNAMIC:
	    fprintf(vvp_out, "    %%flag_mov 4, %u;\n", slice->u_.memory_word_dynamic.x_flag);
	    fprintf(vvp_out, "    %%store/reala v%p, %d;\n", sig, slice->u_.memory_word_dynamic.word_idx_reg);
	    clr_word(slice->u_.memory_word_dynamic.word_idx_reg);
	    clr_flag(slice->u_.memory_word_dynamic.x_flag);
	    break;

	  case REAL_DYNAMIC_ARRAY_WORD:
	    fprintf(vvp_out, "    %%flag_mov 4, %u;\n",
		    slice->u_.memory_word_dynamic.x_flag);
	    fprintf(vvp_out, "    %%ix/mov 3, %d;\n",
		    slice->u_.memory_word_dynamic.word_idx_reg);
	    store_to_dynamic_array(sig, "r");
	    clr_word(slice->u_.memory_word_dynamic.word_idx_reg);
	    clr_flag(slice->u_.memory_word_dynamic.x_flag);
	    break;

      }
}

/*
 * Store a real or string value for a simple assignment.
 */
static void store_real_string_to_lval(ivl_lval_t lval, bool is_real)
{
      const char*suffix = is_real ? "r" : "str";

      if (ivl_lval_property_idx(lval) >= 0) {
	    ivl_type_t sig_type = draw_lval_expr(lval);
	    if (store_prop_darray_word(lval, sig_type, suffix, 0))
		  return;
	    fprintf(vvp_out, "    %%store/prop/%s %d;\n",
		    suffix, ivl_lval_property_idx(lval));
	    fprintf(vvp_out, "    %%pop/obj 1, 0;\n");
	    return;
      }

      ivl_signal_t sig = ivl_lval_sig(lval);
      ivl_expr_t word_ex = ivl_lval_idx(lval);
      assert(sig);

      if (ivl_signal_data_type(sig) == IVL_VT_DARRAY ||
	  ivl_signal_data_type(sig) == IVL_VT_QUEUE) {
	    assert(word_ex);
	    draw_eval_darray_word(sig, word_ex, 3, DARRAY_WORD_WRITE);
	    store_to_dynamic_array(sig, suffix);
	    return;
      }

	/* Signal stores and function returns use the longer real suffix. */
      const char*value_suffix = is_real ? "real" : "str";

      if (signal_is_return_value(sig)) {
	    assert(ivl_signal_dimensions(sig) == 0 && !word_ex);
	    fprintf(vvp_out, "    %%ret/%s 0; Assign to %s\n",
		    value_suffix, ivl_signal_basename(sig));
	    return;
      }

      if (!word_ex) {
	    fprintf(vvp_out, "    %%store/%s v%p_0;\n", value_suffix, sig);
	    return;
      }

      int word_ix = allocate_word();
      draw_eval_expr_into_integer(word_ex, word_ix);
      fprintf(vvp_out, "    %%store/%sa v%p, %d;\n",
	      value_suffix, sig, word_ix);
      clr_word(word_ix);
}

static void draw_stmt_assign_real_opcode(unsigned char opcode)
{
      switch (opcode) {
	  case 0:
	    break;

	  case '+':
	    fprintf(vvp_out, "    %%add/wr;\n");
	    break;

	  case '-':
	    fprintf(vvp_out, "    %%sub/wr;\n");
	    break;

	  case '*':
	    fprintf(vvp_out, "    %%mul/wr;\n");
	    break;

	  case '/':
	    fprintf(vvp_out, "    %%div/wr;\n");
	    break;

	  case '%':
	    fprintf(vvp_out, "    %%mod/wr;\n");
	    break;

	  default:
	    fprintf(vvp_out, "; UNSUPPORTED ASSIGNMENT OPCODE: %c\n", opcode);
	    assert(0);
	    break;
      }
}

static int show_stmt_assign_real(ivl_statement_t net)
{
      ivl_lval_t lval;

      assert(ivl_stmt_lvals(net) == 1);
      lval = ivl_stmt_lval(net, 0);

      ivl_expr_t rval = ivl_stmt_rval(net);
      if (ivl_expr_type(rval) == IVL_EX_ARRAY_PATTERN)
	    return draw_array_pattern(lval, rval);

	/* A whole real array as the r-value is an array-to-array copy. */
      if (is_whole_array_rval(rval))
	    return draw_array_copy_lval(lval, rval,
					 ivl_stmt_across_contexts(net));

	/* If this is a compressed assignment, then get the contents
	   of the l-value. We need this value as part of the r-value
	   calculation. */
      if (ivl_stmt_opcode(net) != 0) {
	    struct real_lval_info slice;

	    fprintf(vvp_out, "    ; show_stmt_assign_real: Get l-value for compressed %c= operand\n", ivl_stmt_opcode(net));
	    get_real_from_lval(lval, &slice);
	    draw_eval_real(rval);
	    draw_stmt_assign_real_opcode(ivl_stmt_opcode(net));
	    put_real_to_lval(lval, &slice);
      } else {
	    draw_eval_real(rval);

	      // See comment in show_stmt_assign_vector().
	    if (ivl_stmt_across_contexts(net))
		  fprintf(vvp_out, "	%%swctx/rd;\n");

	    store_real_string_to_lval(lval, true);

	    if (ivl_stmt_across_contexts(net))
		  fprintf(vvp_out, "	%%swctx/rd;\n");
      }

      return 0;
}

static int show_stmt_assign_string(ivl_statement_t net)
{
      ivl_lval_t lval = ivl_stmt_lval(net, 0);
      ivl_expr_t rval = ivl_stmt_rval(net);

      assert(ivl_stmt_lvals(net) == 1);
      assert(ivl_stmt_opcode(net) == 0);
      assert(!ivl_lval_part_off(lval));

      if (ivl_expr_type(rval) == IVL_EX_ARRAY_PATTERN)
	    return draw_array_pattern(lval, rval);
      if (is_whole_array_rval(rval))
	    return draw_array_copy_lval(lval, rval,
					 ivl_stmt_across_contexts(net));

      draw_eval_string(rval);

	// See comment in show_stmt_assign_vector().
      if (ivl_stmt_across_contexts(net))
	    fprintf(vvp_out, "    %%swctx/rd;\n");

      store_real_string_to_lval(lval, false);

      if (ivl_stmt_across_contexts(net))
	    fprintf(vvp_out, "    %%swctx/rd;\n");

      return 0;
}

/*
 * Queues and dynamic arrays have value semantics, but evaluating a
 * variable or a class property as an object leaves the stored handle
 * on the object stack. Such a value must be duplicated before it is
 * stored as the array, whereas the result of "new[]", an array pattern,
 * an automatic function call or a slice is already a private copy. The
 * result of a static function is held by the function's return variable.
 */
static int rval_shares_array_object(ivl_expr_t rval)
{
      switch (ivl_expr_type(rval)) {
	  case IVL_EX_SIGNAL:
	  case IVL_EX_PROPERTY:
	    return 1;
	  case IVL_EX_UFUNC:
	    return !ivl_scope_is_auto(ivl_expr_def(rval));
	  default:
	    return 0;
      }
}

static int show_stmt_assign_object(ivl_statement_t net)
{
      ivl_lval_t lval = ivl_stmt_lval(net, 0);
      ivl_expr_t rval = ivl_stmt_rval(net);
      ivl_signal_t sig = ivl_lval_sig(lval);
      int prop_idx = ivl_lval_property_idx(lval);

      assert(ivl_stmt_lvals(net) == 1);
      assert(ivl_stmt_opcode(net) == 0);

      if (is_whole_fixed_array_lval(lval)) {
	    if (ivl_expr_type(rval) == IVL_EX_ARRAY_PATTERN)
		  return draw_array_pattern(lval, rval);
	    if (is_whole_array_rval(rval))
		  return draw_array_copy_lval(lval, rval,
					       ivl_stmt_across_contexts(net));
      }

      if (prop_idx >= 0) {
	      // See comment in show_stmt_assign_vector(). The object that owns
	      // the property belongs to the destination scope.
	    if (ivl_stmt_across_contexts(net))
		  fprintf(vvp_out, "    %%swctx/rd;\n");
	    ivl_type_t sig_type = draw_lval_expr(lval);
	    if (ivl_stmt_across_contexts(net))
		  fprintf(vvp_out, "    %%swctx/rd;\n");
	    int errors = draw_eval_object(rval);
	    ivl_variable_type_t lval_type = ivl_lval_data_type(lval);
	    int copied = 0;

	      /* Even a private result, such as a slice, may exceed the bound.
	         Array patterns already apply the bound during construction. */
	    if (lval_type == IVL_VT_QUEUE && !ivl_lval_idx(lval) &&
		ivl_expr_type(rval) != IVL_EX_ARRAY_PATTERN &&
		ivl_expr_type(rval) != IVL_EX_NULL) {
		  ivl_type_t type = ivl_type_prop_type(sig_type, prop_idx);
		  copied = draw_bounded_queue_copy(type);
	    }
	    if ((lval_type == IVL_VT_DARRAY || lval_type == IVL_VT_QUEUE) &&
		!copied && rval_shares_array_object(rval)) {
		  fprintf(vvp_out, "    %%dup/obj;\n");
		  fprintf(vvp_out, "    %%pop/obj 1, 1;\n");
	    }
	    int index = 0;
	    if (ivl_lval_idx(lval)) {
		  index = allocate_word();
		  if (ivl_stmt_across_contexts(net))
			fprintf(vvp_out, "    %%swctx/rd;\n");
		  draw_eval_expr_into_integer(ivl_lval_idx(lval), index);
		  if (ivl_stmt_across_contexts(net))
			fprintf(vvp_out, "    %%swctx/rd;\n");
	    }
	    fprintf(vvp_out, "    %%store/prop/obj %d, %d;\n", prop_idx, index);
	    fprintf(vvp_out, "    %%pop/obj 1, 0;\n");
	    if (index) clr_word(index);
	    return errors;
      }

      if (ivl_expr_type(rval) == IVL_EX_ARRAY_PATTERN) {
	    return draw_array_pattern(lval, rval);
      }
      if (is_whole_array_rval(rval))
	    return draw_array_copy_lval(lval, rval,
					 ivl_stmt_across_contexts(net));

      int errors = draw_eval_object(rval);

	// See comment in show_stmt_assign_vector(). Only an index reads
	// variables of the destination scope.
      int switch_ctx = ivl_stmt_across_contexts(net) && ivl_lval_idx(lval);
      if (switch_ctx)
	    fprintf(vvp_out, "    %%swctx/rd;\n");

      if (ivl_lval_idx(lval) && ivl_signal_dimensions(sig) == 0 &&
	  ivl_type_assoc_kind(ivl_signal_net_type(sig)) != IVL_ASSOC_NONE) {
	      /* A word of an associative array of objects. */
	    draw_eval_darray_word(sig, ivl_lval_idx(lval), 3,
				  DARRAY_WORD_WRITE);
	    fprintf(vvp_out, "    %%store/dar/obj v%p_0;\n", sig);
	    if (switch_ctx)
		  fprintf(vvp_out, "    %%swctx/rd;\n");
	    return errors;
      }
      ivl_variable_type_t sig_type = ivl_signal_data_type(sig);
      if ((sig_type == IVL_VT_DARRAY || sig_type == IVL_VT_QUEUE) &&
	  ivl_lval_idx(lval)) {
	      /* A word of a dynamic array or queue of class handles. */
	    draw_eval_expr_into_integer(ivl_lval_idx(lval), 3);
	    store_to_dynamic_array(sig, "obj");
      } else if (ivl_signal_dimensions(sig) > 0) {
	    int index = allocate_word();
	    draw_eval_expr_into_integer(ivl_lval_idx(lval), index);
	    fprintf(vvp_out, "    %%store/obja v%p, %d;\n", sig, index);
	    clr_word(index);
      } else {
	    fprintf(vvp_out, "    %%store/obj v%p_0;\n", sig);
      }

      if (switch_ctx)
	    fprintf(vvp_out, "    %%swctx/rd;\n");

      return errors;
}

static int show_stmt_assign_darray_pattern(ivl_statement_t net)
{
      ivl_signal_t var = ivl_lval_sig(ivl_stmt_lval(net, 0));
      ivl_type_t element = ivl_type_element(ivl_signal_net_type(var));
      ivl_variable_type_t type = ivl_type_base(element);
      unsigned count = 0;
      int errors = draw_pattern_values(type, ivl_stmt_rval(net), &count, 0);
      if (errors) return errors;

      unsigned size_reg = allocate_word();
      fprintf(vvp_out, "    %%ix/load %u, %u, 0;\n", size_reg, count);
      fprintf(vvp_out, "    %%flag_set/imm 4, 0;\n");
      darray_new(element, size_reg);
      fprintf(vvp_out, "    %%store/obj v%p_0;\n", var);

      while (count > 0) {
	    fprintf(vvp_out, "    %%ix/load 3, %u, 0;\n", --count);
	    fprintf(vvp_out, "    %%flag_set/imm 4, 0;\n");
	    switch (type) {
		case IVL_VT_BOOL:
		case IVL_VT_LOGIC:
		  fprintf(vvp_out, "    %%store/dar/vec4 v%p_0;\n", var);
		  break;
		case IVL_VT_REAL:
		  fprintf(vvp_out, "    %%store/dar/r v%p_0;\n", var);
		  break;
		case IVL_VT_STRING:
		  fprintf(vvp_out, "    %%store/dar/str v%p_0;\n", var);
		  break;
		case IVL_VT_CLASS:
		  fprintf(vvp_out, "    %%store/dar/obj v%p_0;\n", var);
		  break;
		default:
		  assert(0);
	    }
      }
      return 0;
}

static int show_stmt_assign_darray(ivl_statement_t net)
{
      int errors = 0;
      ivl_lval_t lval = ivl_stmt_lval(net, 0);
      ivl_expr_t rval = ivl_stmt_rval(net);
      ivl_expr_t part = ivl_lval_part_off(lval);
      if (ivl_lval_property_idx(lval) >= 0) {
	    return show_stmt_assign_object(net);
      }
      ivl_signal_t var= ivl_lval_sig(lval);
      ivl_type_t var_type= ivl_signal_net_type(var);
      assert(ivl_type_base(var_type) == IVL_VT_DARRAY);

      assert(ivl_stmt_lvals(net) == 1);
      assert(part == 0);

      assert(!ivl_lval_idx(lval));

      if (ivl_expr_type(rval) == IVL_EX_ARRAY_PATTERN) {
	    assert(ivl_stmt_opcode(net) == 0);
	      /* There is no l-value mux, but the r-value is an array
		 pattern. This is a special case of an assignment to
		 elements of the l-value. */
	    errors += show_stmt_assign_darray_pattern(net);

      } else if (ivl_expr_type(rval) == IVL_EX_NEW) {
	    assert(ivl_stmt_opcode(net) == 0);
	    // There is no l-value mux, and the r-value expression is
	    // a "new" expression. Handle this by simply storing the
	    // new object to the lval.
	    errors += draw_eval_object(rval);
	    fprintf(vvp_out, "    %%store/obj v%p_0; %s:%u: %s = new ...\n",
		    var, ivl_stmt_file(net), ivl_stmt_lineno(net),
		    ivl_signal_basename(var));

      } else if (rval_shares_array_object(rval)) {
	    assert(ivl_stmt_opcode(net) == 0);

	    // There is no l-value mux, and the r-value expression is
	    // a "signal" or class property expression. Store a duplicate
	    // into the lvalue by using the %dup/obj. Remember to pop the
	    // rvalue that is no longer needed.
	    errors += draw_eval_object(rval);
	    fprintf(vvp_out, "    %%dup/obj;\n");
	    fprintf(vvp_out, "    %%store/obj v%p_0; %s:%u: %s = <signal>\n",
		    var, ivl_stmt_file(net), ivl_stmt_lineno(net),
		    ivl_signal_basename(var));
	    fprintf(vvp_out, "    %%pop/obj 1, 0;\n");

      } else {
	    assert(ivl_stmt_opcode(net) == 0);
	    // There is no l-value mux, so this must be an
	    // assignment to the array as a whole. Evaluate the
	    // "object", and store the evaluated result.
	    errors += draw_eval_object(rval);
	    fprintf(vvp_out, "    %%store/obj v%p_0; %s:%u: %s = <expr type %d>\n",
		    var, ivl_stmt_file(net), ivl_stmt_lineno(net),
		    ivl_signal_basename(var), ivl_expr_type(rval));
      }

      return errors;
}

/*
 * This function handles the special case that we assign an array
 * pattern to a queue. Handle this by assigning each element.
 * The array pattern will have a fixed size.
 */
static int show_stmt_assign_queue_pattern(ivl_signal_t var, ivl_expr_t rval,
                                          ivl_type_t element_type, int max_idx)
{
      ivl_variable_type_t type = ivl_type_base(element_type);
      unsigned max_size = ivl_signal_array_count(var);
      unsigned count = 0;
      int errors = draw_pattern_values(type, rval, &count, 0);
      if (errors) return errors;

      if (max_size && count > max_size) {
	    fprintf(stderr, "%s:%u: Warning: Array pattern assignment has more elements "
	                    "(%u) than bounded queue '%s' supports (%u).\n"
	                    "         Only using first %u elements.\n",
	                    ivl_expr_file(rval), ivl_expr_lineno(rval),
	                    count, ivl_signal_basename(var), max_size, max_size);
	    unsigned excess = count - max_size;
	    switch (type) {
		case IVL_VT_REAL:
		  fprintf(vvp_out, "    %%pop/real %u;\n", excess);
		  break;
		case IVL_VT_STRING:
		  fprintf(vvp_out, "    %%pop/str %u;\n", excess);
		  break;
		case IVL_VT_CLASS:
		  fprintf(vvp_out, "    %%pop/obj %u, 0;\n", excess);
		  break;
		default:
		  fprintf(vvp_out, "    %%pop/vec4 %u;\n", excess);
		  break;
	    }
	    count = max_size;
      }

	/* Prepend the stacked elements so the first value ends up at index 0. */
      fprintf(vvp_out, "    %%ix/load 3, 0, 0;\n");
      fprintf(vvp_out, "    %%delete/tail v%p_0, 3;\n", var);
      for (unsigned idx = 0; idx < count; idx += 1) {
	    switch (type) {
		case IVL_VT_REAL:
		  fprintf(vvp_out, "    %%store/qf/r v%p_0, %d;\n", var, max_idx);
		  break;
		case IVL_VT_STRING:
		  fprintf(vvp_out, "    %%store/qf/str v%p_0, %d;\n", var, max_idx);
		  break;
		case IVL_VT_CLASS:
		  fprintf(vvp_out, "    %%store/qf/obj v%p_0, %d;\n", var, max_idx);
		  break;
		default:
		  fprintf(vvp_out, "    %%store/qf/v v%p_0, %d, %u;\n", var, max_idx,
		                   ivl_type_packed_width(element_type));
		  break;
	    }
      }
      return 0;
}

static int show_stmt_assign_queue(ivl_statement_t net)
{
      int errors = 0;
      ivl_lval_t lval = ivl_stmt_lval(net, 0);
      ivl_expr_t rval = ivl_stmt_rval(net);
      ivl_expr_t part = ivl_lval_part_off(lval);
      if (ivl_lval_property_idx(lval) >= 0) {
	    return show_stmt_assign_object(net);
      }
      ivl_signal_t var= ivl_lval_sig(lval);
      ivl_type_t var_type= ivl_signal_net_type(var);
      ivl_type_t element_type = ivl_type_element(var_type);

      assert(ivl_stmt_lvals(net) == 1);
      assert(part == 0);
      assert(!ivl_lval_idx(lval));

      assert(ivl_type_base(var_type) == IVL_VT_QUEUE);

      int idx = allocate_word();
      assert(idx >= 0);
        /* Save the queue maximum index value to an integer register. */
      fprintf(vvp_out, "    %%ix/load %d, %u, 0;\n", idx, ivl_signal_array_count(var));

      if (ivl_expr_type(rval) == IVL_EX_NULL) {
	    assert(ivl_stmt_opcode(net) == 0);
	    errors += draw_eval_object(rval);
	    fprintf(vvp_out, "    %%store/obj v%p_0;\n", var);

      } else if (ivl_expr_type(rval) == IVL_EX_ARRAY_PATTERN) {
	    assert(ivl_stmt_opcode(net) == 0);

	      /* There is no l-value mux, but the r-value is an array
		 pattern. This is a special case of an assignment to
		 the l-value. */
	    errors += show_stmt_assign_queue_pattern(var, rval, element_type, idx);

      } else {
	    assert(ivl_stmt_opcode(net) == 0);

	      /* There is no l-value mux, so this must be an
		 assignment to the array as a whole. Evaluate the
		 "object", and store the evaluated result. */
	    errors += draw_eval_object(rval);
	    if (ivl_type_base(element_type) == IVL_VT_REAL)
		  fprintf(vvp_out, "    %%store/qobj/r v%p_0, %d;\n", var, idx);
	    else if (ivl_type_base(element_type) == IVL_VT_STRING)
		  fprintf(vvp_out, "    %%store/qobj/str v%p_0, %d;\n", var, idx);
	    else if (ivl_type_base(element_type) == IVL_VT_CLASS)
		  fprintf(vvp_out, "    %%store/qobj/obj v%p_0, %d;\n", var, idx);
	    else {
		  assert(ivl_type_base(element_type) == IVL_VT_BOOL ||
		         ivl_type_base(element_type) == IVL_VT_LOGIC);
		  fprintf(vvp_out, "    %%store/qobj/v v%p_0, %d, %u;\n",
		                   var, idx, ivl_type_packed_width(element_type));
	    }
      }
      clr_word(idx);

      return errors;
}

int show_stmt_assign(ivl_statement_t net)
{
      show_stmt_file_line(net, "Blocking assignment.");

      ivl_lval_t lval = ivl_stmt_lval(net, 0);
      switch (ivl_lval_data_type(lval)) {
	  case IVL_VT_BOOL:
	  case IVL_VT_LOGIC:
	    return show_stmt_assign_vector(net);
	  case IVL_VT_REAL:
	    return show_stmt_assign_real(net);
	  case IVL_VT_STRING:
	    return show_stmt_assign_string(net);
	  case IVL_VT_DARRAY:
	    return show_stmt_assign_darray(net);
	  case IVL_VT_QUEUE:
	    return show_stmt_assign_queue(net);
	  case IVL_VT_CLASS:
	    return show_stmt_assign_object(net);
	  default:
	    assert(0);
	    return 1;
      }
}

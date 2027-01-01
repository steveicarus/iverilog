/*
 * Copyright (c) 2012-2026 Stephen Williams (steve@icarus.com)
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

/*
 * Write the %new/darray type code for the element type to buf.
 */
static void darray_type_code(ivl_type_t element_type, char*buf, size_t len)
{
      int wid;
      const char*signed_char;
      ivl_variable_type_t type = ivl_type_base(element_type);

      if ((type == IVL_VT_BOOL) || (type == IVL_VT_LOGIC)) {
	    wid = ivl_type_packed_width(element_type);
	    signed_char = ivl_type_signed(element_type) ? "s" : "";
      } else if (type == IVL_VT_CLASS) {
	    wid = 0;
	    signed_char = "";
      } else {
	      // REAL or STRING objects are not packable.
	    assert(ivl_type_packed_dimensions(element_type) == 0);
	    wid = 0;
	    signed_char = "";
      }

      switch (type) {
	  case IVL_VT_REAL:
	    snprintf(buf, len, "r");
	    break;

	  case IVL_VT_STRING:
	    snprintf(buf, len, "S");
	    break;

	  case IVL_VT_BOOL:
	    snprintf(buf, len, "%sb%d", signed_char, wid);
	    break;

	  case IVL_VT_LOGIC:
	    snprintf(buf, len, "%sv%d", signed_char, wid);
	    break;

	  case IVL_VT_CLASS:
	    snprintf(buf, len, "o");
	    break;

	  default:
	    assert(0);
	    break;
      }
}

void darray_new(ivl_type_t element_type, unsigned size_reg)
{
      char type_code[32];
      darray_type_code(element_type, type_code, sizeof type_code);
      fprintf(vvp_out, "    %%new/darray %u, \"%s\";\n", size_reg, type_code);
      clr_word(size_reg);
}

/*
 * The type code of an associative array for %assoc/ix/.../w, which
 * creates the array on the first write: "<key>:<element>". The key code
 * is S (string), u or s (unsigned or signed integral) or w (wildcard).
 * The element code is that of %new/darray, or o for a class handle or a
 * virtual interface.
 */
static void assoc_type_code(ivl_type_t type, char*buf, size_t len)
{
      const char*key;
      switch (ivl_type_assoc_kind(type)) {
	  case IVL_ASSOC_STRING:
	    key = "S";
	    break;
	  case IVL_ASSOC_WILDCARD:
	    key = "w";
	    break;
	  default:
	    key = ivl_type_signed(ivl_type_assoc_key(type)) ? "s" : "u";
	    break;
      }

      ivl_type_t elem = ivl_type_element(type);
      int wid = ivl_type_packed_width(elem);
      const char*sign = ivl_type_signed(elem) ? "s" : "";
      switch (ivl_type_base(elem)) {
	  case IVL_VT_REAL:
	    snprintf(buf, len, "%s:r", key);
	    break;
	  case IVL_VT_STRING:
	    snprintf(buf, len, "%s:S", key);
	    break;
	  case IVL_VT_BOOL:
	    snprintf(buf, len, "%s:%sb%d", key, sign, wid);
	    break;
	  case IVL_VT_LOGIC:
	    snprintf(buf, len, "%s:%sv%d", key, sign, wid);
	    break;
	  default:
	    snprintf(buf, len, "%s:o", key);
	    break;
      }
}

/*
 * Store the key that %assoc/iter/v left on the vec4 stack (kwid bits)
 * into the index variable key (wid bits), extended by the sign of the
 * index type or truncated. If no key was found (flag 4 is 0), the stack
 * holds the variable's own value converted to the index type. That is
 * stored back unchanged, except from a variable wider than the index
 * type, which skips the store so that it stays unchanged (IEEE1800-2017
 * 7.9.6).
 */
static void store_assoc_iter_key(ivl_expr_t key, ivl_type_t ktype,
				 unsigned wid, unsigned kwid)
{
      unsigned lab_none = 0, lab_out = 0;
      if (wid > kwid) {
	    lab_none = local_count++;
	    lab_out = local_count++;
	    fprintf(vvp_out, "    %%jmp/0 T_%u.%u, 4;\n", thread_count, lab_none);
      }
      if (wid != kwid)
	    fprintf(vvp_out, "    %%pad/%c %u;\n",
		    ivl_type_signed(ktype) ? 's' : 'u', wid);
      if (ivl_expr_type(key) == IVL_EX_PROPERTY)
	    fprintf(vvp_out, "    %%store/prop/v %d, %u;\n",
		    ivl_expr_property_idx(key), wid);
      else
	    fprintf(vvp_out, "    %%store/vec4 v%p_0, 0, %u;\n",
		    ivl_expr_signal(key), wid);
      if (wid > kwid) {
	    fprintf(vvp_out, "    %%jmp T_%u.%u;\n", thread_count, lab_out);
	    fprintf(vvp_out, "T_%u.%u ;\n", thread_count, lab_none);
	    fprintf(vvp_out, "    %%pop/vec4 1;\n");
	    fprintf(vvp_out, "T_%u.%u ;\n", thread_count, lab_out);
      }
}

void draw_eval_darray_word(ivl_signal_t sig, ivl_expr_t word_ex,
			   unsigned reg, enum darray_word_mode mode)
{
      ivl_type_t type = ivl_signal_net_type(sig);
      ivl_assoc_kind_t kind = ivl_type_assoc_kind(type);
      if (kind == IVL_ASSOC_NONE) {
	    draw_eval_expr_into_integer(word_ex, reg);
	    return;
      }

      const char*key;
      if (kind == IVL_ASSOC_STRING) {
	    draw_eval_string(word_ex);
	    key = "str";
      } else {
	    draw_eval_vec4(word_ex);
	    key = "v";
      }

      if (mode == DARRAY_WORD_WRITE) {
	      /* The write form always leaves the slot in index register 3
		 (its operands are the type code and the variable). */
	    char code[64];
	    assoc_type_code(type, code, sizeof code);
	    fprintf(vvp_out, "    %%assoc/ix/%s/w \"%s\", v%p_0;\n",
		    key, code, sig);
	    if (reg != 3)
		  fprintf(vvp_out, "    %%ix/mov %u, 3;\n", reg);
      } else {
	    fprintf(vvp_out, "    %%assoc/ix/%s v%p_0, %u, %d;\n", key, sig,
		    reg, mode == DARRAY_WORD_READ);
      }
}

int draw_assoc_method_vec4(ivl_expr_t expr)
{
      const char*name = ivl_expr_name(expr);
      if (strncmp(name, "$ivl_assoc_method$", 18) != 0)
	    return 0;
      name += 18;

      assert(ivl_expr_parms(expr) == 2);
      ivl_expr_t arr = ivl_expr_parm(expr, 0);
      ivl_expr_t key = ivl_expr_parm(expr, 1);
      if (ivl_expr_type(arr) != IVL_EX_SIGNAL) {
	    fprintf(stderr, "%s:%u: tgt-vvp sorry: associative array "
		    "methods of class properties are not supported yet.\n",
		    ivl_expr_file(expr), ivl_expr_lineno(expr));
	    vvp_errors += 1;
	    fprintf(vvp_out, "    %%pushi/vec4 0, 0, 32;\n");
	    return 1;
      }
      ivl_signal_t sig = ivl_expr_signal(arr);
      ivl_type_t type = ivl_signal_net_type(sig);
      int is_str = ivl_type_assoc_kind(type) == IVL_ASSOC_STRING;

      if (strcmp(name, "exists") == 0) {
	    draw_eval_darray_word(sig, key, 3, DARRAY_WORD_LOOKUP);
	    fprintf(vvp_out, "    %%flag_get/vec4 4;\n");
	    fprintf(vvp_out, "    %%inv;\n");
	    fprintf(vvp_out, "    %%pad/u 32;\n");
	    return 1;
      }

      int op;
      if (strcmp(name, "first") == 0) op = 0;
      else if (strcmp(name, "last") == 0) op = 1;
      else if (strcmp(name, "next") == 0) op = 2;
      else if (strcmp(name, "prev") == 0) op = 3;
      else {
	    assert(0);
	    return 0;
      }

	/* The key argument is a variable: push its value, step to the
	   wanted key (the value is unchanged when there is none), store
	   it back, and return flag 4 (1 when a key was found). An
	   integral variable is converted to the index type, and the key
	   is truncated to fit it; if the variable is narrower than the
	   index type the result is -1 instead of 1 (IEEE1800-2017 7.9.8). */
      int is_prop = ivl_expr_type(key) == IVL_EX_PROPERTY;
      if (is_prop) {
	      /* Keep the same object on the stack through writeback. */
	    draw_property_object_base(key);
	    fprintf(vvp_out, "    %%prop/%s %d;\n", is_str ? "str" : "v",
		    ivl_expr_property_idx(key));
      } else {
	    assert(ivl_expr_type(key) == IVL_EX_SIGNAL);
	    fprintf(vvp_out, "    %%load/%s v%p_0;\n", is_str ? "str" : "vec4",
		    ivl_expr_signal(key));
      }

      int narrow = 0;
      if (is_str) {
	    fprintf(vvp_out, "    %%assoc/iter/str v%p_0, %d;\n", sig, op);
	    if (is_prop)
		  fprintf(vvp_out, "    %%store/prop/str %d;\n",
			  ivl_expr_property_idx(key));
	    else
		  fprintf(vvp_out, "    %%store/str v%p_0;\n", ivl_expr_signal(key));
      } else {
	    ivl_type_t ktype = ivl_type_assoc_key(type);
	    unsigned wid = ivl_expr_width(key);
	    unsigned kwid = ktype ? ivl_type_packed_width(ktype) : wid;
	    if (wid != kwid)
		  fprintf(vvp_out, "    %%pad/%c %u;\n",
			  ivl_expr_signed(key) ? 's' : 'u', kwid);
	    fprintf(vvp_out, "    %%assoc/iter/v v%p_0, %d;\n", sig, op);
	    store_assoc_iter_key(key, ktype, wid, kwid);
	    narrow = wid < kwid;
      }
      if (is_prop)
	    fprintf(vvp_out, "    %%pop/obj 1, 0;\n");
      fprintf(vvp_out, "    %%flag_get/vec4 4;\n");
      fprintf(vvp_out, "    %%pad/%c 32;\n", narrow ? 's' : 'u');
      return 1;
}

static void draw_assoc_query_const(unsigned long value)
{
      fprintf(vvp_out, "    %%pushi/vec4 %lu, 0, 32;\n",
	      value & 0xffffffffUL);
}

/*
 * Draw the array query functions of an associative array with an
 * integral index type. The result is pushed to the vec4 stack.
 */
int draw_assoc_query_vec4(ivl_expr_t expr)
{
      const char*name = ivl_expr_name(expr);
      int func;
      if (strcmp(name, "$left") == 0) func = 0;
      else if (strcmp(name, "$right") == 0) func = 1;
      else if (strcmp(name, "$low") == 0) func = 2;
      else if (strcmp(name, "$high") == 0) func = 3;
      else if (strcmp(name, "$increment") == 0) func = 4;
      else if (strcmp(name, "$size") == 0) func = 5;
      else return 0;

      unsigned parm_count = ivl_expr_parms(expr);
      if (parm_count < 1 || parm_count > 2)
	    return 0;

      ivl_expr_t arg = ivl_expr_parm(expr, 0);
      if (ivl_expr_type(arg) != IVL_EX_SIGNAL &&
	  ivl_expr_type(arg) != IVL_EX_ARRAY)
	    return 0;
      ivl_signal_t sig = ivl_expr_signal(arg);
      ivl_type_t type = ivl_signal_net_type(sig);
      if (ivl_type_assoc_kind(type) != IVL_ASSOC_INTEGRAL)
	    return 0;

      long dim = 1;
      if (parm_count == 2) {
	    ivl_expr_t dim_expr = ivl_expr_parm(expr, 1);
	    if (!number_is_immediate(dim_expr, 32, 1) ||
		number_is_unknown(dim_expr))
		  return 0;
	    dim = get_number_immediate(dim_expr);
      }

      if (dim < 1) {
	    fprintf(vvp_out, "    %%pushi/vec4 4294967295, 4294967295, 32;\n");
	    return 1;
      }

      if (dim == 1) {
	    if (func == 2 || func == 3 || func == 5) {
		  int op = func == 2 ? 0 : func == 3 ? 1 : 2;
		  fprintf(vvp_out, "    %%assoc/query v%p_0, %d;\n", sig, op);
		  return 1;
	    }
	    if (func == 0) {
		  draw_assoc_query_const(0);
		  return 1;
	    }
	    if (func == 4) {
		  draw_assoc_query_const(0xffffffffUL);
		  return 1;
	    }
	      /* $right is the highest value of the integral key type. */
	    ivl_type_t key = ivl_type_assoc_key(type);
	    unsigned kwid = ivl_type_packed_width(key);
	    unsigned long res;
	    if (ivl_type_signed(key)) {
		  if (kwid > 32) res = 0xffffffffUL;
		  else res = (1UL << (kwid > 0 ? kwid - 1 : 0)) - 1;
	    } else {
		  if (kwid >= 32) res = 0xffffffffUL;
		  else res = (1UL << kwid) - 1;
	    }
	    draw_assoc_query_const(res);
	    return 1;
      }

      ivl_type_t elem = ivl_type_element(type);
      if (ivl_type_base(elem) == IVL_VT_STRING)
	    return 0;
      unsigned elem_dims = ivl_type_packed_dimensions(elem);
      if ((unsigned long)(dim - 2) >= elem_dims) {
	    fprintf(vvp_out, "    %%pushi/vec4 4294967295, 4294967295, 32;\n");
	    return 1;
      }

      long left = ivl_type_packed_msb(elem, dim - 2);
      long right = ivl_type_packed_lsb(elem, dim - 2);
      long res;
      switch (func) {
	  case 0: res = left; break;
	  case 1: res = right; break;
	  case 2: res = (right > left) ? left : right; break;
	  case 3: res = (right > left) ? right : left; break;
	  case 4: res = (right > left) ? -1 : 1; break;
	  default: res = (right > left) ? right - left : left - right; res += 1; break;
      }
      draw_assoc_query_const(res);
      return 1;
}

static int eval_darray_new(ivl_expr_t ex)
{
      int errors = 0;
      unsigned size_reg = allocate_word();
      ivl_expr_t size_expr = ivl_expr_oper1(ex);
      ivl_expr_t init_expr = ivl_expr_oper2(ex);
      draw_eval_expr_into_integer(size_expr, size_reg);

	// The new function has a net_type that contains the details
	// of the type.
      ivl_type_t net_type = ivl_expr_net_type(ex);
      assert(net_type);

      ivl_type_t element_type = ivl_type_element(net_type);
      assert(element_type);

      darray_new(element_type, size_reg);

      if (init_expr && ivl_expr_type(init_expr)==IVL_EX_ARRAY_PATTERN) {
	    unsigned idx;
	    switch (ivl_type_base(element_type)) {
		case IVL_VT_BOOL:
		case IVL_VT_LOGIC:
		  for (idx = 0 ; idx < ivl_expr_parms(init_expr) ; idx += 1) {
			draw_eval_vec4(ivl_expr_parm(init_expr,idx));
			fprintf(vvp_out, "    %%ix/load 3, %u, 0;\n", idx);
			fprintf(vvp_out, "    %%set/dar/obj/vec4 3;\n");
			fprintf(vvp_out, "    %%pop/vec4 1;\n");
		  }
		  break;
		case IVL_VT_REAL:
		  for (idx = 0 ; idx < ivl_expr_parms(init_expr) ; idx += 1) {
			draw_eval_real(ivl_expr_parm(init_expr,idx));
			fprintf(vvp_out, "    %%ix/load 3, %u, 0;\n", idx);
			fprintf(vvp_out, "    %%set/dar/obj/real 3;\n");
			fprintf(vvp_out, "    %%pop/real 1;\n");
		  }
		  break;
		case IVL_VT_STRING:
		  for (idx = 0 ; idx < ivl_expr_parms(init_expr) ; idx += 1) {
			draw_eval_string(ivl_expr_parm(init_expr,idx));
			fprintf(vvp_out, "    %%ix/load 3, %u, 0;\n", idx);
			fprintf(vvp_out, "    %%set/dar/obj/str 3;\n");
			fprintf(vvp_out, "    %%pop/str 1;\n");
		  }
		  break;
		default:
		  fprintf(vvp_out, "; ERROR: Sorry, this type not supported here.\n");
		  errors += 1;
		  break;
	    }
      } else if (init_expr && (ivl_expr_value(init_expr) == IVL_VT_DARRAY)) {
	    errors += draw_eval_object(init_expr);
	    fprintf(vvp_out, "    %%scopy;\n");

      } else if (init_expr && number_is_immediate(size_expr,32,0)) {
	      /* In this case, there is an init expression, the
		 expression is NOT an array_pattern, and the size
		 expression used to calculate the size of the array is
		 a constant. Generate an unrolled set of assignments. */
	    long idx;
	    long cnt = get_number_immediate(size_expr);
	    unsigned wid;
	    switch (ivl_type_base(element_type)) {
		case IVL_VT_BOOL:
		case IVL_VT_LOGIC:
		  wid = ivl_type_packed_width(element_type);
		  for (idx = 0 ; idx < cnt ; idx += 1) {
			draw_eval_vec4(init_expr);
			fprintf(vvp_out, "    %%parti/%c %u, %ld, 6;\n",
                                ivl_expr_signed(init_expr) ? 's' : 'u', wid, idx * wid);
			fprintf(vvp_out, "    %%ix/load 3, %ld, 0;\n", cnt - idx - 1);
			fprintf(vvp_out, "    %%set/dar/obj/vec4 3;\n");
			fprintf(vvp_out, "    %%pop/vec4 1;\n");
		  }
		  break;
		case IVL_VT_REAL:
		  draw_eval_real(init_expr);
		  for (idx = 0 ; idx < cnt ; idx += 1) {
			fprintf(vvp_out, "    %%ix/load 3, %ld, 0;\n", idx);
			fprintf(vvp_out, "    %%set/dar/obj/real 3;\n");
		  }
		  fprintf(vvp_out, "    %%pop/real 1;\n");
		  break;
		case IVL_VT_STRING:
		  draw_eval_string(init_expr);
		  for (idx = 0 ; idx < cnt ; idx += 1) {
			fprintf(vvp_out, "    %%ix/load 3, %ld, 0;\n", idx);
			fprintf(vvp_out, "    %%set/dar/obj/str 3;\n");
		  }
		  fprintf(vvp_out, "    %%pop/str 1;\n");
		  break;
		default:
		  fprintf(vvp_out, "; ERROR: Sorry, this type not supported here.\n");
		  errors += 1;
		  break;
	    }

      } else if (init_expr) {
	    fprintf(vvp_out, "; ERROR: Sorry, I don't know how to work with this size expr.\n");
	    errors += 1;
      }

      return errors;
}

/* Build a queue/dynamic-array object value from an array pattern expression. */
static int eval_array_pattern_object(ivl_expr_t ex)
{
      int errors = 0;
      ivl_type_t net_type = ivl_expr_net_type(ex);
      if (!net_type) return 1;
      ivl_variable_type_t base_type = ivl_type_base(net_type);
      if (base_type != IVL_VT_DARRAY && base_type != IVL_VT_QUEUE) return 1;

      ivl_type_t element_type = ivl_type_element(net_type);
      if (!element_type) return 1;

      unsigned max_elems = ivl_expr_parms(ex);
      if (base_type == IVL_VT_QUEUE) {
	    unsigned max_size = ivl_type_queue_max(net_type);
	    if (max_size != 0 && max_elems > max_size) {
		  fprintf(stderr, "%s:%u: Warning: Array pattern assignment has more "
		                  "elements (%u) than bounded queue supports (%u).\n"
		                  "         Only using first %u elements.\n",
		          ivl_expr_file(ex), ivl_expr_lineno(ex), max_elems, max_size, max_size);
		  max_elems = max_size;
	    }
	    unsigned elem_wid = ivl_type_packed_width(element_type);
	    const char* elem_kind = "vec4";
	    switch (ivl_type_base(element_type)) {
		case IVL_VT_REAL:
		    elem_kind = "real";
		    elem_wid = 0;
		    break;
		case IVL_VT_STRING:
		    elem_kind = "string";
		    elem_wid = 0;
		    break;
		default:
		    break;
	    }
	    fprintf(vvp_out, "    %%queue/new_empty %u, \"%s\";\n",
	            elem_wid, elem_kind);
      } else {
	    unsigned size_reg = allocate_word();
	    fprintf(vvp_out, "    %%ix/load %u, %u, 0;\n", size_reg, max_elems);
	    fprintf(vvp_out, "    %%flag_set/imm 4, 0;\n");
	    darray_new(element_type, size_reg);
      }

      switch (ivl_type_base(element_type)) {
	  case IVL_VT_BOOL:
	  case IVL_VT_LOGIC:
	    for (unsigned idx = 0 ; idx < ivl_expr_parms(ex) ; idx += 1) {
		  draw_eval_vec4(ivl_expr_parm(ex, idx));
		  if (idx >= max_elems) {
			fprintf(vvp_out, "    %%pop/vec4 1;\n");
		  } else if (base_type == IVL_VT_QUEUE) {
			fprintf(vvp_out, "    %%queue/append_word %u;\n",
			        ivl_type_packed_width(element_type));
		  } else {
			fprintf(vvp_out, "    %%ix/load 3, %u, 0;\n", idx);
			fprintf(vvp_out, "    %%set/dar/obj/vec4 3;\n");
			fprintf(vvp_out, "    %%pop/vec4 1;\n");
		  }
	    }
	    break;
	  case IVL_VT_REAL:
	    for (unsigned idx = 0; idx < ivl_expr_parms(ex); idx += 1) {
		  draw_eval_real(ivl_expr_parm(ex, idx));
		  if (idx >= max_elems) {
			fprintf(vvp_out, "    %%pop/real 1;\n");
		  } else if (base_type == IVL_VT_QUEUE) {
			fprintf(vvp_out, "    %%queue/append_word 0;\n");
		  } else {
			fprintf(vvp_out, "    %%ix/load 3, %u, 0;\n", idx);
			fprintf(vvp_out, "    %%set/dar/obj/real 3;\n");
			fprintf(vvp_out, "    %%pop/real 1;\n");
		  }
	    }
	    break;
	  case IVL_VT_STRING:
	    for (unsigned idx = 0; idx < ivl_expr_parms(ex); idx += 1) {
		  draw_eval_string(ivl_expr_parm(ex, idx));
		  if (idx >= max_elems) {
			fprintf(vvp_out, "    %%pop/str 1;\n");
		  } else if (base_type == IVL_VT_QUEUE) {
			fprintf(vvp_out, "    %%queue/append_word 0;\n");
		  } else {
			fprintf(vvp_out, "    %%ix/load 3, %u, 0;\n", idx);
			fprintf(vvp_out, "    %%set/dar/obj/str 3;\n");
			fprintf(vvp_out, "    %%pop/str 1;\n");
		  }
	    }
	    break;
	  default:
	    fprintf(vvp_out, "; ERROR: eval_array_pattern_object: unsupported "
		             "element type %d\n", ivl_type_base(element_type));
	    errors += 1;
	    break;
      }

      return errors;
}

static int eval_class_new(ivl_expr_t ex)
{
      ivl_type_t class_type = ivl_expr_net_type(ex);
      fprintf(vvp_out, "    %%new/cobj C%p;\n", class_type);
      return 0;
}

static int eval_object_null(ivl_expr_t ex)
{
      (void)ex; /* Parameter is not used. */
      fprintf(vvp_out, "    %%null;\n");
      return 0;
}

/*
 * Push the object that holds the property prop: the class variable, or
 * in a nested path (a.b.c) the value of the base expression.
 */
void draw_property_object_base(ivl_expr_t prop)
{
      ivl_signal_t sig = ivl_expr_signal(prop);
      if (sig)
	    fprintf(vvp_out, "    %%load/obj v%p_0;\n", sig);
      else
	    vvp_errors += draw_eval_object(ivl_expr_oper2(prop));
}

/*
 * The class type of the object that holds the property prop.
 */
ivl_type_t property_object_type(ivl_expr_t prop)
{
      ivl_signal_t sig = ivl_expr_signal(prop);
      if (sig)
	    return ivl_signal_net_type(sig);
      return ivl_expr_net_type(ivl_expr_oper2(prop));
}

static int eval_object_property(ivl_expr_t expr)
{
      unsigned pidx = ivl_expr_property_idx(expr);

      int idx = 0;
      ivl_expr_t idx_expr = 0;

	/* If there is an array index expression, then this is an
	   array'ed property, and we need to calculate the index for
	   the expression. */
      if ( (idx_expr = ivl_expr_oper1(expr)) ) {
	    idx = allocate_word();
	    draw_eval_expr_into_integer(idx_expr, idx);
      }

      draw_property_object_base(expr);
      fprintf(vvp_out, "    %%prop/obj %u, %d; eval_object_property\n", pidx, idx);
      fprintf(vvp_out, "    %%pop/obj 1, 1;\n");

      if (idx != 0) clr_word(idx);
      return 0;
}

static int eval_object_shallowcopy(ivl_expr_t ex)
{
      int errors = 0;
      ivl_expr_t dest = ivl_expr_oper1(ex);
      ivl_expr_t src  = ivl_expr_oper2(ex);

      errors += draw_eval_object(dest);
      errors += draw_eval_object(src);

	/* The %scopy opcode pops the top of the object stack as the
	   source object, and shallow-copies it to the new top, the
	   destination object. The destination is left on the top of
	   the stack. */
      fprintf(vvp_out, "    %%scopy;\n");

      return errors;
}

static int eval_object_signal(ivl_expr_t expr)
{
      ivl_signal_t sig = ivl_expr_signal(expr);

	/* Simple case: This is a simple variable. Generate a load
	   statement to load the string into the stack. */
      if (ivl_signal_dimensions(sig) == 0) {
	    fprintf(vvp_out, "    %%load/obj v%p_0;\n", sig);
	    return 0;
      }

	/* There is a word select expression, so load the index into a
	   register and load from the array. */
      ivl_expr_t word_ex = ivl_expr_oper1(expr);
      int word_ix = allocate_word();
      draw_eval_expr_into_integer(word_ex, word_ix);
      fprintf(vvp_out, "    %%load/obja v%p, %d;\n", sig, word_ix);
      clr_word(word_ix);

      return 0;
}

/*
 * Load a word of a dynamic array or queue of class handles.
 */
static int eval_object_darray_word(ivl_expr_t ex)
{
      ivl_expr_t sub = ivl_expr_oper1(ex);
      if (ivl_expr_type(sub) != IVL_EX_SIGNAL) {
	    fprintf(vvp_out, "; ERROR: eval_object_darray_word: Invalid sub-expression type %d\n",
		    ivl_expr_type(sub));
	    return 1;
      }
      ivl_signal_t sig = ivl_expr_signal(sub);
      draw_eval_expr_into_integer(ivl_expr_oper2(ex), 3);
      fprintf(vvp_out, "    %%load/dar/obj v%p_0;\n", sig);
      return 0;
}

static int eval_object_queue_pop(ivl_expr_t ex)
{
      const char*fb = strcmp(ivl_expr_name(ex), "$ivl_queue_method$pop_back") == 0 ?
		      "b" : "f";
      ivl_expr_t arg = ivl_expr_parm(ex, 0);
      if (ivl_expr_type(arg) != IVL_EX_SIGNAL) {
	    fprintf(vvp_out, "; ERROR: eval_object_queue_pop: Invalid argument type %d\n",
		    ivl_expr_type(arg));
	    return 1;
      }
      fprintf(vvp_out, "    %%qpop/%s/obj v%p_0;\n", fb, ivl_expr_signal(arg));
      return 0;
}

/*
 * A word of an associative array of objects (class handles or virtual
 * interfaces).
 */
static int eval_object_select(ivl_expr_t ex)
{
      ivl_expr_t base = ivl_expr_oper1(ex);
      ivl_expr_t word = ivl_expr_oper2(ex);
      if (word && ivl_expr_type(base) == IVL_EX_SIGNAL) {
	    ivl_signal_t sig = ivl_expr_signal(base);
	    if (ivl_type_assoc_kind(ivl_signal_net_type(sig)) != IVL_ASSOC_NONE) {
		  draw_eval_darray_word(sig, word, 3, DARRAY_WORD_READ);
		  fprintf(vvp_out, "    %%load/dar/obj v%p_0;\n", sig);
		  return 0;
	    }
      }
      if (ivl_expr_value(ex) == IVL_VT_CLASS)
	    return eval_object_darray_word(ex);
      fprintf(vvp_out, "; ERROR: draw_eval_object: Invalid select type %d\n",
	      ivl_expr_value(ex));
      return 1;
}

static int eval_object_ufunc(ivl_expr_t ex)
{
      draw_ufunc_object(ex);
      return 0;
}

static unsigned queue_unique_src_elem_wid(ivl_expr_t arg)
{
      ivl_type_t src_q = 0;
      if (ivl_expr_type(arg) == IVL_EX_PROPERTY) {
	    unsigned pidx = ivl_expr_property_idx(arg);
	    src_q = ivl_type_prop_type(property_object_type(arg), pidx);
      } else if (ivl_expr_type(arg) == IVL_EX_SIGNAL) {
	    src_q = ivl_signal_net_type(ivl_expr_signal(arg));
      } else {
	    return 0;
      }
      if (ivl_type_base(src_q) == IVL_VT_QUEUE ||
	  ivl_type_base(src_q) == IVL_VT_DARRAY ||
	  ivl_type_array_words(src_q) > 0) {
	    ivl_type_t elem = ivl_type_element(src_q);
	    if (elem == 0) return 0;
	    return ivl_type_packed_width(elem);
      }
      return 0;
}

/* True when the queue/darray element behind arg is a signed vector. */
static int queue_arg_element_signed(ivl_expr_t arg)
{
      ivl_type_t src_q = 0;
      if (ivl_expr_type(arg) == IVL_EX_PROPERTY) {
	    unsigned pidx = ivl_expr_property_idx(arg);
	    src_q = ivl_type_prop_type(property_object_type(arg), pidx);
      } else if (ivl_expr_type(arg) == IVL_EX_SIGNAL) {
	    src_q = ivl_signal_net_type(ivl_expr_signal(arg));
      } else {
	    return 0;
      }
      if (ivl_type_base(src_q) != IVL_VT_QUEUE &&
	  ivl_type_base(src_q) != IVL_VT_DARRAY &&
	  ivl_type_array_words(src_q) == 0)
	    return 0;

      ivl_type_t elem = ivl_type_element(src_q);
      if (elem == 0) return 0;
      ivl_variable_type_t et = ivl_type_base(elem);
      if (et != IVL_VT_BOOL && et != IVL_VT_LOGIC) return 0;
      return ivl_type_signed(elem);
}

/*
 * Emit a queue locator opcode. Plain signal uses `op_v`; class property
 * uses `op_prop_v`. Returning a queue object leaves it on the object stack.
 *
 * Note: opcode names are still type-specific (vec4) for this slice. Future
 * real/string/class support should prefer parameterized opcodes or typed
 * helpers rather than cloning this table per element type.
 */
static int emit_queue_locator_opcode(ivl_expr_t arg, unsigned elem_wid,
				     const char* op_v, const char* op_prop_v)
{
      if (ivl_expr_type(arg) == IVL_EX_PROPERTY) {
	    unsigned pidx = ivl_expr_property_idx(arg);
	    draw_property_object_base(arg);
	    fprintf(vvp_out, "    %s %u, %u;\n", op_prop_v, pidx, elem_wid);
	    fprintf(vvp_out, "    %%pop/obj 1, 1;\n");
      } else {
	    ivl_signal_t sig = ivl_expr_signal(arg);
	    fprintf(vvp_out, "    %s v%p_0, %u;\n", op_v, sig, elem_wid);
      }
      return 0;
}

static int eval_queue_method_unique(ivl_expr_t expr)
{
      static const struct {
	    const char* name;
	    const char* op_v;
	    const char* op_prop_v;
      } table[] = {
	    { "$ivl_queue_method$unique",
	      "%queue/unique/v", "%queue/unique/prop/v" },
	    { "$ivl_queue_method$unique_index",
	      "%queue/unique/index/v", "%queue/unique/index/prop/v" },
	    { "$ivl_queue_method$min",
	      "%queue/min/v", "%queue/min/prop/v" },
	    { "$ivl_queue_method$max",
	      "%queue/max/v", "%queue/max/prop/v" },
      };

      const char* name = ivl_expr_name(expr);
      ivl_expr_t arg = ivl_expr_parm(expr, 0);
      unsigned elem_wid = queue_unique_src_elem_wid(arg);
      if (elem_wid == 0) return 1;

      for (unsigned idx = 0; idx < sizeof table / sizeof table[0]; idx += 1) {
	    if (strcmp(name, table[idx].name) == 0) {
		  const char* op_v = table[idx].op_v;
		  const char* op_prop_v = table[idx].op_prop_v;
		  char op_v_s[64];
		  char op_prop_s[64];
		  int is_minmax = (strcmp(name, "$ivl_queue_method$min") == 0 ||
				   strcmp(name, "$ivl_queue_method$max") == 0);
		  if (is_minmax && queue_arg_element_signed(arg)) {
			snprintf(op_v_s, sizeof op_v_s, "%s/s", op_v);
			snprintf(op_prop_s, sizeof op_prop_s, "%s/s", op_prop_v);
			op_v = op_v_s;
			op_prop_v = op_prop_s;
		  }
		  return emit_queue_locator_opcode(arg, elem_wid,
						   op_v, op_prop_v);
	    }
      }
      return 1;
}

/*
 * Array locator methods with `with (predicate)` — parms:
 *   0: queue, 1: predicate, 2: item ivl_signal, 3: index ivl_signal
 */
enum queue_locator_with_mode_e {
      QUEUE_WITH_FIND,
      QUEUE_WITH_FIND_INDEX,
      QUEUE_WITH_FIND_FIRST,
      QUEUE_WITH_FIND_FIRST_INDEX,
      QUEUE_WITH_FIND_LAST,
      QUEUE_WITH_FIND_LAST_INDEX,
      QUEUE_WITH_MIN,
      QUEUE_WITH_MAX,
      QUEUE_WITH_UNIQUE,
      QUEUE_WITH_UNIQUE_INDEX,
      QUEUE_WITH_SORT_KEYS,
      UPARR_WITH_SUM,
      UPARR_WITH_PRODUCT,
      UPARR_WITH_AND,
      UPARR_WITH_OR,
      UPARR_WITH_XOR
};

static enum queue_locator_with_mode_e queue_locator_with_mode_from_name(
    const char* name)
{
      if (strcmp(name, "$ivl_queue_method$find_with") == 0) {
	    return QUEUE_WITH_FIND;
      } else if (strcmp(name, "$ivl_queue_method$find_index_with") == 0) {
	    return QUEUE_WITH_FIND_INDEX;
      } else if (strcmp(name, "$ivl_queue_method$find_first_with") == 0) {
	    return QUEUE_WITH_FIND_FIRST;
      } else if (strcmp(name, "$ivl_queue_method$find_first_index_with") == 0) {
	    return QUEUE_WITH_FIND_FIRST_INDEX;
      } else if (strcmp(name, "$ivl_queue_method$find_last_with") == 0) {
	    return QUEUE_WITH_FIND_LAST;
      } else if (strcmp(name, "$ivl_queue_method$find_last_index_with") == 0) {
	    return QUEUE_WITH_FIND_LAST_INDEX;
      } else if (strcmp(name, "$ivl_queue_method$min_with") == 0) {
	    return QUEUE_WITH_MIN;
      } else if (strcmp(name, "$ivl_queue_method$max_with") == 0) {
	    return QUEUE_WITH_MAX;
      } else if (strcmp(name, "$ivl_queue_method$unique_with") == 0) {
	    return QUEUE_WITH_UNIQUE;
      } else if (strcmp(name, "$ivl_queue_method$unique_index_with") == 0) {
	    return QUEUE_WITH_UNIQUE_INDEX;
      } else if (strcmp(name, "$ivl_queue_method$sum_with") == 0) {
	    return UPARR_WITH_SUM;
      } else if (strcmp(name, "$ivl_queue_method$product_with") == 0) {
	    return UPARR_WITH_PRODUCT;
      } else if (strcmp(name, "$ivl_queue_method$and_with") == 0) {
	    return UPARR_WITH_AND;
      } else if (strcmp(name, "$ivl_queue_method$or_with") == 0) {
	    return UPARR_WITH_OR;
      } else if (strcmp(name, "$ivl_queue_method$xor_with") == 0) {
	    return UPARR_WITH_XOR;
      }
      return (enum queue_locator_with_mode_e) -1;
}

static int queue_with_reverse(enum queue_locator_with_mode_e mode)
{
      return mode == QUEUE_WITH_FIND_LAST ||
	     mode == QUEUE_WITH_FIND_LAST_INDEX;
}

static int queue_with_multi(enum queue_locator_with_mode_e mode)
{
      return mode == QUEUE_WITH_FIND ||
	     mode == QUEUE_WITH_FIND_INDEX ||
	     mode == QUEUE_WITH_MIN ||
	     mode == QUEUE_WITH_MAX ||
	     mode == QUEUE_WITH_UNIQUE ||
	     mode == QUEUE_WITH_UNIQUE_INDEX ||
	     mode == QUEUE_WITH_SORT_KEYS ||
	     mode == UPARR_WITH_SUM ||
	     mode == UPARR_WITH_PRODUCT ||
	     mode == UPARR_WITH_AND ||
	     mode == UPARR_WITH_OR ||
	     mode == UPARR_WITH_XOR;
}

static int queue_with_expr_value(enum queue_locator_with_mode_e mode)
{
      return mode == UPARR_WITH_SUM || mode == UPARR_WITH_PRODUCT ||
	     mode == UPARR_WITH_AND || mode == UPARR_WITH_OR ||
	     mode == UPARR_WITH_XOR ||
	     mode == QUEUE_WITH_UNIQUE || mode == QUEUE_WITH_UNIQUE_INDEX ||
	     mode == QUEUE_WITH_SORT_KEYS;
}

static int queue_with_as_index(enum queue_locator_with_mode_e mode)
{
      return mode == QUEUE_WITH_FIND_INDEX ||
	     mode == QUEUE_WITH_FIND_FIRST_INDEX ||
	     mode == QUEUE_WITH_FIND_LAST_INDEX ||
	     mode == QUEUE_WITH_UNIQUE_INDEX;
}


/* On predicate match: append value/index and continue or stop. */
static void emit_queue_with_on_match(enum queue_locator_with_mode_e mode,
				     ivl_signal_t item_sig, int i_reg,
				     unsigned elem_wid, unsigned match_lab,
				     int is_real, int is_string)
{
      int multi = queue_with_multi(mode);
      int as_index = queue_with_as_index(mode);
      unsigned word_wid = (is_real || is_string) ? 0 : elem_wid;
      const char* empty_type = as_index ? "vec4"
	    : (is_real ? "real" : (is_string ? "string" : "vec4"));

      if (!multi) {
	    fprintf(vvp_out, "    %%queue/new_empty %d, \"%s\";\n",
	            as_index ? 32 : elem_wid, empty_type);
      }
      if (as_index) {
	    fprintf(vvp_out, "    %%push/ix/vec4 %d, 32, 1;\n", i_reg);
	    fprintf(vvp_out, "    %%queue/append_word 32;\n");
      } else {
	    if (is_real) {
		  fprintf(vvp_out, "    %%load/real v%p_0;\n", item_sig);
	    } else if (is_string) {
		  fprintf(vvp_out, "    %%load/str v%p_0;\n", item_sig);
	    } else {
		  fprintf(vvp_out, "    %%load/vec4 v%p_0;\n", item_sig);
	    }
	    fprintf(vvp_out, "    %%queue/append_word %u;\n", word_wid);
      }
      fprintf(vvp_out, "    %%jmp T_%u.%u;\n", thread_count, match_lab);
}

static void emit_queue_with_init_index(int reverse, int i_reg, int n_reg)
{
      if (!reverse) {
	    fprintf(vvp_out, "    %%ix/load %d, 0, 0;\n", i_reg);
	    fprintf(vvp_out, "    %%flag_set/imm 4, 0;\n");
      } else {
	    fprintf(vvp_out, "    %%ix/load %d, 0, 0;\n", i_reg);
	    fprintf(vvp_out, "    %%ix/mov %d, %d;\n", i_reg, n_reg);
	    fprintf(vvp_out, "    %%ix/sub %d, 1, 0;\n", i_reg);
      }
}

static void emit_queue_with_loop_test(int reverse, int i_reg, int n_reg,
				      unsigned lab_loop_end)
{
      if (!reverse) {
	    fprintf(vvp_out, "    %%cmpix/ltu %d, %d;\n", i_reg, n_reg);
	    fprintf(vvp_out, "    %%jmp/0 T_%u.%u, 4;\n", thread_count,
		    lab_loop_end);
      } else {
	    fprintf(vvp_out, "    %%cmpix/slt0 %d;\n", i_reg);
	    fprintf(vvp_out, "    %%jmp/1 T_%u.%u, 4;\n", thread_count,
		    lab_loop_end);
      }
}

static void emit_queue_with_step_index(int reverse, int i_reg, unsigned lab_top)
{
      if (!reverse) {
	    fprintf(vvp_out, "    %%ix/add %d, 1, 0;\n", i_reg);
      } else {
	    fprintf(vvp_out, "    %%ix/sub %d, 1, 0;\n", i_reg);
      }
      fprintf(vvp_out, "    %%jmp T_%u.%u;\n", thread_count, lab_top);
}

static void emit_queue_with_finish(enum queue_locator_with_mode_e mode,
				   int is_prop, unsigned elem_wid,
				   int is_real, int is_string, int item_signed,
				   ivl_expr_t qarg, unsigned src_elem_wid,
				   ivl_variable_type_t key_type)
{
      const char* tcode = is_real ? "r" : (is_string ? "s" : "v");
      if (mode == QUEUE_WITH_UNIQUE || mode == QUEUE_WITH_UNIQUE_INDEX) {
	    /* The temporary queue holds the with-expression values. Group by
	       key value and keep the first element of each group. */
	    if (mode == QUEUE_WITH_UNIQUE_INDEX) {
		  if (key_type == IVL_VT_REAL) {
			fprintf(vvp_out, "    %%queue/unique/index/obj/r;\n");
		  } else if (key_type == IVL_VT_STRING) {
			fprintf(vvp_out, "    %%queue/unique/index/obj/s;\n");
		  } else {
			fprintf(vvp_out, "    %%queue/unique/index/obj/v %u;\n",
				elem_wid);
		  }
	    } else if (is_prop) {
		  fprintf(vvp_out, "    %%queue/unique/with/prop/v %u, %u, %u;\n",
			  ivl_expr_property_idx(qarg), src_elem_wid, elem_wid);
	    } else {
		  fprintf(vvp_out, "    %%queue/unique/with/v v%p_0, %u, %u;\n",
			  ivl_expr_signal(qarg), src_elem_wid, elem_wid);
	    }
	    if (is_prop) {
		  fprintf(vvp_out, "    %%pop/obj 1, 1;\n");
	    }
	    return;
      }
      if (mode == QUEUE_WITH_MIN || mode == QUEUE_WITH_MAX) {
	    const char* opname = (mode == QUEUE_WITH_MIN) ? "min" : "max";
	    const char* sfx = (item_signed && !is_real && !is_string) ? "/s" : "";
	    fprintf(vvp_out, "    %%queue/%s/obj/%s%s %u;\n", opname, tcode,
		    sfx, elem_wid);
	    if (is_prop) {
		  fprintf(vvp_out, "    %%pop/obj 1, 1;\n");
	    }
	    return;
      }
      if (mode == UPARR_WITH_SUM) {
	    if (is_real) {
		  fprintf(vvp_out, "    %%uparr/sum/obj/r;\n");
	    } else {
		  fprintf(vvp_out, "    %%uparr/sum/obj/v %u;\n", elem_wid);
	    }
	    if (is_prop) {
		  fprintf(vvp_out, "    %%pop/obj 1, 0;\n");
	    }
	    return;
      }
      if (mode == UPARR_WITH_PRODUCT) {
	    if (is_real) {
		  fprintf(vvp_out, "    %%uparr/product/obj/r;\n");
	    } else {
		  fprintf(vvp_out, "    %%uparr/product/obj/v %u;\n", elem_wid);
	    }
	    if (is_prop) {
		  fprintf(vvp_out, "    %%pop/obj 1, 0;\n");
	    }
	    return;
      }
      if (mode == UPARR_WITH_AND || mode == UPARR_WITH_OR ||
	  mode == UPARR_WITH_XOR) {
	    const char* opname = (mode == UPARR_WITH_AND) ? "and"
		  : (mode == UPARR_WITH_OR) ? "or" : "xor";
	    fprintf(vvp_out, "    %%uparr/%s/obj/v %u;\n", opname, elem_wid);
	    if (is_prop) {
		  fprintf(vvp_out, "    %%pop/obj 1, 0;\n");
	    }
	    return;
      }
      if (queue_with_multi(mode)) {
	    if (is_prop) {
		  fprintf(vvp_out, "    %%pop/obj 1, 1;\n");
	    }
	    return;
      }
      const char* empty_type = queue_with_as_index(mode) ? "vec4"
	    : (is_real ? "real" : (is_string ? "string" : "vec4"));
      fprintf(vvp_out, "    %%queue/new_empty %d, \"%s\";\n",
              queue_with_as_index(mode) ? 32 : elem_wid, empty_type);
      if (is_prop) {
	    fprintf(vvp_out, "    %%pop/obj 1, 1;\n");
      }
}

static int eval_queue_with(enum queue_locator_with_mode_e mode,
			   ivl_expr_t qarg, ivl_expr_t pred,
			   ivl_expr_t item, ivl_expr_t idx_arg,
			   ivl_expr_t base_arg)
{
      ivl_signal_t item_sig = ivl_expr_signal(item);
      unsigned elem_wid = queue_unique_src_elem_wid(qarg);
      ivl_variable_type_t elem_base = ivl_signal_data_type(item_sig);
      int item_is_real = (elem_base == IVL_VT_REAL);
      int is_string = (elem_base == IVL_VT_STRING);
      if (elem_wid == 0 && !item_is_real && !is_string) return 1;
      int item_signed = 0;
      if (!item_is_real && !is_string) {
	    item_signed = ivl_type_signed(ivl_signal_net_type(item_sig)) ? 1 : 0;
      }

      if (is_string && (mode == UPARR_WITH_SUM || mode == UPARR_WITH_PRODUCT))
	    return 1;
      /* The iterator keeps the element type even for a real reduction. */
      int fixed_reduction = base_arg &&
	    (mode == UPARR_WITH_SUM || mode == UPARR_WITH_PRODUCT ||
	     mode == UPARR_WITH_AND || mode == UPARR_WITH_OR ||
	     mode == UPARR_WITH_XOR);
      int is_real = fixed_reduction
	    ? ((mode == UPARR_WITH_SUM || mode == UPARR_WITH_PRODUCT) &&
	       ivl_expr_value(pred) == IVL_VT_REAL)
	    : (item_is_real ||
	       ((mode == UPARR_WITH_SUM || mode == UPARR_WITH_PRODUCT) &&
		ivl_expr_value(pred) == IVL_VT_REAL));
      /* Both unique and sort collect keys with their own width and type. */
      int has_key = (mode == QUEUE_WITH_UNIQUE ||
		     mode == QUEUE_WITH_UNIQUE_INDEX ||
		     mode == QUEUE_WITH_SORT_KEYS);
      ivl_variable_type_t key_type = has_key ? ivl_expr_value(pred)
	    : IVL_VT_NO_TYPE;
      int key_is_real = key_type == IVL_VT_REAL;
      int key_is_string = key_type == IVL_VT_STRING;
      unsigned val_wid = elem_wid;
      if (has_key || (queue_with_expr_value(mode) && !is_real && !is_string))
	    val_wid = ivl_expr_width(pred);
      unsigned word_wid = (item_is_real || is_string) ? 0
	    : (has_key ? elem_wid : val_wid);
      unsigned empty_wid = queue_with_as_index(mode) ? 32
	    : ((is_real || is_string) ? 0 : val_wid);
      const char* empty_type = queue_with_as_index(mode) ? "vec4"
	    : (is_real ? "real" : (is_string ? "string" : "vec4"));
      if (has_key) {
	    empty_wid = (key_is_real || key_is_string) ? 0 : val_wid;
	    empty_type = key_is_real ? "real"
		  : (key_is_string ? "string" : "vec4");
      }

      int i_reg = allocate_word();
      int n_reg = allocate_word();
      unsigned lab_top = local_count++;
      unsigned lab_loop_end = local_count++;
      unsigned lab_nom = local_count++;
      unsigned lab_found = local_count++;
      unsigned lab_end = local_count++;
      int reverse = queue_with_reverse(mode);
      int multi = queue_with_multi(mode);
      int is_prop = (ivl_expr_type(qarg) == IVL_EX_PROPERTY);
      /* First/last stop label: property path needs an extra pop. */
      unsigned stop_lab = is_prop ? lab_found : lab_end;
      unsigned match_lab = multi ? lab_nom : stop_lab;

      if (is_prop) {
	    unsigned pidx = ivl_expr_property_idx(qarg);
	    draw_property_object_base(qarg);
	    fprintf(vvp_out, "    %%prop/queue/size %u;\n", pidx);
	    fprintf(vvp_out, "    %%ix/vec4/s %d;\n", n_reg);
	    if (multi) {
		  fprintf(vvp_out, "    %%queue/new_empty %u, \"%s\";\n",
		          empty_wid, empty_type);
	    }
	    emit_queue_with_init_index(reverse, i_reg, n_reg);
	    fprintf(vvp_out, "T_%u.%u ; queue with loop\n", thread_count, lab_top);
	    emit_queue_with_loop_test(reverse, i_reg, n_reg, lab_loop_end);
	    /* cmpix leaves flag 4 set; %queue/word* uses flag 4 for X push */
	    fprintf(vvp_out, "    %%flag_set/imm 4, 0;\n");
	    fprintf(vvp_out, "    %%queue/word/prop %u, %u, %d;\n", pidx,
		    word_wid, i_reg);
      } else {
	    ivl_signal_t sig = ivl_expr_signal(qarg);
	    fprintf(vvp_out, "    %%queue/size v%p_0;\n", sig);
	    fprintf(vvp_out, "    %%ix/vec4/s %d;\n", n_reg);
	    if (multi) {
		  fprintf(vvp_out, "    %%queue/new_empty %u, \"%s\";\n",
		          empty_wid, empty_type);
	    }
	    emit_queue_with_init_index(reverse, i_reg, n_reg);
	    fprintf(vvp_out, "T_%u.%u ; queue with loop (var)\n", thread_count,
		    lab_top);
	    emit_queue_with_loop_test(reverse, i_reg, n_reg, lab_loop_end);
	    fprintf(vvp_out, "    %%flag_set/imm 4, 0;\n");
	    fprintf(vvp_out, "    %%queue/word v%p_0, %u, %d;\n", sig, word_wid,
		    i_reg);
      }

      if (item_is_real) {
	    fprintf(vvp_out, "    %%store/real v%p_0;\n", item_sig);
      } else if (is_string) {
	    fprintf(vvp_out, "    %%store/str v%p_0;\n", item_sig);
      } else {
	    fprintf(vvp_out, "    %%store/vec4 v%p_0, 0, %u;\n", item_sig,
		    elem_wid);
      }
      if (idx_arg) {
	    fprintf(vvp_out, "    %%push/ix/vec4 %d, 32, 1;\n", i_reg);
	    if (base_arg) {
		  draw_eval_vec4(base_arg);
		  fprintf(vvp_out, "    %%add;\n");
	    }
	    fprintf(vvp_out, "    %%store/vec4 v%p_0, 0, 32;\n",
		    ivl_expr_signal(idx_arg));
      }

      if (queue_with_expr_value(mode)) {
	    int val_real = has_key ? key_is_real : is_real;
	    if (val_real) {
		  draw_eval_real(pred);
	    } else if (key_is_string) {
		  draw_eval_string(pred);
	    } else {
		  draw_eval_vec4(pred);
	    }
	    fprintf(vvp_out, "    %%queue/append_word %u;\n", empty_wid);
	    fprintf(vvp_out, "    %%jmp T_%u.%u;\n", thread_count, lab_nom);
      } else {
	    int pf = draw_eval_condition(pred);
	    fprintf(vvp_out, "    %%jmp/0 T_%u.%u, %d;\n", thread_count, lab_nom, pf);
	    clr_flag(pf);
	    emit_queue_with_on_match(mode, item_sig, i_reg, elem_wid, match_lab,
				     is_real, is_string);
      }

      fprintf(vvp_out, "T_%u.%u ; nomatch\n", thread_count, lab_nom);
      emit_queue_with_step_index(reverse, i_reg, lab_top);

      if (is_prop) {
	    fprintf(vvp_out, "T_%u.%u ; found (queue prop)\n", thread_count,
		    lab_found);
	    fprintf(vvp_out, "    %%pop/obj 1, 1;\n");
	    fprintf(vvp_out, "    %%jmp T_%u.%u;\n", thread_count, lab_end);

	    fprintf(vvp_out, "T_%u.%u ; loop end (prop)\n", thread_count,
		    lab_loop_end);
	    emit_queue_with_finish(mode, 1, val_wid, is_real, is_string,
				   item_signed, qarg, elem_wid, key_type);
	    fprintf(vvp_out, "T_%u.%u ; with end (prop)\n", thread_count, lab_end);
      } else {
	    fprintf(vvp_out, "T_%u.%u ; loop end (var)\n", thread_count,
		    lab_loop_end);
	    emit_queue_with_finish(mode, 0, val_wid, is_real, is_string,
				   item_signed, qarg, elem_wid, key_type);
	    fprintf(vvp_out, "T_%u.%u ; with end (var)\n", thread_count, lab_end);
      }

      clr_word(i_reg);
      clr_word(n_reg);
      return 0;
}

static int eval_queue_method_find_with(ivl_expr_t expr)
{
      const char* name = ivl_expr_name(expr);
      unsigned nparms = ivl_expr_parms(expr);
      if (nparms != 4 && nparms != 5) return 1;
      if (strncmp(name, "$ivl_queue_method$",
		  sizeof("$ivl_queue_method$") - 1) != 0) return 1;
      if (strstr(name, "_with") == 0) return 1;

      enum queue_locator_with_mode_e mode =
	    queue_locator_with_mode_from_name(name);
      if ((int) mode < 0) return 1;
      ivl_expr_t base_arg = (nparms == 5) ? ivl_expr_parm(expr, 4) : 0;
      return eval_queue_with(mode, ivl_expr_parm(expr, 0), ivl_expr_parm(expr, 1),
			     ivl_expr_parm(expr, 2), ivl_expr_parm(expr, 3),
			     base_arg);
}

int draw_queue_sort_keys(ivl_statement_t net)
{
      return eval_queue_with(QUEUE_WITH_SORT_KEYS,
			     ivl_stmt_parm(net, 0), ivl_stmt_parm(net, 1),
			     ivl_stmt_parm(net, 2), 0, 0);
}

/*
 * Collect the sort keys for a fixed-size unpacked array sort with an
 * iterator variable. The word access is the same as an indexed read of
 * the array; the key queue is then consumed by %array/sort/key.
 */
int draw_fixed_array_sort_keys(ivl_statement_t net)
{
      ivl_expr_t aexpr = ivl_stmt_parm(net, 0);
      ivl_expr_t pred = ivl_stmt_parm(net, 1);
      ivl_expr_t item = ivl_stmt_parm(net, 2);
      ivl_signal_t sig = ivl_expr_signal(aexpr);
      ivl_signal_t item_sig = ivl_expr_signal(item);

      ivl_variable_type_t elem_base = ivl_signal_data_type(item_sig);
      int is_real = (elem_base == IVL_VT_REAL);
      int is_string = (elem_base == IVL_VT_STRING);
      unsigned elem_wid = 0;
      if (!is_real && !is_string)
	    elem_wid = ivl_type_packed_width(ivl_signal_net_type(sig));

      int key_is_real = ivl_expr_value(pred) == IVL_VT_REAL;
      int key_is_string = ivl_expr_value(pred) == IVL_VT_STRING;
      unsigned val_wid = ivl_expr_width(pred);
      unsigned empty_wid = (key_is_real || key_is_string) ? 0 : val_wid;
      const char*empty_type = key_is_real ? "real"
	    : (key_is_string ? "string" : "vec4");
      unsigned count = ivl_signal_array_count(sig);

      int i_reg = allocate_word();
      int n_reg = allocate_word();
      unsigned lab_top = local_count++;
      unsigned lab_loop_end = local_count++;

      fprintf(vvp_out, "    %%queue/new_empty %u, \"%s\";\n", empty_wid, empty_type);
      fprintf(vvp_out, "    %%ix/load %d, 0, 0;\n", i_reg);
      fprintf(vvp_out, "    %%flag_set/imm 4, 0;\n");
      fprintf(vvp_out, "    %%ix/load %d, %u, 0;\n", n_reg, count);
      fprintf(vvp_out, "T_%u.%u ; fixed array sort with loop\n", thread_count, lab_top);
      fprintf(vvp_out, "    %%cmpix/ltu %d, %d;\n", i_reg, n_reg);
      fprintf(vvp_out, "    %%jmp/0 T_%u.%u, 4;\n", thread_count, lab_loop_end);
      fprintf(vvp_out, "    %%flag_set/imm 4, 0;\n");

      if (is_real)
	    fprintf(vvp_out, "    %%load/ar v%p, %d;\n", sig, i_reg);
      else if (is_string)
	    fprintf(vvp_out, "    %%load/stra v%p, %d;\n", sig, i_reg);
      else
	    fprintf(vvp_out, "    %%load/vec4a v%p, %d;\n", sig, i_reg);

      if (is_real)
	    fprintf(vvp_out, "    %%store/real v%p_0;\n", item_sig);
      else if (is_string)
	    fprintf(vvp_out, "    %%store/str v%p_0;\n", item_sig);
      else
	    fprintf(vvp_out, "    %%store/vec4 v%p_0, 0, %u;\n", item_sig, elem_wid);

      if (key_is_real) draw_eval_real(pred);
      else if (key_is_string) draw_eval_string(pred);
      else draw_eval_vec4(pred);
      fprintf(vvp_out, "    %%queue/append_word %u;\n",
	      (key_is_real || key_is_string) ? 0 : val_wid);

      fprintf(vvp_out, "    %%ix/add %d, 1, 0;\n", i_reg);
      fprintf(vvp_out, "    %%jmp T_%u.%u;\n", thread_count, lab_top);
      fprintf(vvp_out, "T_%u.%u ; fixed array with loop end\n", thread_count,
	      lab_loop_end);

      clr_word(i_reg);
      clr_word(n_reg);
      return 0;
}


/*
 * Emit reductions for $ivl_array_method$* on fixed-size unpacked arrays.
 * The elements (or their with-clause values) are collected into a queue
 * and reduced with the existing %uparr opcodes.
 */
static int fixed_array_method_op(const char*name, char*opname, size_t len,
                                 int*is_with)
{
      static const char*prefix = "$ivl_array_method$";
      size_t plen = strlen(prefix);
      if (strncmp(name, prefix, plen) != 0) return 1;
      const char*rest = name + plen;
      const char*w = strstr(rest, "_with");
      if (w) {
	    if (strcmp(w, "_with") != 0) return 1;
	    *is_with = 1;
	    size_t n = (size_t)(w - rest);
	    if (n + 1 > len) return 1;
	    memcpy(opname, rest, n);
	    opname[n] = 0;
      } else {
	    *is_with = 0;
	    if (strlen(rest) + 1 > len) return 1;
	    strcpy(opname, rest);
      }
      if (strcmp(opname, "sum") != 0 && strcmp(opname, "product") != 0 &&
	  strcmp(opname, "and") != 0 && strcmp(opname, "or") != 0 &&
	  strcmp(opname, "xor") != 0)
	    return 1;
      return 0;
}

static void emit_fixed_array_reduce_loop(int is_real, ivl_signal_t sig,
					ivl_expr_t item, ivl_expr_t pred,
					ivl_expr_t idx_arg,
					unsigned elem_wid, unsigned val_wid,
					const char*opname)
{
      ivl_signal_t item_sig = item ? ivl_expr_signal(item) : 0;
      ivl_signal_t idx_sig = idx_arg ? ivl_expr_signal(idx_arg) : 0;
      int real_element = ivl_signal_data_type(sig) == IVL_VT_REAL;
      unsigned count = ivl_signal_array_count(sig);
      int i_reg = allocate_word();
      int n_reg = allocate_word();
      unsigned lab_top = local_count++;
      unsigned lab_loop_end = local_count++;

      fprintf(vvp_out, "    %%queue/new_empty %u, \"%s\";\n",
	      is_real ? 0 : val_wid, is_real ? "real" : "vec4");
      fprintf(vvp_out, "    %%ix/load %d, 0, 0;\n", i_reg);
      fprintf(vvp_out, "    %%flag_set/imm 4, 0;\n");
      fprintf(vvp_out, "    %%ix/load %d, %u, 0;\n", n_reg, count);
      fprintf(vvp_out, "T_%u.%u ; fixed array reduction loop\n",
	      thread_count, lab_top);
      fprintf(vvp_out, "    %%cmpix/ltu %d, %d;\n", i_reg, n_reg);
      fprintf(vvp_out, "    %%jmp/0 T_%u.%u, 4;\n", thread_count, lab_loop_end);
      fprintf(vvp_out, "    %%flag_set/imm 4, 0;\n");
      if (real_element)
	    fprintf(vvp_out, "    %%load/ar v%p, %d;\n", sig, i_reg);
      else
	    fprintf(vvp_out, "    %%load/vec4a v%p, %d;\n", sig, i_reg);
      if (item) {
	    if (real_element)
		  fprintf(vvp_out, "    %%store/real v%p_0;\n", item_sig);
	    else
		  fprintf(vvp_out, "    %%store/vec4 v%p_0, 0, %u;\n", item_sig,
			  elem_wid);
	    if (idx_sig) {
		  unsigned base = (unsigned)ivl_signal_array_base(sig);
		  fprintf(vvp_out, "    %%push/ix/vec4 %d, 32, 1;\n", i_reg);
		  if (base != 0)
			fprintf(vvp_out, "    %%addi %u, 0, 32;\n", base);
		  fprintf(vvp_out, "    %%store/vec4 v%p_0, 0, 32;\n", idx_sig);
	    }
	    if (is_real)
		  draw_eval_real(pred);
	    else
		  draw_eval_vec4(pred);
      }
      fprintf(vvp_out, "    %%queue/append_word %u;\n", is_real ? 0 : val_wid);
      fprintf(vvp_out, "    %%ix/add %d, 1, 0;\n", i_reg);
      fprintf(vvp_out, "    %%jmp T_%u.%u;\n", thread_count, lab_top);
      fprintf(vvp_out, "T_%u.%u ; fixed array reduction loop end\n",
	      thread_count, lab_loop_end);
      if (is_real)
	    fprintf(vvp_out, "    %%uparr/%s/obj/r;\n", opname);
      else
	    fprintf(vvp_out, "    %%uparr/%s/obj/v %u;\n", opname, val_wid);
      clr_word(i_reg);
      clr_word(n_reg);
}

int draw_fixed_array_method_sfunc(ivl_expr_t expr)
{
      char opname[16];
      int is_with = 0;
      if (fixed_array_method_op(ivl_expr_name(expr), opname, sizeof opname,
				&is_with))
	    return 1;

      int is_real = (ivl_expr_value(expr) == IVL_VT_REAL);
      if (is_real && strcmp(opname, "sum") != 0 &&
	  strcmp(opname, "product") != 0)
	    return 1;

      if (is_with) {
	    if (ivl_expr_parms(expr) != 4) return 1;
	    ivl_expr_t aexpr = ivl_expr_parm(expr, 0);
	    ivl_expr_t pred = ivl_expr_parm(expr, 1);
	    ivl_expr_t item = ivl_expr_parm(expr, 2);
	    ivl_expr_t idx_arg = ivl_expr_parm(expr, 3);
	    ivl_signal_t sig = ivl_expr_signal(aexpr);
	    ivl_signal_t item_sig = ivl_expr_signal(item);
	    if (!sig || !item_sig) return 1;
	    unsigned elem_wid = ivl_expr_width(item);
	    unsigned val_wid = is_real ? 0 : ivl_expr_width(pred);
	    emit_fixed_array_reduce_loop(is_real, sig, item, pred, idx_arg,
					 elem_wid, val_wid, opname);
	    return 0;
      }

      if (ivl_expr_parms(expr) != 1) return 1;
      ivl_expr_t aexpr = ivl_expr_parm(expr, 0);
      ivl_signal_t sig = ivl_expr_signal(aexpr);
      if (!sig) return 1;
      unsigned wid = is_real ? 0 : ivl_expr_width(expr);
      emit_fixed_array_reduce_loop(is_real, sig, 0, 0, 0, wid, wid, opname);
      return 0;
}

static int eval_queue_method_find(ivl_expr_t expr)
{
      static const struct {
	    const char* name;
	    const char* op_v;
	    const char* op_prop_v;
      } table[] = {
	    { "$ivl_queue_method$find",
	      "%queue/find/v", "%queue/find/prop/v" },
	    { "$ivl_queue_method$find_index",
	      "%queue/find/index/v", "%queue/find/index/prop/v" },
	    { "$ivl_queue_method$find_first",
	      "%queue/find_first/v", "%queue/find_first/prop/v" },
	    { "$ivl_queue_method$find_first_index",
	      "%queue/find_first/index/v", "%queue/find_first/index/prop/v" },
	    { "$ivl_queue_method$find_last",
	      "%queue/find_last/v", "%queue/find_last/prop/v" },
	    { "$ivl_queue_method$find_last_index",
	      "%queue/find_last/index/v", "%queue/find_last/index/prop/v" },
      };

      const char* name = ivl_expr_name(expr);
      if ((ivl_expr_parms(expr) == 4 || ivl_expr_parms(expr) == 5) &&
	  strstr(ivl_expr_name(expr), "_with") != 0) {
	    return eval_queue_method_find_with(expr);
      }

      ivl_expr_t qarg = ivl_expr_parm(expr, 0);
      ivl_expr_t carg = ivl_expr_parm(expr, 1);
      unsigned elem_wid = queue_unique_src_elem_wid(qarg);
      if (elem_wid == 0) return 1;

      draw_eval_vec4(carg);

      for (unsigned idx = 0; idx < sizeof table / sizeof table[0]; idx += 1) {
	    if (strcmp(name, table[idx].name) == 0) {
		  return emit_queue_locator_opcode(qarg, elem_wid,
						   table[idx].op_v,
						   table[idx].op_prop_v);
	    }
      }
      return 1;
}

int draw_queue_method_find_sfunc(ivl_expr_t expr)
{
      return eval_queue_method_find(expr);
}

/*
 * Q[a:b]: push the queue, then the (64 bit) bounds, and let %qslice
 * build the sliced copy.
 */
static int eval_queue_slice(ivl_expr_t expr)
{
      int errors = draw_eval_object(ivl_expr_parm(expr, 0));
      draw_eval_vec4(ivl_expr_parm(expr, 1));
      draw_eval_vec4(ivl_expr_parm(expr, 2));
      fprintf(vvp_out, "    %%qslice;\n");
      return errors;
}

/*
 * An unpacked array concatenation with queue or dynamic array items: build
 * a new queue, appending each element item and the elements of each array
 * item in order. The store to the target handles bounded queues.
 */
static int eval_unpacked_concat(ivl_expr_t expr)
{
      int errors = 0;
      ivl_type_t element_type = ivl_type_element(ivl_expr_net_type(expr));
      ivl_variable_type_t elem_base = ivl_type_base(element_type);
      unsigned elem_wid = 0;
      const char*elem_kind;
      switch (elem_base) {
	  case IVL_VT_BOOL:
	  case IVL_VT_LOGIC:
	    elem_kind = "vec4";
	    elem_wid = ivl_type_packed_width(element_type);
	    break;
	  case IVL_VT_REAL:
	    elem_kind = "real";
	    break;
	  case IVL_VT_STRING:
	    elem_kind = "string";
	    break;
	  default:
	    fprintf(vvp_out, "; ERROR: eval_unpacked_concat: unsupported "
		    "element type\n");
	    return 1;
      }

      fprintf(vvp_out, "    %%queue/new_empty %u, \"%s\";\n",
	      elem_wid, elem_kind);
      for (unsigned idx = 0 ; idx < ivl_expr_parms(expr) ; idx += 1) {
	    ivl_expr_t item = ivl_expr_parm(expr, idx);
	    switch (ivl_expr_value(item)) {
		case IVL_VT_QUEUE:
		case IVL_VT_DARRAY:
		  errors += draw_eval_object(item);
		  fprintf(vvp_out, "    %%queue/append_obj;\n");
		  continue;
		default:
		  break;
	    }
	    switch (elem_base) {
		case IVL_VT_REAL:
		  draw_eval_real(item);
		  break;
		case IVL_VT_STRING:
		  draw_eval_string(item);
		  break;
		default:
		  draw_eval_vec4(item);
		  break;
	    }
	    fprintf(vvp_out, "    %%queue/append_word %u;\n", elem_wid);
      }

      if (ivl_type_base(ivl_expr_net_type(expr)) == IVL_VT_DARRAY) {
	    char type_code[32];
	    darray_type_code(element_type, type_code, sizeof type_code);
	    fprintf(vvp_out, "    %%darray/copy \"%s\";\n", type_code);
      }
      return errors;
}

static void eval_object_alternative(ivl_expr_t ex)
{
      vvp_errors += draw_eval_object(ex);
}

int draw_eval_object(ivl_expr_t ex)
{
      switch (ivl_expr_type(ex)) {

	  case IVL_EX_NEW:
	    switch (ivl_expr_value(ex)) {
		case IVL_VT_CLASS:
		  return eval_class_new(ex);
		case IVL_VT_DARRAY:
		  return eval_darray_new(ex);
		default:
		  fprintf(vvp_out, "; ERROR: draw_eval_object: Invalid type (%d) for <new>\n",
			  ivl_expr_value(ex));
		  return 0;
	    }

	  case IVL_EX_NULL:
	    return eval_object_null(ex);

	  case IVL_EX_PROPERTY:
	    return eval_object_property(ex);

	  case IVL_EX_SCOPE:
	      /* An interface instance that is assigned to a virtual
		 interface. */
	    fprintf(vvp_out, "    %%scope/vif S_%p;\n", ivl_expr_scope(ex));
	    return 0;

	  case IVL_EX_SELECT:
	    return eval_object_select(ex);

	  case IVL_EX_SHALLOWCOPY:
	    return eval_object_shallowcopy(ex);

	  case IVL_EX_SIGNAL:
	    return eval_object_signal(ex);

	  case IVL_EX_TERNARY:
	    if (ivl_expr_value(ex) != IVL_VT_CLASS) {
		  fprintf(vvp_out, "; ERROR: draw_eval_object: Invalid type (%d) for ?:\n",
			  ivl_expr_value(ex));
		  return 1;
	    }
	    draw_eval_ternary(ex, eval_object_alternative, "%blend/obj");
	    return 0;

	  case IVL_EX_UFUNC:
	    return eval_object_ufunc(ex);

	  case IVL_EX_ARRAY_PATTERN:
	    return eval_array_pattern_object(ex);

	  case IVL_EX_SFUNC:
	    /* Queue locator `with` may report IVL_VT_DARRAY in ivl; handle by name. */
	    if ((ivl_expr_parms(ex) == 4 || ivl_expr_parms(ex) == 5) &&
		strncmp(ivl_expr_name(ex), "$ivl_queue_method$",
		       sizeof("$ivl_queue_method$") - 1) == 0 &&
		strstr(ivl_expr_name(ex), "_with") != 0) {
		  if (draw_queue_method_find_sfunc(ex) == 0) return 0;
	    }
	    if (strcmp(ivl_expr_name(ex), "$ivl_queue_method$slice") == 0)
		  return eval_queue_slice(ex);
	    if (strcmp(ivl_expr_name(ex), "$ivl_unpacked_concat") == 0)
		  return eval_unpacked_concat(ex);
	    if (ivl_expr_value(ex) == IVL_VT_CLASS &&
		(strcmp(ivl_expr_name(ex), "$ivl_queue_method$pop_back") == 0 ||
		 strcmp(ivl_expr_name(ex), "$ivl_queue_method$pop_front") == 0))
		  return eval_object_queue_pop(ex);
	    if (ivl_expr_value(ex) == IVL_VT_QUEUE ||
		ivl_expr_value(ex) == IVL_VT_DARRAY) {
		  if (eval_queue_method_unique(ex) == 0) return 0;
		  if (eval_queue_method_find(ex) == 0) return 0;
	    }
	    fprintf(vvp_out, "; ERROR: draw_eval_object: unsupported IVL_EX_SFUNC "
	                     "for object context\n");
	    return 1;

	  default:
	    fprintf(vvp_out, "; ERROR: draw_eval_object: Invalid expression type %d\n", ivl_expr_type(ex));
	    return 1;

      }
}

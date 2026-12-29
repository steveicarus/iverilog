/*
 * Copyright (c) 1999-2026 Stephen Williams (steve@icarus.com)
 * Copyright CERN 2013 / Stephen Williams (steve@icarus.com)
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

# include "config.h"
# include  <algorithm>
# include  <string>
# include  <typeinfo>
# include  <cstdlib>
# include  <cstring>
# include  <climits>
# include  <cctype>
# include "compiler.h"

# include  "PPackage.h"
# include  "pform.h"
# include  "netlist.h"
# include  "netclass.h"
# include  "PClass.h"
# include  "netenum.h"
# include  "netparray.h"
# include  "netvector.h"
# include  "discipline.h"
# include  "netmisc.h"
# include  "netdarray.h"
# include  "netqueue.h"
# include  "netstruct.h"
# include  "netscalar.h"
# include  "util.h"
# include  "ivl_assert.h"
# include  "map_named_args.h"
# include  "HName.h"
# include  "netvector.h"

using namespace std;

static netqueue_t ivl_queue_unique_index_ret(&netvector_t::atom2s32, -1);

static bool method_supports_integral(ivl_type_t mt)
{
      ivl_variable_type_t bt = mt->base_type();
      return bt == IVL_VT_BOOL || bt == IVL_VT_LOGIC;
}

static bool method_supports_real(ivl_type_t mt)
{
      ivl_variable_type_t bt = mt->base_type();
      return bt == IVL_VT_REAL;
}

/* One argument: value to match using == (same as find with (item == arg)). */
static NetExpr* elab_queue_locator_cmp_arg(Design* des, NetScope* scope,
					   const LineInfo& loc,
					   const vector<named_pexpr_t>& parms,
					   ivl_type_t element_type)
{
      if (parms.size() != 1) {
	    cerr << loc.get_fileline() << ": error: Array locator method requires "
		    "exactly one argument (value to compare using ==)." << endl;
	    des->errors += 1;
	    return 0;
      }
      const named_pexpr_t& arg = parms.front();
      if (arg.parm == 0) {
	    cerr << loc.get_fileline() << ": error: Missing argument to array locator method."
		 << endl;
	    des->errors += 1;
	    return 0;
      }
      unsigned ew = ivl_type_packed_width(element_type);
      return elab_and_eval(des, scope, arg.parm, (int)ew, false, false,
			   ivl_type_base(element_type));
}

NetNet* make_array_method_iterator(NetScope*scope, const LineInfo&loc,
				    ivl_type_t item_type, perm_string item_name)
{
      static unsigned with_scope_counter = 0;
      char buf[64];
      snprintf(buf, sizeof buf, "$ivl_qwith%u", with_scope_counter++);
      NetScope* ws = new NetScope(scope, hname_t(lex_strings.make(buf)),
				  NetScope::BEGIN_END);
      ws->set_line(&loc);

      NetNet*item = new NetNet(ws, item_name, NetNet::REG, item_type);
      item->set_line(loc);
      item->local_flag(true);
      return item;
}

static NetNet* make_fixed_array_iterator(NetScope*scope, const LineInfo&loc,
					 ivl_type_t element_type, NetNet*&index_net)
{
      NetNet*item = make_array_method_iterator(scope, loc, element_type,
					       perm_string::literal("item"));
      index_net = new NetNet(item->scope(), perm_string::literal("$ivl_array_index"),
			     NetNet::REG, &netvector_t::atom2s32);
      index_net->set_line(loc);
      index_net->local_flag(true);
      return item;
}

static NetNet* fixed_array_index(const symbol_search_results&sr)
{
      if (!sr.net || !sr.net->local_flag() || sr.net->name() != "item" ||
	  sr.path_tail.size() != 1 || sr.path_tail.front().name != "index" ||
	  !sr.path_head.back().index.empty())
	    return nullptr;
      return sr.net->scope()->find_signal(perm_string::literal("$ivl_array_index"));
}

static bool lookup_ident(const PEIdent*id, Design*des, NetScope*scope,
			 symbol_search_results&sr)
{
      const auto&path = id->path();
      bool found = symbol_search(id, des, scope, path, id->lexical_pos(), &sr);
      if (path.size() == 0 || path.back().name != "index") return found;

	// Keep bare index as a fallback only when no user declaration is visible.
      NetNet*idx = fixed_array_index(sr);
      if (!found && path.size() == 1 && !path.is_scoped()) {
	      // A queue index was visible even inside a nested fixed-array method.
	    for (NetScope*cur = scope ; cur && !idx ; cur = cur->parent())
		  idx = cur->find_signal(perm_string::literal("$ivl_queue_index"));
	    if (!idx)
		  idx = scope->find_signal(perm_string::literal("$ivl_array_index"));
      }
      if (!idx) return found;

      sr.net = idx;
      sr.scope = idx->scope();
      sr.type = idx->net_type();
      sr.path_head = path.name;
      sr.path_tail.clear();
      return true;
}

static NetNet* make_queue_iterator(NetScope*scope, const LineInfo&loc,
				   ivl_type_t element_type, NetNet*&index_net)
{
      ivl_variable_type_t ebase = ivl_type_base(element_type);
      ivl_type_t item_type = element_type;
      if (ebase == IVL_VT_REAL) {
	    item_type = &netreal_t::type_real;
      } else if (type_is_vectorable(ebase) && element_type->get_scalar()) {
	      // Keep item[0] valid for scalar elements.
	    item_type = new netvector_t(ebase, 0, 0,
					ivl_type_signed(element_type));
      }
      NetNet*item_net = make_array_method_iterator(scope, loc, item_type,
						   perm_string::literal("item"));
      NetScope*ws = item_net->scope();

      index_net = new NetNet(ws, perm_string::literal("$ivl_queue_index"),
			     NetNet::REG, &netvector_t::atom2s32);
      index_net->set_line(loc);
      index_net->local_flag(true);
      return item_net;
}

static bool reduction_uses_with_type(const PExpr*expr, unsigned element_width,
				     perm_string method)
{
      if (expr->expr_type() == IVL_VT_REAL)
	    return method == "sum" || method == "product";

	// Preserve the element width for one-bit predicates used as counts.
      unsigned width = expr->expr_width();
      return (expr->expr_type() == IVL_VT_BOOL || expr->expr_type() == IVL_VT_LOGIC)
	  && (width > 1 || width >= element_width);
}

/* Elaborate `with (expr)` for array locator methods: implicit item/index nets. */
static NetExpr* elab_queue_locator_with_predicate(
    Design* des, NetScope* scope, const LineInfo& loc,
    PExpr* with_expr, NetExpr* queue_arg, ivl_type_t element_type,
    ivl_type_t result_type, perm_string method_suffix,
    NetNet*item_net = nullptr, NetNet*index_net = nullptr)
{
      unsigned ew = ivl_type_packed_width(element_type);
      bool is_real = ivl_type_base(element_type) == IVL_VT_REAL;
      bool sized = item_net && item_net->scope()->parent() == scope;
      if (!sized)
	    item_net = make_queue_iterator(scope, loc, element_type, index_net);
      NetScope*ws = item_net->scope();
      bool use_with_type = false;

      NetExpr* pred = 0;
      if (method_suffix == "unique" || method_suffix == "unique_index") {
	    /* The expression is the uniqueness key: keep its own width and
	       four-state value, so X and Z form their own groups. */
	    pred = elab_and_eval(des, ws, with_expr, -1, false, false,
				 IVL_VT_NO_TYPE);
      } else if (method_suffix == "sum" || method_suffix == "product" ||
	  method_suffix == "and" || method_suffix == "or" ||
	  method_suffix == "xor") {
	    if (is_real) {
		  pred = elab_and_eval(des, ws, with_expr, 1, false, false,
				       IVL_VT_REAL);
	    } else {
		  if (!sized) {
			PExpr::width_mode_t mode = PExpr::SIZED;
			with_expr->test_width(des, ws, mode);
		  }
		  use_with_type = reduction_uses_with_type(with_expr, ew,
							   method_suffix);
		  pred = use_with_type
		       ? elab_and_eval(des, ws, with_expr, -1)
		       : elab_and_eval(des, ws, with_expr, (int)ew, false, false,
				       ivl_type_base(element_type));
	    }
      } else {
	    pred = elab_and_eval(des, ws, with_expr, 1, false, false,
				 IVL_VT_BOOL);
      }
      if (!pred) return 0;

      perm_string sfunc_name;
      if (method_suffix == "find") {
	    sfunc_name = lex_strings.make("$ivl_queue_method$find_with");
      } else if (method_suffix == "find_index") {
	    sfunc_name = lex_strings.make("$ivl_queue_method$find_index_with");
      } else if (method_suffix == "find_first") {
	    sfunc_name = lex_strings.make("$ivl_queue_method$find_first_with");
      } else if (method_suffix == "find_first_index") {
	    sfunc_name = lex_strings.make("$ivl_queue_method$find_first_index_with");
      } else if (method_suffix == "find_last") {
	    sfunc_name = lex_strings.make("$ivl_queue_method$find_last_with");
      } else if (method_suffix == "find_last_index") {
	    sfunc_name = lex_strings.make("$ivl_queue_method$find_last_index_with");
      } else if (method_suffix == "unique") {
	    sfunc_name = lex_strings.make("$ivl_queue_method$unique_with");
      } else if (method_suffix == "unique_index") {
	    sfunc_name = lex_strings.make("$ivl_queue_method$unique_index_with");
      } else if (method_suffix == "min") {
	    sfunc_name = lex_strings.make("$ivl_queue_method$min_with");
      } else if (method_suffix == "max") {
	    sfunc_name = lex_strings.make("$ivl_queue_method$max_with");
      } else if (method_suffix == "sum") {
	    sfunc_name = lex_strings.make("$ivl_queue_method$sum_with");
      } else if (method_suffix == "product") {
	    sfunc_name = lex_strings.make("$ivl_queue_method$product_with");
      } else if (method_suffix == "and") {
	    sfunc_name = lex_strings.make("$ivl_queue_method$and_with");
      } else if (method_suffix == "or") {
	    sfunc_name = lex_strings.make("$ivl_queue_method$or_with");
      } else if (method_suffix == "xor") {
	    sfunc_name = lex_strings.make("$ivl_queue_method$xor_with");
      } else {
	    cerr << loc.get_fileline() << ": sorry: " << method_suffix
		 << "() with a `with` clause is not yet supported." << endl;
	    des->errors += 1;
	    return 0;
      }

      if (use_with_type && pred->expr_type() == IVL_VT_REAL) {
	    result_type = &netreal_t::type_real;
      } else if (use_with_type) {
	    unsigned pw = pred->expr_width();
	    result_type = new netvector_t(pred->expr_type(), (long)pw - 1, 0,
					  pred->has_sign());
      }

      NetESFunc* out = new NetESFunc(sfunc_name, result_type, 4);
      out->set_line(loc);
      out->parm(0, queue_arg);
      out->parm(1, pred);
      out->parm(2, new NetESignal(item_net));
      out->parm(3, new NetESignal(index_net));
      return out;
}

bool is_array_locator_method(perm_string name)
{
      return name == "find" || name == "find_index" ||
	     name == "find_first" || name == "find_first_index" ||
	     name == "find_last" || name == "find_last_index" ||
	     name == "unique" || name == "unique_index" ||
	     name == "min" || name == "max";
}

static bool locator_returns_indices(perm_string name)
{
      return name == "find_index" || name == "find_first_index" ||
	     name == "find_last_index" || name == "unique_index";
}

/*
 * Elaborate unique* / find* on a queue or dynamic array expression.
 * value_queue_type is the result type for value-returning find/unique
 * (typically the array own queue/darray type).
 */
static NetExpr* elab_array_locator_method(Design* des, NetScope* scope,
					  const LineInfo& loc,
					  perm_string method_name,
					  NetExpr* array_arg,
					  ivl_type_t element_type,
					  ivl_type_t value_queue_type,
					  const vector<named_pexpr_t>& parms,
					  PExpr* with_expr, const char* kind)
{
      bool is_find = method_name == "find" || method_name == "find_index" ||
	    method_name == "find_first" || method_name == "find_first_index" ||
	    method_name == "find_last" || method_name == "find_last_index";
      bool is_agg = method_name == "unique" ||
	    method_name == "unique_index" ||
	    method_name == "min" || method_name == "max";
      ivl_variable_type_t ebase = ivl_type_base(element_type);
      bool elem_ok = method_supports_integral(element_type) ||
	    ((is_find || is_agg) && with_expr &&
	     (ebase == IVL_VT_REAL || ebase == IVL_VT_STRING));
      if (!elem_ok) {
	    cerr << loc.get_fileline() << ": sorry: " << kind << " "
		 << method_name << "() for this element type ("
		 << *element_type << ") is not yet supported." << endl;
	    des->errors += 1;
	    return 0;
      }

      ivl_type_t result_type = locator_returns_indices(method_name)
	    ? static_cast<ivl_type_t>(&ivl_queue_unique_index_ret)
	    : value_queue_type;

      char sfunc[64];
      snprintf(sfunc, sizeof sfunc, "$ivl_queue_method$%s", method_name.str());

      bool no_arg = method_name == "unique" || method_name == "unique_index" ||
		    method_name == "min" || method_name == "max";

      if (with_expr) {
	    if (!parms.empty()) {
		  cerr << loc.get_fileline() << ": error: array locator "
		       << "`with` clause cannot be combined with a "
		       << "method argument." << endl;
		  des->errors += 1;
		  return 0;
	    }
	    return elab_queue_locator_with_predicate(des, scope, loc, with_expr,
						     array_arg, element_type,
						     result_type, method_name);
      }

      if (no_arg) {
	    if (parms.size() != 0) {
		  cerr << loc.get_fileline() << ": error: " << method_name
		       << "() method takes no arguments" << endl;
		  des->errors += 1;
	    }
	    NetESFunc*sys_expr = new NetESFunc(sfunc, result_type, 1);
	    sys_expr->set_line(loc);
	    sys_expr->parm(0, array_arg);
	    return sys_expr;
      }

      NetExpr* cmp = elab_queue_locator_cmp_arg(des, scope, loc, parms,
						element_type);
      if (!cmp) return 0;
      NetESFunc*sys_expr = new NetESFunc(sfunc, result_type, 2);
      sys_expr->set_line(loc);
      sys_expr->parm(0, array_arg);
      sys_expr->parm(1, cmp);
      return sys_expr;
}

bool is_array_reduction_method(perm_string name)
{
      return name == "sum" || name == "product" ||
             name == "and" || name == "or" || name == "xor";
}

bool is_array_ordering_method(perm_string name)
{
      return name == "reverse" || name == "sort" ||
	     name == "rsort" || name == "shuffle";
}

/*
 * Elaborate sum()/product() on a queue or dynamic array expression.
 * Returns an integral value with the element type/width.
 */
static NetExpr* elab_array_reduction_method_real(Design* des, NetScope* scope,
                                                 const LineInfo& loc,
                                                 perm_string method_name,
                                                 NetExpr* array_arg,
                                                 ivl_type_t element_type,
                                                 const vector<named_pexpr_t>& parms,
                                                 PExpr* with_expr)
{
      if (method_name != "product" && method_name != "sum") {
	    cerr << loc.get_fileline() << ": error: " << method_name
		 << "() reduction does not support a real element type."
		 << endl;
	    des->errors += 1;
	    return 0;
      }

      char sfunc[64];
      snprintf(sfunc, sizeof sfunc, "$ivl_uparr_method$%s_real", method_name.str());

      if (with_expr) {
	    if (!parms.empty()) {
		  cerr << loc.get_fileline() << ": error: array locator "
		       << "`with` clause cannot be combined with a "
		       << "method argument." << endl;
		  des->errors += 1;
		  return 0;
	    }
	    return elab_queue_locator_with_predicate(des, scope, loc, with_expr,
						     array_arg, element_type,
						     element_type, method_name);
      }

      if (parms.size() != 0) {
	    cerr << loc.get_fileline() << ": error: " << method_name
		 << "() method takes no arguments" << endl;
	    des->errors += 1;
      }
      NetESFunc*sys_expr = new NetESFunc(sfunc, element_type, 1);
      sys_expr->set_line(loc);
      sys_expr->parm(0, array_arg);
      return sys_expr;
}

/* Elaborate a reduction on a queue or dynamic array. */
static NetExpr* elab_array_reduction_method(Design* des, NetScope* scope,
					    const LineInfo& loc,
					    perm_string method_name,
					    NetExpr* array_arg,
					    ivl_type_t element_type,
					    const vector<named_pexpr_t>& parms,
					    PExpr* with_expr, const char* kind,
					    NetNet*item, NetNet*index)
{
      if (element_type->base_type() == IVL_VT_STRING) {
	    cerr << loc.get_fileline() << ": error: "  << method_name
		 << "() reduction does not support a string element type."
		 << endl;
	    des->errors += 1;
	    return 0;
      }

      if (element_type->base_type() == IVL_VT_REAL) {
	    return elab_array_reduction_method_real(des, scope, loc,
	                                            method_name, array_arg,
	                                            element_type, parms,
	                                            with_expr);
      }

      if (!method_supports_integral(element_type)) {
	    cerr << loc.get_fileline() << ": sorry: " << kind << " "
		 << method_name << "() for this element type ("
		 << *element_type << ") is not yet supported." << endl;
	    des->errors += 1;
	    return 0;
      }

      char sfunc[64];
      snprintf(sfunc, sizeof sfunc, "$ivl_uparr_method$%s", method_name.str());

      if (with_expr) {
	    if (!parms.empty()) {
		  cerr << loc.get_fileline() << ": error: array locator "
		       << "`with` clause cannot be combined with a "
		       << "method argument." << endl;
		  des->errors += 1;
		  return 0;
	    }
	    return elab_queue_locator_with_predicate(des, scope, loc, with_expr,
						     array_arg, element_type,
						     element_type, method_name, item, index);
      }

      if (parms.size() != 0) {
	    cerr << loc.get_fileline() << ": error: " << method_name
		 << "() method takes no arguments" << endl;
	    des->errors += 1;
      }
      NetESFunc*sys_expr = new NetESFunc(sfunc, element_type, 1);
      sys_expr->set_line(loc);
      sys_expr->parm(0, array_arg);
      return sys_expr;
}

bool type_is_vectorable(ivl_variable_type_t type)
{
      switch (type) {
	  case IVL_VT_BOOL:
	  case IVL_VT_LOGIC:
	    return true;
	  default:
	    return false;
      }
}

/*
 * For a().b()… call chains, find the class type of the prefix expression
 * (the value before the final ".method(args)").
 */
static const netclass_t* resolve_call_chain_prefix_class(Design*des, NetScope*scope,
							 PECallFunction* link)
{
      if (link == 0) return 0;

      if (link->peek_chain_prefix() == 0) {
	    symbol_search_results sr;
	    if (!symbol_search(link, des, scope, link->peek_path(),
			       link->lexical_pos(), &sr,
			       SYMBOL_SEARCH_ALLOW_FORWARD_REFERENCE)) {
		  return 0;
		}
	    if (!sr.is_scope() || sr.scope->type() != NetScope::FUNC) {
		  return 0;
		}
	    NetFuncDef* fundef = sr.scope->func_def();
	    ivl_assert(*link, fundef);
	    NetScope* dscope = fundef->scope();
	    const NetNet* res = dscope->find_signal(dscope->basename());
	    if (res == 0) return 0;
	    return dynamic_cast<const netclass_t*>(res->net_type());
      }

      PECallFunction* inner = dynamic_cast<PECallFunction*>(
	    const_cast<PExpr*>(link->peek_chain_prefix()));
      if (inner == 0) return 0;

      const netclass_t* recv_class = resolve_call_chain_prefix_class(des, scope, inner);
      if (recv_class == 0) return 0;

      perm_string mname = peek_tail_name(link->peek_path());
      NetScope* mscope = recv_class->method_from_name(mname);
      if (mscope == 0) return 0;
      const NetFuncDef* mdef = mscope->func_def();
      if (mdef == 0) return 0;
      const NetNet* mres = mscope->find_signal(mscope->basename());
      if (mres == 0) return 0;
      return dynamic_cast<const netclass_t*>(mres->net_type());
}

static ivl_nature_t find_access_function(const pform_scoped_name_t &path)
{
      if (path.is_scoped() || path.name.size() != 1) return nullptr;
      return access_function_nature[peek_tail_name(path)];
}

/*
 * Look at the signal to see if there is already a branch that
 * connects the sig to the gnd. If there is, then return it. If not,
 * return 0.
 */
static NetBranch* find_existing_implicit_branch(NetNet*sig, NetNet*gnd)
{
      Nexus*nex = sig->pin(0).nexus();
      for (Link*cur = nex->first_nlink() ; cur ; cur = cur->next_nlink()) {
	    if (cur->is_equal(sig->pin(0)))
		  continue;

	    if (cur->get_pin() != 0)
		  continue;

	    NetBranch*tmp = dynamic_cast<NetBranch*> (cur->get_obj());
	    if (tmp == 0)
		  continue;

	    if (tmp->name())
		  continue;

	    if (tmp->pin(1).is_linked(gnd->pin(0)))
		  return tmp;
      }

      return 0;
}

NetExpr* elaborate_rval_expr(Design *des, NetScope *scope, ivl_type_t lv_net_type,
			     PExpr *expr, bool need_const, bool force_unsigned)
{
      return elaborate_rval_expr(des, scope, lv_net_type,
				 lv_net_type->base_type(),
				 lv_net_type->packed_width(),
				 expr, need_const, force_unsigned);
}

NetExpr* elaborate_rval_expr(Design*des, NetScope*scope, ivl_type_t lv_net_type,
			     ivl_variable_type_t lv_type, unsigned lv_width,
			     PExpr*expr, bool need_const, bool force_unsigned)
{
      if (debug_elaborate) {
	    cerr << expr->get_fileline() << ": elaborate_rval_expr: "
		 << "expr=" << *expr;
	    if (lv_net_type)
		  cerr << ", lv_net_type=" << *lv_net_type;
	    else
		  cerr << ", lv_net_type=<nil>";

	    cerr << ", lv_type=" << lv_type
		 << ", lv_width=" << lv_width
		 << endl;
      }

      NetExpr *rval;
      int context_wid = -1;
      bool typed_elab = false;

      switch (lv_type) {
	  case IVL_VT_DARRAY:
	  case IVL_VT_QUEUE:
	  case IVL_VT_CLASS:
	      // For these types, use a different elab_and_eval that
	      // uses the lv_net_type. We should eventually transition
	      // all the types to this new form.
	    typed_elab = true;
	    break;
	  case IVL_VT_REAL:
	  case IVL_VT_STRING:
	    break;
	  case IVL_VT_BOOL:
	  case IVL_VT_LOGIC:
            context_wid = lv_width;
	    break;
	  case IVL_VT_VOID:
	  case IVL_VT_NO_TYPE:
	  case IVL_VT_EVENT:
	    ivl_assert(*expr, 0);
	    break;
      }

	// If the target is an unpacked array we want full type checking,
	// regardless of the base type of the array.
      if (dynamic_cast<const netuarray_t *>(lv_net_type))
	    typed_elab = true;

	// Special case, PEAssignPattern is context dependend on the type and
	// always uses the typed elaboration
      if (dynamic_cast<PEAssignPattern*>(expr))
	    typed_elab = true;

      if (lv_net_type && typed_elab) {
	    rval = elab_and_eval(des, scope, expr, lv_net_type, need_const);
      } else {
	    rval = elab_and_eval(des, scope, expr, context_wid, need_const,
				 false, lv_type, force_unsigned, true);
      }

      if (rval == nullptr) return nullptr;

      const netenum_t *lval_enum = dynamic_cast<const netenum_t*>(lv_net_type);
      if (lval_enum) {
	    const netenum_t *rval_enum = rval->enumeration();
	    if (!rval_enum) {
	      cerr << expr->get_fileline() << ": error: "
			      "This assignment requires an explicit cast." << endl;
	      des->errors += 1;
	    } else if (!lval_enum->matches(rval_enum)) {
	      cerr << expr->get_fileline() << ": error: "
			      "Enumeration type mismatch in assignment." << endl;
	      des->errors += 1;
	    }
      }

      return rval;
}

/*
 * The actual argument for a ref formal is not copied into the formal,
 * so it must be a variable that the task or function can read and
 * write: a plain variable, or a property of a class object. The call
 * binds the formal to that variable (see tgt-vvp for how).
 */
NetExpr* elaborate_ref_argument(Design*des, NetScope*scope,
				const NetNet*formal, PExpr*expr)
{
      NetExpr*res = elab_sys_task_arg(des, scope, formal->name(), 0, expr);
      if (res == 0)
	    return 0;

	/* An element of an unpacked array and a bit or part select of a
	 * variable are legal actuals, but the formal can not be bound to
	 * them yet. A select of a net is still reported as a net below. */
      const NetESignal*sel_sig = dynamic_cast<const NetESignal*>(res);
      if (const NetESelect*esel = dynamic_cast<NetESelect*>(res))
	    sel_sig = dynamic_cast<const NetESignal*>(esel->sub_expr());
      if (sel_sig && sel_sig->sig()->type() == NetNet::REG &&
          (sel_sig != res || sel_sig->word_index() ||
	   sel_sig->sig()->unpacked_dimensions() > 0)) {
	    cerr << expr->get_fileline() << ": sorry: The actual argument "
		 << *expr << " for the ref argument `" << formal->name()
		 << "` is an unpacked array or an element, bit select "
		    "or part select of a variable, which is not supported yet." << endl;
	    des->errors += 1;
	    delete res;
	    return 0;
      }

      const NetNet*sig = 0;
      if (const NetESignal*esig = dynamic_cast<NetESignal*>(res)) {
	    if (!esig->word_index())
		  sig = esig->sig();
      } else if (const NetEProperty*eprop = dynamic_cast<NetEProperty*>(res)) {
	    if (!eprop->get_index()) {
		    // In a nested path (a.b.c) the variable is the head.
		  while (eprop && !eprop->get_sig())
			eprop = dynamic_cast<const NetEProperty*>(eprop->get_base());
		  if (eprop)
			sig = eprop->get_sig();
	    }
      }

      if (sig == 0 || sig->unpacked_dimensions() > 0) {
	    cerr << expr->get_fileline() << ": error: The actual argument for "
		    "the ref argument `" << formal->name()
		 << "` must be a variable, not " << *expr << "." << endl;
	    des->errors += 1;
	    delete res;
	    return 0;
      }

      if (dynamic_cast<NetESignal*>(res) && sig->type() != NetNet::REG) {
	    cerr << expr->get_fileline() << ": error: The actual argument for "
		    "the ref argument `" << formal->name()
		 << "` must be a variable, but `" << sig->name()
		 << "` is a net." << endl;
	    des->errors += 1;
	    delete res;
	    return 0;
      }

      if (!formal->net_type()->type_equivalent(res->net_type())) {
	    cerr << expr->get_fileline() << ": error: The actual argument "
		 << *expr << " does not have the same type as the ref argument `"
		 << formal->name() << "`." << endl;
	    des->errors += 1;
	    delete res;
	    return 0;
      }

      if (sig->get_const() && !formal->get_const()) {
	    cerr << expr->get_fileline() << ": error: The const variable `"
		 << sig->name() << "` can only be passed to a const ref argument."
		 << endl;
	    des->errors += 1;
	    delete res;
	    return 0;
      }

      if (dynamic_cast<NetESignal*>(res) && !formal->get_const() &&
	  sig->name() == perm_string::literal(THIS_TOKEN)) {
	    cerr << expr->get_fileline() << ": error: \"this\" can only be "
		 << "passed to a const ref argument, it is not assignable."
		 << endl;
	    des->errors += 1;
	    delete res;
	    return 0;
      }

      return res;
}

/*
 * The value of an output or inout formal of a function is copied to the
 * actual argument when the function returns, so the actual must be a
 * variable that can be written from the middle of an expression. A
 * plain variable and a word of an unpacked array are supported.
 */
NetExpr* elaborate_output_argument(Design*des, NetScope*scope,
				   const NetNet*formal, PExpr*expr)
{
      const char*dir = formal->port_type() == NetNet::PINOUT ? "inout"
							       : "output";

      if (formal->unpacked_dimensions() > 0) {
	    cerr << expr->get_fileline() << ": sorry: Unpacked array "
		 << dir << " arguments of functions (`" << formal->name()
		 << "`) are not supported yet." << endl;
	    des->errors += 1;
	    return 0;
      }

      NetExpr*res = elab_sys_task_arg(des, scope, formal->name(), 0, expr);
      if (res == 0)
	    return 0;

      const NetESignal*esig = dynamic_cast<const NetESignal*>(res);
      if (esig == 0) {
	    const NetESignal*sel_sig = 0;
	    if (const NetESelect*esel = dynamic_cast<NetESelect*>(res))
		  sel_sig = dynamic_cast<const NetESignal*>(esel->sub_expr());
	    if ((sel_sig && sel_sig->sig()->type() == NetNet::REG) ||
		dynamic_cast<NetEProperty*>(res)) {
		  cerr << expr->get_fileline() << ": sorry: The actual "
		       << "argument " << *expr << " for the " << dir
		       << " argument `" << formal->name() << "` of a "
		       << "function is a bit select, part select or class "
		       << "property, which is not supported yet." << endl;
	    } else {
		  cerr << expr->get_fileline() << ": error: The actual "
		       << "argument for the " << dir << " argument `"
		       << formal->name() << "` must be a variable, not "
		       << *expr << "." << endl;
	    }
	    des->errors += 1;
	    delete res;
	    return 0;
      }

      const NetNet*sig = esig->sig();
      if (sig->type() != NetNet::REG) {
	    cerr << expr->get_fileline() << ": error: The actual argument "
		 << "for the " << dir << " argument `" << formal->name()
		 << "` must be a variable, but `" << sig->name()
		 << "` is a net." << endl;
	    des->errors += 1;
	    delete res;
	    return 0;
      }

      if (sig->port_type() == NetNet::PREF) {
	    cerr << expr->get_fileline() << ": sorry: Passing the ref "
		 << "argument `" << sig->name() << "` on to the " << dir
		 << " argument `" << formal->name() << "` of a function is "
		 << "not supported yet." << endl;
	    des->errors += 1;
	    delete res;
	    return 0;
      }

      if (sig->unpacked_dimensions() > 0 && esig->word_index() == 0) {
	    cerr << expr->get_fileline() << ": sorry: Passing the unpacked "
		 << "array `" << sig->name() << "` to the " << dir
		 << " argument `" << formal->name() << "` of a function is "
		 << "not supported yet." << endl;
	    des->errors += 1;
	    delete res;
	    return 0;
      }

      if (sig->get_const() || sig->name() == perm_string::literal(THIS_TOKEN)) {
	    cerr << expr->get_fileline() << ": error: `" << sig->name()
		 << "` can not be passed to the " << dir << " argument `"
		 << formal->name() << "`, it is not assignable." << endl;
	    des->errors += 1;
	    delete res;
	    return 0;
      }

	/* The value is converted like in an assignment, which tgt-vvp
	   does for the vector types. Other types must match. */
      ivl_variable_type_t ftype = formal->net_type()->base_type();
      ivl_variable_type_t atype = res->net_type() ? res->net_type()->base_type()
						 : res->expr_type();
      bool fvec = ftype == IVL_VT_BOOL || ftype == IVL_VT_LOGIC;
      bool avec = atype == IVL_VT_BOOL || atype == IVL_VT_LOGIC;
      if (fvec != avec || (!fvec && ftype != atype) ||
	  ((ftype == IVL_VT_CLASS || ftype == IVL_VT_DARRAY ||
	    ftype == IVL_VT_QUEUE) &&
	   !formal->net_type()->type_equivalent(res->net_type()))) {
	    cerr << expr->get_fileline() << ": sorry: The actual argument "
		 << *expr << " does not have the same type as the " << dir
		 << " argument `" << formal->name() << "`. Converting "
		 << "between them is not supported yet." << endl;
	    des->errors += 1;
	    delete res;
	    return 0;
      }

	/* An enum variable can only be assigned a value of the same enum
	   type, and an inout argument also assigns the actual to the
	   formal. */
      const netenum_t*fenum = dynamic_cast<const netenum_t*>(formal->net_type());
      const netenum_t*aenum = res->enumeration();
      if ((aenum && !(fenum && aenum->matches(fenum))) ||
	  (fenum && !aenum && formal->port_type() == NetNet::PINOUT)) {
	    cerr << expr->get_fileline() << ": error: Passing " << *expr
		 << " to the " << dir << " argument `" << formal->name()
		 << "` requires an explicit cast." << endl;
	    des->errors += 1;
	    delete res;
	    return 0;
      }

      return res;
}

/*
 * If the mode is UPSIZE, make sure the final expression width is at
 * least integer_width, but return the calculated lossless width to
 * the caller.
 */
unsigned PExpr::fix_width_(width_mode_t mode)
{
      unsigned width = expr_width_;
      if ((mode == UPSIZE) && type_is_vectorable(expr_type_)
          && (width < integer_width))
            expr_width_ = integer_width;

      return width;
}

unsigned PExpr::test_width(Design*des, NetScope*, width_mode_t&)
{
      cerr << get_fileline() << ": internal error: I do not know how to"
	   << " test the width of this expression. " << endl;
      cerr << get_fileline() << ":               : Expression is: " << *this
	   << endl;
      des->errors += 1;
      return 1;
}

ivl_type_t PExpr::elaborate_type(
		Design *, NetScope *, type_elaboration_context_t) const
{
      return nullptr;
}

bool PExpr::test_type(Design *, NetScope *)
{
      return false;
}

NetExpr* PExpr::elaborate_expr(Design*des, NetScope*scope, ivl_type_t, unsigned flags) const
{
	// Fall back to the old method. Currently the new method won't be used
	// if the target is a vector type, so we can use an arbitrary width.
      return elaborate_expr(des, scope, 1, flags);
}


NetExpr* PExpr::elaborate_expr(Design*des, NetScope*, unsigned, unsigned) const
{
      cerr << get_fileline() << ": internal error: I do not know how to"
	   << " elaborate this expression. " << endl;
      cerr << get_fileline() << ":               : Expression is: " << *this
	   << endl;
      cerr << get_fileline() << ":               : Expression type: " << typeid(*this).name() << endl;
      des->errors += 1;
      return 0;
}

/*
 * For now, assume that assignment patterns are for dynamic
 * objects. This is not really true as this expression type, fully
 * supported, can assign to packed arrays and structs, unpacked arrays
 * and dynamic arrays.
 */
ivl_type_t PEAssignPattern::elaborate_pattern_type_(Design *des,
						    NetScope *scope) const
{
      if (!type_->test_type(des, scope)) {
	    cerr << get_fileline() << ": error: `" << *type_
		 << "` in a typed assignment pattern is not a type." << endl;
	    des->errors++;
	    return nullptr;
      }
      return type_->elaborate_type(des, scope);
}

unsigned PEAssignPattern::test_width(Design *des, NetScope *scope,
				     width_mode_t&)
{
      if (type_) {
	    auto type = elaborate_pattern_type_(des, scope);
	    if (!type)
		  return 0;
	    if (type->packed() && type->packed_width() > 0) {
		  expr_type_  = type->base_type();
		  expr_width_ = type->packed_width();
		  min_width_  = expr_width_;
		  signed_flag_= type->get_signed();
		  return expr_width_;
	    }
      }
      expr_type_  = IVL_VT_DARRAY;
      expr_width_ = 1;
      min_width_  = 1;
      signed_flag_= false;
      return 1;
}

/*
 * A default value is applied to the elements of a struct or array, but a
 * simple bit vector (a single packed dimension) takes it as a whole.
 */
static bool default_recurses_(ivl_type_t type)
{
      if (auto vec = dynamic_cast<const netvector_t*>(type))
	    return vec->packed_dims().size() > 1;

      return dynamic_cast<const netstruct_t*>(type) ||
	     dynamic_cast<const netparray_t*>(type) ||
	     dynamic_cast<const netuarray_t*>(type);
}

static PEAssignPattern *concat_to_pattern_(const PEConcat *ccat)
{
      list<PExpr*> items(ccat->items().begin(), ccat->items().end());
      PEAssignPattern *tmp = new PEAssignPattern(ccat->repeat(), items);
      tmp->set_line(*ccat);
      return tmp;
}

/*
 * Braces without an apostrophe that are an item of an assignment pattern
 * and stand for an unpacked array are a nested pattern, as
 * in `'{{0, 1}, {2, 3}}`. Other tools accept this, although strictly the
 * LRM only has concatenations there. A packed element keeps the
 * concatenation, which is a valid value for it.
 */
static PExpr *concat_as_pattern_(PExpr *expr, ivl_type_t type)
{
      const auto ccat = dynamic_cast<PEConcat*>(expr);
      if (!ccat)
	    return expr;

      if (!dynamic_cast<const netuarray_t*>(type) &&
	  !dynamic_cast<const netdarray_t*>(type))
	    return expr;

      return concat_to_pattern_(ccat);
}

NetExpr*PEAssignPattern::elaborate_expr(Design*des, NetScope*scope,
					ivl_type_t ntype, unsigned flags) const
{
      bool need_const = NEED_CONST & flags;

	// A typed pattern uses its own type, not that of the context.
      if (type_) {
	    ntype = elaborate_pattern_type_(des, scope);
	    if (!ntype)
		  return nullptr;
      }

      if (auto darray_type = dynamic_cast<const netdarray_t*>(ntype)) {
	    const bool is_assoc = dynamic_cast<const netassoc_t*>(ntype);
	    if (is_keyed_()) {
		  cerr << get_fileline() << ": sorry: Keyed assignment patterns"
		       << " are not supported for "
		       << (is_assoc ? "associative arrays."
				    : "dynamic arrays and queues.")
		       << endl;
		  des->errors++;
		  return nullptr;
	    }
	      // IEEE 1800-2017 7.9.11: the items need an index. Only the
	      // empty pattern has no items.
	    if (is_assoc && (repeat_ || !parms_.empty())) {
		  cerr << get_fileline() << ": error: An assignment pattern"
		       << " for an associative array must use index:value"
		       << " pairs." << endl;
		  des->errors++;
		  return nullptr;
	    }
	    vector<PExpr*> expanded;
	    if (repeat_ && !expand_repeat_(des, scope, SIZE_MAX, expanded))
		  return nullptr;
	    return elaborate_expr_array_(des, scope, darray_type,
					 repeat_ ? expanded : parms_,
					 need_const, true);
      }

      if (auto uarray_type = dynamic_cast<const netuarray_t*>(ntype)) {
	    return elaborate_expr_uarray_(des, scope, uarray_type,
					  uarray_type->static_dimensions(), 0,
					  need_const);
      }

      if (auto parray_type = dynamic_cast<const netparray_t*>(ntype)) {
	    ivl_type_t etype = parray_type->element_type();
	    if (recurse_default_ && default_recurses_(etype)) {
		  NetExpr *elem = elaborate_expr(des, scope, etype, flags);
		  if (!elem)
			return nullptr;
		  NetEConcat *res = new NetEConcat(1, parray_type->packed_width() /
						      etype->packed_width(),
						   parray_type->base_type());
		  res->set(0, elem);
		  res->set_line(*this);
		  return res;
	    }
	    return elaborate_expr_packed_(des, scope, parray_type->base_type(),
					  parray_type->packed_width(),
					  parray_type->slice_dimensions(), 0,
					  need_const);
      }

      if (auto vector_type = dynamic_cast<const netvector_t*>(ntype)) {
	    return elaborate_expr_packed_(des, scope, vector_type->base_type(),
					  vector_type->packed_width(),
					  vector_type->slice_dimensions(), 0,
					  need_const);
      }

      if (auto struct_type = dynamic_cast<const netstruct_t*>(ntype)) {
	    return elaborate_expr_struct_(des, scope, struct_type,
					  need_const);
      }

      cerr << get_fileline() << ": sorry: I don't know how to elaborate "
	   << "assignment_pattern expressions for " << *ntype << " type yet." << endl;
      cerr << get_fileline() << ":      : Expression is: " << *this
	   << endl;
      des->errors += 1;
      return 0;
}

NetExpr* PEAssignPattern::elaborate_expr_array_(Design *des, NetScope *scope,
					        const netarray_t *array_type,
					        const vector<PExpr*> &parms,
					        bool need_const, bool up) const
{
	// Special case: If this is an empty pattern (i.e. '{}) then convert
	// this to a null handle. Internally, Icarus Verilog uses this to
	// represent nil dynamic arrays.
      if (parms.empty()) {
	    NetENull *tmp = new NetENull;
	    tmp->set_line(*this);
	    return tmp;
      }

	// This is an array pattern, so run through the elements of
	// the expression and elaborate each as if they are
	// element_type expressions.
      ivl_type_t elem_type = array_type->element_type();
      vector<NetExpr*> elem_exprs (parms.size());
      size_t elem_idx = up ? 0 : parms.size() - 1;
      for (size_t idx = 0 ; idx < parms.size() ; idx += 1) {
	    NetExpr* tmp = elaborate_rval_expr(des, scope, elem_type,
	                                       concat_as_pattern_(parms[idx],
								  elem_type),
					       need_const);
	      // Trim the expression if it is too large and a type that
	      // can be trimmed.
	    long p_wid = elem_type->packed_width();
	    ivl_assert(*this, p_wid > 0);
	    if (tmp && (tmp->expr_width() > static_cast<unsigned>(p_wid)) &&
		((elem_type->base_type() == IVL_VT_LOGIC) ||
		 (elem_type->base_type() == IVL_VT_BOOL))) {
		  tmp = new NetESelect(tmp, 0, elem_type->packed_width());
	    }
	    elem_exprs[elem_idx] = tmp;
	    if (up)
		  elem_idx++;
	    else
		  elem_idx--;
      }

      NetEArrayPattern*res = new NetEArrayPattern(array_type, elem_exprs);
      res->set_line(*this);
      return res;
}

bool PEAssignPattern::expand_repeat_(Design *des, NetScope *scope,
				     size_t limit,
				     vector<PExpr*> &items) const
{
      NetExpr *cnt = elab_and_eval(des, scope, repeat_, -1, true);
      long n;
      bool ok = true;
      if (!cnt || cnt->expr_type() == IVL_VT_REAL || !eval_as_long(n, cnt)) {
	    cerr << repeat_->get_fileline() << ": error: The replication count"
		 << " of an assignment pattern must be a constant integer"
		 << " expression." << endl;
	    des->errors++;
	    ok = false;
      } else if (n <= 0) {
	    cerr << repeat_->get_fileline() << ": error: The replication count"
		 << " of an assignment pattern must be greater than zero, got "
		 << n << "." << endl;
	    des->errors++;
	    ok = false;
      } else if ((unsigned long)n > limit / parms_.size()) {
	    cerr << get_fileline() << ": error: Assignment pattern replicates "
		 << parms_.size() << " item(s) " << n << " time(s), but the"
		 << " context expects at most " << limit << " element(s)."
		 << endl;
	    des->errors++;
	    ok = false;
      } else {
	    for (long idx = 0; idx < n; idx++)
		  items.insert(items.end(), parms_.begin(), parms_.end());
      }
      delete cnt;
      return ok;
}

bool PEAssignPattern::expand_keyed_array_(Design *des, NetScope *scope,
					  const netrange_t &range,
					  vector<PExpr*> &items) const
{
      bool ok = true;
      const long msb = range.get_msb();
      const long lsb = range.get_lsb();
      const long lo = std::min(msb, lsb);
      const long hi = std::max(msb, lsb);
      const bool down = msb >= lsb;

      items.assign(range.width(), nullptr);

	// The items of a positional pattern run from the left of the
	// range to the right, so map the index to that position.
      for (const auto &item : keyed_) {
	    NetExpr *key = elab_and_eval(des, scope, item.key, -1, true);
	    long idx;
	    if (key && key->expr_type() == IVL_VT_REAL) {
		  cerr << item.key->get_fileline() << ": error: The key of an"
		       << " array assignment pattern item can not be a real"
		       << " value." << endl;
		  des->errors++;
		  ok = false;
	    } else if (!key || !eval_as_long(idx, key)) {
		  cerr << item.key->get_fileline() << ": error: The key of an"
		       << " array assignment pattern item must be a constant"
		       << " integer expression." << endl;
		  des->errors++;
		  ok = false;
	    } else if (idx < lo || idx > hi) {
		  cerr << item.key->get_fileline() << ": error: Index " << idx
		       << " in assignment pattern is out of range [" << msb
		       << ":" << lsb << "]." << endl;
		  des->errors++;
		  ok = false;
	    } else {
		  PExpr *&slot = items[down ? msb - idx : idx - msb];
		  if (slot) {
			cerr << item.key->get_fileline() << ": error: Index "
			     << idx << " is specified more than once in the"
			     << " assignment pattern." << endl;
			des->errors++;
			ok = false;
		  }
		  slot = item.value;
	    }
	    delete key;
      }

      for (size_t pos = 0; pos < items.size(); pos++) {
	    if (items[pos])
		  continue;
	    if (default_) {
		  items[pos] = default_;
	    } else if (ok) {
		  cerr << get_fileline() << ": error: Assignment pattern has no"
		       << " value for index "
		       << (down ? msb - (long)pos : msb + (long)pos)
		       << " and no default." << endl;
		  des->errors++;
		  ok = false;
	    }
      }

      return ok;
}

bool PEAssignPattern::expand_keyed_struct_(Design *des,
					   const netstruct_t *struct_type,
					   vector<PExpr*> &items) const
{
      bool ok = true;
      auto &members = struct_type->members();
      items.assign(members.size(), nullptr);

      for (const auto &item : keyed_) {
	    const PEIdent *id = dynamic_cast<const PEIdent*>(item.key);
	    if (!id || id->path().is_scoped() || id->path().size() != 1 ||
	        !id->path().back().index.empty()) {
		  cerr << item.key->get_fileline() << ": error: The key of a"
		       << " struct assignment pattern item must be a member"
		       << " name." << endl;
		  des->errors++;
		  ok = false;
		  continue;
	    }

	    perm_string name = id->path().back().name;
	    size_t idx = 0;
	    while (idx < members.size() && members[idx].name != name)
		  idx++;

	    if (idx == members.size()) {
		  cerr << item.key->get_fileline() << ": error: Struct has no"
		       << " member named `" << name << "`." << endl;
		  des->errors++;
		  ok = false;
	    } else if (items[idx]) {
		  cerr << item.key->get_fileline() << ": error: Member `"
		       << name << "` is specified more than once in the"
		       << " assignment pattern." << endl;
		  des->errors++;
		  ok = false;
	    } else {
		  items[idx] = item.value;
	    }
      }

	// A plain default value for a member that is itself a struct or an
	// array applies to the elements of that member (IEEE 1800-2017
	// 10.9.2), so wrap it in a default-only pattern for the member.
      PExpr *member_default = default_;
      if (default_ && !dynamic_cast<PEAssignPattern*>(default_)) {
	    list<pattern_item_t> dflt;
	    dflt.push_back({nullptr, default_});
	    member_default = new PEAssignPattern(dflt);
	    member_default->set_line(*this);
	    static_cast<PEAssignPattern*>(member_default)->recurse_default_ = true;
      }

      for (size_t idx = 0; idx < items.size(); idx++) {
	    if (items[idx])
		  continue;
	    if (default_) {
		  ivl_type_t mtype = members[idx].net_type;
		  items[idx] = default_recurses_(mtype) ? member_default : default_;
	    } else if (ok) {
		  cerr << get_fileline() << ": error: Assignment pattern has no"
		       << " value for member `" << members[idx].name
		       << "` and no default." << endl;
		  des->errors++;
		  ok = false;
	    }
      }

      return ok;
}

NetExpr* PEAssignPattern::elaborate_expr_uarray_(Design *des, NetScope *scope,
						 const netuarray_t *uarray_type,
						 const netranges_t &dims,
						 unsigned int cur_dim,
						 bool need_const) const
{
      if (dims.size() <= cur_dim)
	    return nullptr;

      vector<PExpr*> expanded;
      if (repeat_ && !expand_repeat_(des, scope, dims[cur_dim].width(),
				     expanded))
	    return nullptr;
      if (is_keyed_() && !expand_keyed_array_(des, scope, dims[cur_dim],
					      expanded))
	    return nullptr;
      const vector<PExpr*> &parms = (repeat_ || is_keyed_()) ? expanded : parms_;

      if (dims[cur_dim].width() != parms.size()) {
	    cerr << get_fileline() << ": error: Unpacked array assignment pattern expects "
	         << dims[cur_dim].width() << " element(s) in this context.\n"
	         << get_fileline() << ":      : Found "
		 << parms.size() << " element(s)." << endl;
	    des->errors++;
      }

      bool up = dims[cur_dim].get_msb() < dims[cur_dim].get_lsb();
      if  (cur_dim == dims.size() - 1) {
	    return elaborate_expr_array_(des, scope, uarray_type, parms,
					 need_const, up);
      }

      bool sorry_default = false;
      cur_dim++;
      vector<NetExpr*> elem_exprs(parms.size());
      size_t elem_idx = up ? 0 : parms.size() - 1;
      for (size_t idx = 0; idx < parms.size(); idx++) {
	    NetExpr *expr = nullptr;
	    // Handle nested assignment patterns as a special case. We do not
	    // have a good way of passing the inner dimensions through the
	    // generic elaborate_expr() API and assigment patterns is the only
	    // place where we need it.
	    if (const auto ap = dynamic_cast<PEAssignPattern*>(parms[idx])) {
		  expr = ap->elaborate_expr_uarray_(des, scope, uarray_type,
						    dims, cur_dim, need_const);
	    } else if (const auto s = dynamic_cast<PEString*>(parms[idx])) {
		  expr = s->elaborate_expr_uarray_(des, scope, uarray_type,
						   dims, cur_dim);
	    } else if (default_ && parms[idx] == default_) {
		  if (!sorry_default) {
			cerr << get_fileline() << ": sorry: The default of a"
			     << " multi-dimensional unpacked array pattern must"
			     << " be an assignment pattern." << endl;
			des->errors++;
		  }
		  sorry_default = true;
	    } else if (const auto c = dynamic_cast<PEConcat*>(parms[idx])) {
		  // Braces for an inner dimension are a nested pattern.
		  expr = concat_to_pattern_(c)->elaborate_expr_uarray_(
				des, scope, uarray_type, dims, cur_dim,
				need_const);
	    } else if (dynamic_cast<PEIdent*>(parms[idx])) {
		  // The only other thing that's allow in this
		  // context is an array slice or identifier.
		  cerr << get_fileline() << ": sorry: "
		       << "Procedural assignment of array or array slice"
		       << " is not yet supported." << endl;
		  des->errors++;
	    } else if (parms[idx]) {
		  cerr << get_fileline() << ": error: Expression "
		       << *parms[idx]
		       << " is not compatible with this context."
		       << " Expected array or array-like expression."
		       << endl;
		  des->errors++;
	    }

	    elem_exprs[elem_idx] = expr;

	    if (up)
		  elem_idx++;
	    else
		  elem_idx--;
      }

      NetEArrayPattern *res = new NetEArrayPattern(uarray_type, elem_exprs);
      res->set_line(*this);
      return res;
}

NetExpr* PEAssignPattern::elaborate_expr_packed_(Design *des, NetScope *scope,
						 ivl_variable_type_t base_type,
						 unsigned int width,
						 const netranges_t &dims,
						 unsigned int cur_dim,
						 bool need_const) const
{
      if (dims.size() <= cur_dim) {
	    cerr << get_fileline() << ": error: scalar type is not a valid"
	         << " context for assignment pattern." << endl;
	    des->errors++;
	    return nullptr;
      }

      vector<PExpr*> expanded;
      if (repeat_ && !expand_repeat_(des, scope, dims[cur_dim].width(),
				     expanded))
	    return nullptr;
      if (is_keyed_() && !expand_keyed_array_(des, scope, dims[cur_dim],
					      expanded))
	    return nullptr;
      const vector<PExpr*> &parms = (repeat_ || is_keyed_()) ? expanded : parms_;

      if (dims[cur_dim].width() != parms.size()) {
	    cerr << get_fileline() << ": error: Packed array assignment pattern expects "
	         << dims[cur_dim].width() << " element(s) in this context.\n"
	         << get_fileline() << ":      : Found "
		 << parms.size() << " element(s)." << endl;
	    des->errors++;
      }

      width /= dims[cur_dim].width();
      cur_dim++;

      NetEConcat *neconcat = new NetEConcat(parms.size(), 1, base_type);
      for (size_t idx = 0; idx < parms.size(); idx++) {
	    NetExpr *expr;
	    // Handle nested assignment patterns as a special case. We do not
	    // have a good way of passing the inner dimensions through the
	    // generic elaborate_expr() API and assigment patterns is the only
	    // place where we need it.
	    const auto ap = dynamic_cast<PEAssignPattern*>(parms[idx]);
	    if (recurse_default_ && parms[idx] == default_ &&
	        cur_dim + 1 < dims.size())
		  expr = elaborate_expr_packed_(des, scope, base_type, width,
						dims, cur_dim, need_const);
	    else if (ap)
		  expr = ap->elaborate_expr_packed_(des, scope, base_type,
						    width, dims, cur_dim, need_const);
	    else
		  expr = elaborate_rval_expr(des, scope, nullptr,
					     base_type, width,
					     parms[idx], need_const);
	    if (expr)
		  neconcat->set(idx, expr);
      }

      return neconcat;
}

NetExpr* PEAssignPattern::elaborate_expr_struct_(Design *des, NetScope *scope,
						 const netstruct_t *struct_type,
						 bool need_const) const
{
      auto &members = struct_type->members();

      vector<PExpr*> expanded;
      if (repeat_ && !expand_repeat_(des, scope, members.size(), expanded))
	    return nullptr;
      if (is_keyed_() && !expand_keyed_struct_(des, struct_type, expanded))
	    return nullptr;
      const vector<PExpr*> &parms = (repeat_ || is_keyed_()) ? expanded : parms_;

      if (members.size() != parms.size()) {
	    cerr << get_fileline() << ": error: Struct assignment pattern expects "
	         << members.size() << " element(s) in this context.\n"
	         << get_fileline() << ":      : Found "
		 << parms.size() << " element(s)." << endl;
	    des->errors++;
      }

      NetEConcat *neconcat = new NetEConcat(parms.size(), 1, struct_type->base_type());
      for (size_t idx = 0; idx < std::min(parms.size(), members.size()); idx++) {
	    auto expr = elaborate_rval_expr(des, scope,
					    members[idx].net_type,
					    parms[idx], need_const);
	    if (expr)
		  neconcat->set(idx, expr);
      }

      return neconcat;
}

NetExpr* PEAssignPattern::elaborate_expr(Design*des, NetScope*scope,
					 unsigned expr_wid, unsigned flags) const
{
      if (type_) {
	    auto type = elaborate_pattern_type_(des, scope);
	    if (!type)
		  return nullptr;
	    if (!type->packed()) {
		  cerr << get_fileline() << ": sorry: A typed assignment pattern"
		       << " of an unpacked type is not supported in an"
		       << " expression." << endl;
		  des->errors++;
		  return nullptr;
	    }
	    unsigned errors = des->errors;
	    auto res = elaborate_expr(des, scope, type, flags);
	      // Report a bad pattern once, not again for the incomplete result.
	    if (res && des->errors != errors) {
		  delete res;
		  return nullptr;
	    }
	    if (res && res->expr_width() < expr_wid)
		  res = pad_to_width(res, expr_wid, type->get_signed(), *this);
	    return res;
      }

      cerr << get_fileline() << ": sorry: I do not know how to"
	   << " elaborate assignment patterns using old method." << endl;
      cerr << get_fileline() << ":      : Expression is: " << *this
	   << endl;
      des->errors += 1;
      return 0;
}

unsigned PEBinary::test_width(Design*des, NetScope*scope, width_mode_t&mode)
{
      ivl_assert(*this, left_);
      ivl_assert(*this, right_);

      unsigned r_width = right_->test_width(des, scope, mode);

      width_mode_t saved_mode = mode;

      unsigned l_width = left_->test_width(des, scope, mode);

      if (debug_elaborate) {
	    cerr << get_fileline() << ": PEBinary::test_width: "
		 << "op_=" << op_ << ", l_width=" << l_width
		 << ", r_width=" << r_width
		 << ", saved_mode=" << saved_mode << endl;
      }

        // If the width mode changed, retest the right operand, as it
        // may choose a different width if it is in a lossless context.
      if ((mode >= LOSSLESS) && (saved_mode < LOSSLESS))
	    r_width = right_->test_width(des, scope, mode);

      ivl_variable_type_t l_type =  left_->expr_type();
      ivl_variable_type_t r_type = right_->expr_type();

      if (l_type == IVL_VT_CLASS || r_type == IVL_VT_CLASS) {
	    cerr << get_fileline() << ": error: "
	         << "Class/null is not allowed with the '"
	         << human_readable_op(op_) << "' operator." << endl;
	    des->errors += 1;
      }

      if (l_type == IVL_VT_REAL || r_type == IVL_VT_REAL)
	    expr_type_ = IVL_VT_REAL;
      else if (l_type == IVL_VT_LOGIC || r_type == IVL_VT_LOGIC)
	    expr_type_ = IVL_VT_LOGIC;
      else
	    expr_type_ = IVL_VT_BOOL;

      if (expr_type_ == IVL_VT_REAL) {
            expr_width_  = 1;
            min_width_   = 1;
            signed_flag_ = true;
      } else {
            expr_width_  = max(l_width, r_width);
            min_width_   = max(left_->min_width(), right_->min_width());
            signed_flag_ = left_->has_sign() && right_->has_sign();

              // If the operands are different types, the expression is
              // forced to unsigned. In this case the lossless width
              // calculation is unreliable and we need to make sure the
              // final expression width is at least integer_width.
            if ((mode == LOSSLESS) && (left_->has_sign() != right_->has_sign()))
                  mode = UPSIZE;

            switch (op_) {
                case '+':
                case '-':
                  if (mode >= EXPAND)
                        expr_width_ += 1;
                  break;

                case '*':
                  if (mode >= EXPAND)
                        expr_width_ = l_width + r_width;
                  break;

                case '%':
                case '/':
                  min_width_ = UINT_MAX; // disable width pruning
                  break;

                case 'l': // <<  Should be handled by PEBLeftWidth
                case 'r': // >>  Should be handled by PEBLeftWidth
                case 'R': // >>> Should be handled by PEBLeftWidth
                case '<': // <   Should be handled by PEBComp
                case '>': // >   Should be handled by PEBComp
                case 'e': // ==  Should be handled by PEBComp
                case 'E': // === Should be handled by PEBComp
                case 'w': // ==? Should be handled by PEBComp
                case 'L': // <=  Should be handled by PEBComp
                case 'G': // >=  Should be handled by PEBComp
                case 'n': // !=  Should be handled by PEBComp
                case 'N': // !== Should be handled by PEBComp
                case 'W': // !=? Should be handled by PEBComp
                case 'p': // **  should be handled by PEBLeftWidth
                  ivl_assert(*this, 0);
                default:
                  break;
            }
      }

      return fix_width_(mode);
}

/*
 * Elaborate binary expressions. This involves elaborating the left
 * and right sides, and creating one of a variety of different NetExpr
 * types.
 */
NetExpr* PEBinary::elaborate_expr(Design*des, NetScope*scope,
				  unsigned expr_wid, unsigned flags) const
{
      flags &= ~SYS_TASK_ARG; // don't propagate the SYS_TASK_ARG flag

      ivl_assert(*this, left_);
      ivl_assert(*this, right_);

	// Handle the special case that one of the operands is a real
	// value and the other is a vector type. In that case,
	// elaborate the vectorable argument as self-determined.
        // Propagate the expression type (signed/unsigned) down to
        // any context-determined operands.
      unsigned l_width = expr_wid;
      unsigned r_width = expr_wid;
      if (left_->expr_type()==IVL_VT_REAL
	  && type_is_vectorable(right_->expr_type())) {
	    r_width = right_->expr_width();
      } else {
            right_->cast_signed(signed_flag_);
      }
      if (right_->expr_type()==IVL_VT_REAL
	  && type_is_vectorable(left_->expr_type())) {
	    l_width = left_->expr_width();
      } else {
            left_->cast_signed(signed_flag_);
      }

      NetExpr*lp =  left_->elaborate_expr(des, scope, l_width, flags);
      NetExpr*rp = right_->elaborate_expr(des, scope, r_width, flags);
      if ((lp == 0) || (rp == 0)) {
	    delete lp;
	    delete rp;
	    return 0;
      }

      if (is_whole_unpacked_array_expr(lp) || is_whole_unpacked_array_expr(rp)) {
	    cerr << get_fileline() << ": error: an unpacked array cannot be "
		    "used as an operand of this operator." << endl;
	    cerr << get_fileline() << ":      : use an element, .size(), or a "
		    "reduction method to get a scalar value." << endl;
	    des->errors += 1;
	    delete lp;
	    delete rp;
	    return 0;
      }

      return elaborate_expr_base_(des, lp, rp, expr_wid);
}

/*
 * This is the common elaboration of the operator. It presumes that the
 * operands are elaborated as necessary, and all I need to do is make
 * the correct NetEBinary object and connect the parameters.
 */
NetExpr* PEBinary::elaborate_expr_base_(Design*des,
					NetExpr*lp, NetExpr*rp,
					unsigned expr_wid) const
{
      if (debug_elaborate) {
	    cerr << get_fileline() << ": debug: elaborate expression "
		 << *this << " expr_width=" << expr_wid << endl;
      }

      NetExpr*tmp;

      switch (op_) {
	  default:
	    tmp = new NetEBinary(op_, lp, rp, expr_wid, signed_flag_);
	    tmp->set_line(*this);
	    break;

	  case 'a':
	  case 'o':
	  case 'q':
	  case 'Q':
	    cerr << get_fileline() << ": internal error: "
		 << "Elaboration of " << human_readable_op(op_)
		 << " Should have been handled in NetEBLogic::elaborate."
		 << endl;
	    des->errors += 1;
	    return 0;

	  case 'p':
	    cerr << get_fileline() << ": internal error: "
		 << "Elaboration of " << human_readable_op(op_)
		 << " Should have been handled in NetEBPower::elaborate."
		 << endl;
	    des->errors += 1;
	    return 0;

	  case '*':
	    tmp = elaborate_expr_base_mult_(des, lp, rp, expr_wid);
	    break;

	  case '%':
	  case '/':
	    tmp = elaborate_expr_base_div_(des, lp, rp, expr_wid);
	    break;

	  case 'l':
	  case 'r':
	  case 'R':
	    cerr << get_fileline() << ": internal error: "
		 << "Elaboration of " << human_readable_op(op_)
		 << " Should have been handled in NetEBShift::elaborate."
		 << endl;
	    des->errors += 1;
	    return 0;

	  case '^':
	  case '&':
	  case '|':
	  case 'O': // NOR (~|)
	  case 'A': // NAND (~&)
	  case 'X':
	    tmp = elaborate_expr_base_bits_(des, lp, rp, expr_wid);
	    break;

	  case '+':
	  case '-':
	    tmp = new NetEBAdd(op_, lp, rp, expr_wid, signed_flag_);
	    tmp->set_line(*this);
	    break;

	  case 'E': /* === */
	  case 'N': /* !== */
	  case 'e': /* == */
	  case 'n': /* != */
	  case 'L': /* <= */
	  case 'G': /* >= */
	  case '<':
	  case '>':
	    cerr << get_fileline() << ": internal error: "
		 << "Elaboration of " << human_readable_op(op_)
		 << " Should have been handled in NetEBComp::elaborate."
		 << endl;
	    des->errors += 1;
	    return 0;

	  case 'm': // min(l,r)
	  case 'M': // max(l,r)
	    tmp = new NetEBMinMax(op_, lp, rp, expr_wid, signed_flag_);
	    tmp->set_line(*this);
	    break;
      }

      return tmp;
}

NetExpr* PEBinary::elaborate_expr_base_bits_(Design*des,
					     NetExpr*lp, NetExpr*rp,
					     unsigned expr_wid) const
{
      if (lp->expr_type() == IVL_VT_REAL || rp->expr_type() == IVL_VT_REAL) {
	    cerr << get_fileline() << ": error: "
	         << human_readable_op(op_)
	         << " operator may not have REAL operands." << endl;
	    des->errors += 1;
	    return 0;
      }

      NetEBBits*tmp = new NetEBBits(op_, lp, rp, expr_wid, signed_flag_);
      tmp->set_line(*this);

      return tmp;
}

NetExpr* PEBinary::elaborate_expr_base_div_(Design*des,
					    NetExpr*lp, NetExpr*rp,
					    unsigned expr_wid) const
{
	/* The % operator does not support real arguments in
	   baseline Verilog. But we allow it in our extended
	   form of Verilog. */
      if (op_ == '%' && ! gn_icarus_misc_flag) {
	    if (lp->expr_type() == IVL_VT_REAL ||
		rp->expr_type() == IVL_VT_REAL) {
		  cerr << get_fileline() << ": error: Modulus operator "
			"may not have REAL operands." << endl;
		  des->errors += 1;
	    }
      }

      NetEBDiv*tmp = new NetEBDiv(op_, lp, rp, expr_wid, signed_flag_);
      tmp->set_line(*this);

      return tmp;
}

NetExpr* PEBinary::elaborate_expr_base_mult_(Design*,
					     NetExpr*lp, NetExpr*rp,
					     unsigned expr_wid) const
{
	// Keep constants on the right side.
      if (dynamic_cast<NetEConst*>(lp)) {
	    NetExpr*tmp = lp;
	    lp = rp;
	    rp = tmp;
      }

	// Handle a few special case multiplies against constants.
      if (const NetEConst*rp_const = dynamic_cast<NetEConst*> (rp)) {
	    verinum rp_val = rp_const->value();

	    if (!rp_val.is_defined() && (lp->expr_type() == IVL_VT_LOGIC)) {
		  NetEConst*tmp = make_const_x(expr_wid);
                  tmp->cast_signed(signed_flag_);
                  tmp->set_line(*this);

		  return tmp;
	    }

	    if (rp_val.is_zero() && (lp->expr_type() == IVL_VT_BOOL)) {
		  NetEConst*tmp = make_const_0(expr_wid);
                  tmp->cast_signed(signed_flag_);
                  tmp->set_line(*this);

		  return tmp;
	    }
      }

      NetEBMult*tmp = new NetEBMult(op_, lp, rp, expr_wid, signed_flag_);
      tmp->set_line(*this);

      return tmp;
}

/*
 * Get the instance that the name found by the symbol search refers to,
 * or nil. The instance can be hidden by the implicit net of a port
 * connection that has the same name.
 */
static NetScope* instance_of_name(const PEIdent*id,
				  const symbol_search_results&sr)
{
      if (sr.is_scope())
	    return sr.scope;
      if (sr.net && sr.net->net_type()->base_type() != IVL_VT_CLASS &&
	  id->path().size() == 1 && id->path().back().index.empty())
	    return sr.scope->child(hname_t(id->path().back().name));
      return nullptr;
}

/*
 * An interface instance can be compared with a virtual interface
 * (IEEE1800-2017 25.9).
 */
static bool is_interface_instance(Design*des, NetScope*scope, const PExpr*expr)
{
      const PEIdent*id = dynamic_cast<const PEIdent*>(expr);
      if (!id)
	    return false;
      symbol_search_results sr;
      symbol_search(id, des, scope, id->path(), id->lexical_pos(), &sr,
		    SYMBOL_SEARCH_QUIET);
      const NetScope*inst = instance_of_name(id, sr);
      return inst && inst->is_interface();
}

unsigned PEBComp::test_width(Design*des, NetScope*scope, width_mode_t&)
{
      ivl_assert(*this, left_);
      ivl_assert(*this, right_);

	// The width and type of a comparison are fixed and well known.
      expr_type_   = IVL_VT_LOGIC;
      expr_width_  = 1;
      min_width_   = 1;
      signed_flag_ = false;

	// The widths of the operands are semi-self-determined. They
        // affect each other, but not the result.
      width_mode_t mode = SIZED;

      unsigned r_width = right_->test_width(des, scope, mode);

      width_mode_t saved_mode = mode;

      unsigned l_width = left_->test_width(des, scope, mode);

        // If the width mode changed, retest the right operand, as it
        // may choose a different width if it is in a lossless context.
      if ((mode >= LOSSLESS) && (saved_mode < LOSSLESS))
	    r_width = right_->test_width(des, scope, mode);

      ivl_variable_type_t l_type =  left_->expr_type();
      ivl_variable_type_t r_type = right_->expr_type();

      l_width_ = l_width;
      if (type_is_vectorable(l_type) && (r_width > l_width))
	    l_width_ = r_width;

      r_width_ = r_width;
      if (type_is_vectorable(r_type) && (l_width > r_width))
	    r_width_ = l_width;

	// If the expression is lossless and smaller than the integer
	// minimum, then tweak the size up.
	// NOTE: I really would rather try to figure out what it would
	// take to get expand the sub-expressions so that they are
	// exactly the right width to behave just like infinite
	// width. I suspect that adding 1 more is sufficient in all
	// cases, but I'm not certain. Ideas?
      if (mode >= EXPAND) {
            if (type_is_vectorable(l_type) && (l_width_ < integer_width))
	          l_width_ += 1;
            if (type_is_vectorable(r_type) && (r_width_ < integer_width))
	          r_width_ += 1;
      }

      if (debug_elaborate) {
	    cerr << get_fileline() << ": PEBComp::test_width: "
		 << "Comparison expression operands are "
		 << l_type << " " << l_width << " bits and "
		 << r_type << " " << r_width << " bits. Resorting to "
		 << l_width_ << " bits and "
		 << r_width_ << " bits." << endl;
      }

      switch (op_) {
	case 'e': /* == */
	case 'n': /* != */
	case 'E': /* === */
	case 'N': /* !== */
	      // An interface instance can be compared with a virtual
	      // interface, and elaborate_expr checks that.
	    if ((l_type == IVL_VT_CLASS || r_type == IVL_VT_CLASS) &&
	        l_type != r_type &&
	        !is_interface_instance(des, scope, left_) &&
	        !is_interface_instance(des, scope, right_)) {
		  cerr << get_fileline() << ": error: "
		       << "Both arguments ("<< l_type << ", " << r_type
		       << ") must be class/null for '"
		       << human_readable_op(op_) << "' operator." << endl;
		  des->errors += 1;
	    }
	    break;
	default:
	    if (l_type == IVL_VT_CLASS || r_type == IVL_VT_CLASS) {
		  cerr << get_fileline() << ": error: "
		       << "Class/null is not allowed with the '"
		       << human_readable_op(op_) << "' operator." << endl;
		  des->errors += 1;
	    }
      }


      return expr_width_;
}

/*
 * A virtual interface can be compared with null, with a virtual
 * interface of the same interface, or with an instance of the
 * interface, by the == and != operators (IEEE1800-2017 25.9). The
 * instance is elaborated with the type of the virtual interface.
 * Return false if neither operand is a class object or a virtual
 * interface.
 */
static bool elaborate_vif_compare(const LineInfo&loc, Design*des,
				  NetScope*scope, char op,
				  const PExpr*left, unsigned l_wid,
				  const PExpr*right, unsigned r_wid,
				  unsigned flags, NetExpr*&lp, NetExpr*&rp)
{
      bool l_class = left->expr_type() == IVL_VT_CLASS;
      bool r_class = right->expr_type() == IVL_VT_CLASS;
      if (!l_class && !r_class)
	    return false;

      if (l_class) {
	    lp = left->elaborate_expr(des, scope, l_wid, flags);
	    ivl_type_t type = lp ? lp->net_type() : nullptr;
	    if (!r_class && dynamic_cast<const netvirtual_interface_t*>(type))
		  rp = right->elaborate_expr(des, scope, type, flags);
	    else
		  rp = right->elaborate_expr(des, scope, r_wid, flags);
      } else {
	    rp = right->elaborate_expr(des, scope, r_wid, flags);
	    ivl_type_t type = rp ? rp->net_type() : nullptr;
	    if (dynamic_cast<const netvirtual_interface_t*>(type))
		  lp = left->elaborate_expr(des, scope, type, flags);
	    else
		  lp = left->elaborate_expr(des, scope, l_wid, flags);
      }
      if (!lp || !rp)
	    return true;

      const netvirtual_interface_t*l_vif =
	    dynamic_cast<const netvirtual_interface_t*>(lp->net_type());
      const netvirtual_interface_t*r_vif =
	    dynamic_cast<const netvirtual_interface_t*>(rp->net_type());
	// Without a virtual interface this is the normal compare, and
	// test_width has checked the operand types.
      if (!l_vif && !r_vif)
	    return true;

      if (op == 'E' || op == 'N') {
	    cerr << loc.get_fileline() << ": error: The "
		 << (op == 'E' ? "===" : "!==") << " operator cannot be used"
		 << " with a virtual interface." << endl;
	    des->errors += 1;
	    delete lp;
	    delete rp;
	    lp = nullptr;
	    rp = nullptr;
	    return true;
      }

      bool ok = (l_vif && r_vif && l_vif->type_compatible(r_vif))
	     || (l_vif && dynamic_cast<NetENull*>(rp))
	     || (r_vif && dynamic_cast<NetENull*>(lp));
      if (!ok) {
	    cerr << loc.get_fileline() << ": error: A virtual interface can"
	         << " only be compared with null, with an instance of its"
	         << " interface, or with a virtual interface of the same"
	         << " interface." << endl;
	    des->errors += 1;
	    delete lp;
	    delete rp;
	    lp = nullptr;
	    rp = nullptr;
      }
      return true;
}

/* True for a whole unpacked array, which is not a scalar operand. */
static bool is_whole_unpacked_array(const NetExpr*expr)
{
      if (expr == 0 || expr->net_type() == 0)
	    return false;
      return dynamic_cast<const netdarray_t*>(expr->net_type()) != 0;
}

NetExpr* PEBComp::elaborate_expr(Design*des, NetScope*scope,
				 unsigned expr_wid, unsigned flags) const
{
      flags &= ~SYS_TASK_ARG; // don't propagate the SYS_TASK_ARG flag

      ivl_assert(*this, left_);
      ivl_assert(*this, right_);

      if (debug_elaborate) {
	    cerr << get_fileline() << ": PEBComp::elaborate_expr: "
		 << "Left expression: " << *left_ << endl;
	    cerr << get_fileline() << ": PEBComp::elaborate_expr: "
		 << "Right expression: " << *right_ << endl;
	    cerr << get_fileline() << ": PEBComp::elaborate_expr: "
		 << "op_: " << human_readable_op(op_)
		 << ", expr_wid=" << expr_wid
		 << ", flags=0x" << hex << flags << dec << endl;
      }

        // Propagate the comparison type (signed/unsigned) down to
        // the operands.
      if (type_is_vectorable(left_->expr_type()) && !left_->has_sign())
	    right_->cast_signed(false);
      if (type_is_vectorable(right_->expr_type()) && !right_->has_sign())
	    left_->cast_signed(false);

      NetExpr*lp = nullptr;
      NetExpr*rp = nullptr;
      bool vif_cmp = false;
      if (op_ == 'e' || op_ == 'n' || op_ == 'E' || op_ == 'N')
	    vif_cmp = elaborate_vif_compare(*this, des, scope, op_, left_, l_width_,
					     right_, r_width_, flags, lp, rp);
      if (!vif_cmp)
	    lp = left_->elaborate_expr(des, scope, l_width_, flags);
      if (lp && debug_elaborate) {
	    cerr << get_fileline() << ": PEBComp::elaborate_expr: "
		 << "Elaborated left_: " << *lp << endl;
      }
      if (!vif_cmp)
	    rp = right_->elaborate_expr(des, scope, r_width_, flags);
      if (rp && debug_elaborate) {
	    cerr << get_fileline() << ": PEBComp::elaborate_expr: "
		 << "Elaborated right_: " << *rp << endl;
      }

      if ((lp == 0) || (rp == 0)) {
	    delete lp;
	    delete rp;
	    return 0;
      }

      // Fixed-size arrays are diagnosed in PEIdent, but queues and
      // dynamic arrays would reach the target and crash it.
      if (is_whole_unpacked_array(lp) || is_whole_unpacked_array(rp)) {
	    cerr << get_fileline() << ": sorry: comparison of unpacked arrays "
	         << "is not yet supported." << endl;
	    des->errors += 1;
	    delete lp;
	    delete rp;
	    return 0;
      }

      eval_expr(lp, l_width_);
      eval_expr(rp, r_width_);

	// test_width() does not equalize operand widths for string
	// operands, but constant evaluation expects equal widths.
      if (left_->expr_type() == IVL_VT_STRING ||
	  right_->expr_type() == IVL_VT_STRING) {
	    if (dynamic_cast<NetEConst*>(lp) && dynamic_cast<NetEConst*>(rp)) {
		  unsigned use_wid = max(lp->expr_width(), rp->expr_width());
		  lp = pad_to_width(lp, use_wid, false, *this);
		  rp = pad_to_width(rp, use_wid, false, *this);
	    }
      }

	// Handle some operand-specific special cases...
      switch (op_) {
	  case 'E': /* === */
	  case 'N': /* !== */
	    if (lp->expr_type() == IVL_VT_REAL ||
		rp->expr_type() == IVL_VT_REAL) {
		  cerr << get_fileline() << ": error: "
		       << human_readable_op(op_)
		       << " operator may not have REAL operands."
		       << endl;
		  des->errors += 1;
		  return 0;
	    }
	    break;
	  case 'w': /* ==? */
	  case 'W': /* !=? */
	    if (((left_->expr_type() != IVL_VT_BOOL) &&
	         (left_->expr_type() != IVL_VT_LOGIC)) ||
		((right_->expr_type() != IVL_VT_BOOL) &&
	         (right_->expr_type() != IVL_VT_LOGIC))) {
		  cerr << get_fileline() << ": error: "
		       << human_readable_op(op_)
		       << " operator may only have INTEGRAL operands, given '"
		       << left_->expr_type() << "' and '" << right_->expr_type()
		       << "'." << endl;
		  des->errors += 1;
		  return 0;
	    }
	    break;
	  default:
	    break;
      }

      NetExpr*tmp = new NetEBComp(op_, lp, rp);
      tmp->set_line(*this);

      return pad_to_width(tmp, expr_wid, signed_flag_, *this);
}

unsigned PEBLogic::test_width(Design*, NetScope*, width_mode_t&)
{
	// The width and type of a logical operation are fixed.
      expr_type_   = IVL_VT_LOGIC;
      expr_width_  = 1;
      min_width_   = 1;
      signed_flag_ = false;

        // The widths of the operands are self determined. We don't need
        // them now, so they can be tested when they are elaborated.

      return expr_width_;
}

NetExpr*PEBLogic::elaborate_expr(Design*des, NetScope*scope,
				 unsigned expr_wid, unsigned flags) const
{
      ivl_assert(*this, left_);
      ivl_assert(*this, right_);

      bool need_const = NEED_CONST & flags;
      NetExpr*lp = elab_and_eval(des, scope,  left_, -1, need_const);
      NetExpr*rp = elab_and_eval(des, scope, right_, -1, need_const);
      if ((lp == 0) || (rp == 0)) {
	    delete lp;
	    delete rp;
	    return 0;
      }

      lp = condition_reduce(des, lp);
      rp = condition_reduce(des, rp);

      NetExpr*tmp = new NetEBLogic(op_, lp, rp);
      tmp->set_line(*this);

      return pad_to_width(tmp, expr_wid, signed_flag_, *this);
}

unsigned PEBLeftWidth::test_width(Design*des, NetScope*scope, width_mode_t&mode)
{
      ivl_assert(*this, left_);
      ivl_assert(*this, right_);

      if (debug_elaborate) {
	    cerr << get_fileline() << ": PEBLeftWidth::test_width: "
		 << "op_=" << op_
		 << ", left_=" << *left_
		 << ", right_=" << *right_
		 << ", mode=" << width_mode_name(mode) << endl;
      }

        // The right operand is self determined. Test its type and
        // width for use later. We only need to know its width now
        // if the left operand is unsized and we need to calculate
        // the lossless width.
      width_mode_t r_mode = SIZED;
      unsigned r_width = right_->test_width(des, scope, r_mode);

	// The left operand is what will determine the size of the
	// expression. The l_mode will be converted to UNSIZED if the
	// expression does not have a well-determined size.
      width_mode_t l_mode = SIZED;
      expr_width_  = left_->test_width(des, scope, l_mode);
      expr_type_   = left_->expr_type();
      signed_flag_ = left_->has_sign();

      if (expr_type_ == IVL_VT_CLASS || right_->expr_type() == IVL_VT_CLASS) {
	    cerr << get_fileline() << ": error: "
	         << "Class/null is not allowed with the '"
	         << human_readable_op(op_) << "' operator." << endl;
	    des->errors += 1;
      }

      if (mode==SIZED)
	    mode = l_mode;

	// The left operand width defines the size of the
	// expression. If the expression has a well-defined size, the
	// left_->test_width() above would have set mode==SIZED and we
	// can skip a lot of stuff. But if the mode is an undetermined
	// size, we need to figure out what we really want to keep a
	// lossless value. That's what the following if(...) {...} is
	// all about.
      if ((mode >= EXPAND) && type_is_vectorable(expr_type_)) {

              // We need to make our best guess at the right operand
              // value, to minimize the calculated width. This is
              // particularly important for the power operator...

              // Start off by assuming the maximum value for the
              // type and width of the right operand.
            long r_val = LONG_MAX;
            if (r_width < sizeof(long)*8) {
                  r_val = (1UL << r_width) - 1UL;
                  if ((op_ == 'p') && right_->has_sign())
                        r_val >>= 1;
            }

              // If the right operand is constant, we can use the
              // actual value.
            NetExpr*rp = right_->elaborate_expr(des, scope, r_width, NO_FLAGS);
            if (rp) {
                  eval_expr(rp, r_width);
            } else {
                  // error recovery
                  PEVoid*tmp = new PEVoid();
                  tmp->set_line(*this);
                  delete right_;
                  right_ = tmp;
            }
            const NetEConst*rc = dynamic_cast<NetEConst*> (rp);
	      // Adjust the expression width that can be converter depending
	      // on if the R-value is signed or not.
	    unsigned c_width = sizeof(long)*8;
	    if (! right_->has_sign()) c_width -= 1;
	    if (rc && (r_width <= c_width)) r_val = rc->value().as_long();

	    if (debug_elaborate && rc) {
		  cerr << get_fileline() << ": PEBLeftWidth::test_width: "
		       << "Evaluated rc=" << *rc
		       << ", r_val=" << r_val
		       << ", width_cap=" << width_cap << endl;
	    }

              // Clip to a sensible range to avoid underflow/overflow
              // in the following calculations.
            if (r_val < 0)
                  r_val = 0;
            if ((unsigned long)r_val > width_cap)
                  r_val = width_cap;

              // If the left operand is a simple unsized number, we
              // can calculate the actual width required for the power
              // operator.
            const PENumber*lc = dynamic_cast<PENumber*> (left_);

              // Now calculate the lossless width.
            unsigned use_width = expr_width_;
            switch (op_) {
                case 'l': // <<
		  if (l_mode != SIZED)
			use_width += (unsigned)r_val;
                  break;

                case 'r': // >>
                case 'R': // >>>
                    // A logical shift will effectively coerce a signed
                    // operand to unsigned. We have to assume an arithmetic
                    // shift may do the same, as we don't yet know the final
                    // expression type.
                  if ((mode == LOSSLESS) && signed_flag_)
                        mode = UPSIZE;
                  break;

                case 'p': // **
                  if (lc && rc) {
                        verinum result = pow(lc->value(), rc->value());
                        use_width = max(use_width, result.len());
                  } else {
                        if (signed_flag_) use_width -= 1;
                        use_width *= (unsigned)r_val;
                        if (signed_flag_) use_width += 2;
                          // An exponent of zero or less must not make the
                          // expression narrower than the left operand.
                        use_width = max(use_width, expr_width_);
                  }
                  break;

                default:
                  cerr << get_fileline() << ": internal error: "
                       << "Unexpected opcode " << human_readable_op(op_)
                       << " in PEBLeftWidth::test_width." << endl;
                  des->errors += 1;
            }

              // If the right operand is not constant, we could end up
              // grossly overestimating the required width. So in this
              // case, don't expand beyond the width of an integer
              // (which meets the requirements of the standard), but
              // keep the width of the left operand if it is wider.
            if ((rc == 0) && (use_width > expr_width_) && (use_width > integer_width))
                  use_width = max(expr_width_, integer_width);

	    if (use_width >= width_cap) {
		  cerr << get_fileline() << ": warning: "
		       << "Unsized expression (" << *this << ")"
		       << " expanded beyond and was clipped to " << use_width
		       << " bits. Try using sized operands." << endl;
	    }
            expr_width_ = use_width;
      }

      if (op_ == 'l')
            min_width_ = left_->min_width();
      else
            min_width_ = UINT_MAX; // disable width pruning

      if (debug_elaborate) {
	    cerr << get_fileline() << ": PEBLeftWidth::test_width: "
		 << "Done calculating expr_width_=" << expr_width_
		 << ", min_width_=" << min_width_
		 << ", mode=" << width_mode_name(mode) << endl;
      }

      return fix_width_(mode);
}

NetExpr*PEBLeftWidth::elaborate_expr(Design*des, NetScope*scope,
				     unsigned expr_wid, unsigned flags) const
{
      flags &= ~SYS_TASK_ARG; // don't propagate the SYS_TASK_ARG flag

      ivl_assert(*this, left_);

        // The left operand is always context determined, so propagate
        // down the expression type (signed/unsigned).
      left_->cast_signed(signed_flag_);

      unsigned r_width = right_->expr_width();

      NetExpr*lp =  left_->elaborate_expr(des, scope, expr_wid, flags);
      NetExpr*rp = right_->elaborate_expr(des, scope, r_width,  flags);
      if (lp == 0 || rp == 0) {
	    delete lp;
	    delete rp;
	    return 0;
      }

      if (is_whole_unpacked_array_expr(lp) || is_whole_unpacked_array_expr(rp)) {
	    cerr << get_fileline() << ": error: an unpacked array cannot be "
		    "used as an operand of this operator." << endl;
	    cerr << get_fileline() << ":      : use an element, .size(), or a "
		    "reduction method to get a scalar value." << endl;
	    des->errors += 1;
	    delete lp;
	    delete rp;
	    return 0;
      }

        // For shift operations, the right operand is always treated as
        // unsigned, so coerce it if necessary.
      if ((op_ != 'p') && rp->has_sign()) {
            rp = new NetESelect(rp, 0, rp->expr_width());
            rp->cast_signed(false);
            rp->set_line(*this);
      }

      eval_expr(lp, expr_wid);
      eval_expr(rp, r_width);

      return elaborate_expr_leaf(des, lp, rp, expr_wid);
}

NetExpr*PEBPower::elaborate_expr_leaf(Design*, NetExpr*lp, NetExpr*rp,
				      unsigned expr_wid) const
{
      if (debug_elaborate) {
	    cerr << get_fileline() << ": debug: elaborate expression "
		 << *this << " expr_wid=" << expr_wid << endl;
      }

      NetExpr*tmp = new NetEBPow(op_, lp, rp, expr_wid, signed_flag_);
      tmp->set_line(*this);

      return tmp;
}

static unsigned int sign_cast_width(Design*des, NetScope*scope, PExpr &expr,
				    PExpr::width_mode_t&mode)
{
      unsigned int width;

      // The argument type/width is self-determined, but affects
      // the result width.
      PExpr::width_mode_t arg_mode = PExpr::SIZED;
      width = expr.test_width(des, scope, arg_mode);

      if ((arg_mode >= PExpr::EXPAND) && type_is_vectorable(expr.expr_type())) {
	    if (mode < PExpr::LOSSLESS)
		  mode = PExpr::LOSSLESS;
	    if (width < integer_width)
		  width = integer_width;
     }

     return width;
}

NetExpr*PEBShift::elaborate_expr_leaf(Design*des, NetExpr*lp, NetExpr*rp,
				      unsigned expr_wid) const
{
      switch (op_) {
	  case 'l': // <<
	  case 'r': // >>
	  case 'R': // >>>
	    break;

	  default:
	    cerr << get_fileline() << ": internal error: "
		 << "Unexpected opcode " << human_readable_op(op_)
		 << " in PEBShift::elaborate_expr_leaf." << endl;
	    des->errors += 1;
            return 0;
      }

      if (lp->expr_type() == IVL_VT_REAL || rp->expr_type() == IVL_VT_REAL) {
	    cerr << get_fileline() << ": error: "
	         << human_readable_op(op_)
	         << " operator may not have REAL operands." << endl;
	    des->errors += 1;
            delete lp;
            delete rp;
	    return 0;
      }

      NetExpr*tmp;

	// If the left expression is constant, then there are some
	// special cases we can work with. If the left expression is
	// not constant, but the right expression is constant, then
	// there are some other interesting cases. But if neither are
	// constant, then there is the general case.

      if (const NetEConst*lpc = dynamic_cast<NetEConst*> (lp)) {

	      // Special case: The left expression is zero. If the
	      // shift value contains no 'x' or 'z' bits, the result
	      // is going to be zero.
	    if (lpc->value().is_defined() && lpc->value().is_zero()
		&& (rp->expr_type() == IVL_VT_BOOL)) {

		  if (debug_elaborate)
			cerr << get_fileline() << ": debug: "
			     << "Shift of zero always returns zero."
			     << " Elaborate as constant zero." << endl;

		  tmp = make_const_0(expr_wid);
                  tmp->cast_signed(signed_flag_);
                  tmp->set_line(*this);

                  return tmp;
            }

      } else if (const NetEConst*rpc = dynamic_cast<NetEConst*> (rp)) {

              // Special case: The shift value contains 'x' or 'z' bits.
              // Elaborate as a constant-x.
            if (!rpc->value().is_defined()) {

		  if (debug_elaborate)
			cerr << get_fileline() << ": debug: "
			     << "Shift by undefined value. "
			     << "Elaborate as constant 'x'." << endl;

		  tmp = make_const_x(expr_wid);
                  tmp->cast_signed(signed_flag_);
                  tmp->set_line(*this);

                  delete lp;
                  delete rp;
                  return tmp;
	    }

	    unsigned long shift = rpc->value().as_ulong();

              // Special case: The shift is zero. The result is simply
              // the left operand.
	    if (shift == 0) {

		  if (debug_elaborate)
			cerr << get_fileline() << ": debug: "
			     << "Shift by zero. Elaborate as the "
			     << "left hand operand." << endl;

                  delete rp;
                  return lp;
	    }

	      // Special case: the shift is at least the size of the entire
	      // left operand, and the shift is a signed right shift.
              // Elaborate as a replication of the top bit of the left
              // expression.
	    if ((op_=='R' && signed_flag_) && (shift >= expr_wid)) {

		  if (debug_elaborate)
			cerr << get_fileline() << ": debug: "
			     << "Value signed-right-shifted " << shift
			     << " beyond width of " << expr_wid
			     << ". Elaborate as replicated top bit." << endl;

		  tmp = new NetEConst(verinum(expr_wid-1));
		  tmp->set_line(*this);
		  tmp = new NetESelect(lp, tmp, 1);
		  tmp->set_line(*this);
		  tmp = pad_to_width(tmp, expr_wid, true, *this);

                  delete rp;
		  return tmp;
	    }

	      // Special case: The shift is at least the size of the entire
	      // left operand, and the shift is not a signed right shift
              // (which is caught by the previous special case). Elaborate
              // as a constant-0.
	    if (shift >= expr_wid) {

		  if (debug_elaborate)
			cerr << get_fileline() << ": debug: "
			     << "Value shifted " << shift
			     << " beyond width of " << expr_wid
			     << ". Elaborate as constant zero." << endl;

		  tmp = make_const_0(expr_wid);
                  tmp->cast_signed(signed_flag_);
		  tmp->set_line(*this);

                  delete lp;
                  delete rp;
		  return tmp;
	    }
      }

	// Fallback, handle the general case.
      tmp = new NetEBShift(op_, lp, rp, expr_wid, signed_flag_);
      tmp->set_line(*this);

      return tmp;
}

unsigned PECallFunction::test_width_sfunc_(Design*des, NetScope*scope,
                                           width_mode_t&mode)
{
      perm_string name = peek_tail_name(path_);

      if (name=="$ivlh_to_unsigned") {
	    ivl_assert(*this, parms_.size() == 2);
	      // The Icarus Verilog specific $ivlh_to_unsigned() system
	      // task takes a second argument which is the output
	      // size. This can be an arbitrary constant function.
	    PExpr *pexpr = parms_[1].parm;
	    if (pexpr == 0) {
		  cerr << get_fileline() << ": error: "
		       << "The width is missing for " << name << "()." << endl;
		  des->errors += 1;
		  return 0;
	    }

	    const NetExpr*nexpr = elab_and_eval(des, scope, pexpr, -1, true);
	    if (nexpr == 0) {
		  cerr << get_fileline() << ": error: "
		       << "Unable to evaluate width argument for " << name
		       << "(): " << *pexpr << endl;
		  des->errors += 1;
		  return 0;
	    }

	    long value = 0;
	    bool rc = eval_as_long(value, nexpr);
	    if (! rc || value < 0) {
		  cerr << get_fileline() << ": error: "
		       << "The width argument for " << name
		       << "() must be defined and greater than or equal to zero, given: "
		       << *pexpr << endl;
		  des->errors += 1;
		  return 0;
	    }

	      // The argument width is self-determined and doesn't
	      // affect the result width.
	    width_mode_t arg_mode = SIZED;
	    parms_[0].parm->test_width(des, scope, arg_mode);

	    expr_type_  = pexpr->expr_type();
	    expr_width_ = value;
	    min_width_  = value;
	    signed_flag_= false;
	    return expr_width_;
      }

      if (name=="$signed" || name=="$unsigned") {
	    PExpr *expr = parms_[0].parm;
	    if (expr == 0)
		  return 0;

	    expr_width_  = sign_cast_width(des, scope, *expr, mode);
	    expr_type_   = expr->expr_type();
            min_width_   = expr->min_width();
            signed_flag_ = (name[1] == 's');

	    if (debug_elaborate)
		  cerr << get_fileline() << ": debug: " << name
		       << " argument width = " << expr_width_ << "." << endl;

            return expr_width_;
      }

      if (name=="$sizeof" || name=="$bits") {
	    PExpr *expr = parms_[0].parm;
	    if (expr == 0)
		  return 0;

	    if (!expr->test_type(des, scope)) {
		    // The argument type/width is self-determined and doesn't
		    // affect the result type/width. Note that if the
		    // argument is a type name (a special case) then
		    // don't bother with this step.
		  width_mode_t arg_mode = SIZED;
		  expr->test_width(des, scope, arg_mode);
	    }

	    expr_type_   = IVL_VT_LOGIC;
	    expr_width_  = integer_width;
	    min_width_   = integer_width;
            signed_flag_ = true;

	    if (debug_elaborate)
		  cerr << get_fileline() << ": " << __func__ << ": "
		       << "test_width of " << name << " returns test_width"
		       << " of compiler integer." << endl;

	    return expr_width_;
      }

      if (name=="$cast") {
	    expr_type_   = IVL_VT_LOGIC;
	    expr_width_  = integer_width;
	    min_width_   = integer_width;
	    signed_flag_ = true;
	    return expr_width_;
      }

      if (name=="$is_signed") {
	    PExpr *expr = parms_[0].parm;
	    if (expr == 0)
		  return 0;

              // The argument type/width is self-determined and doesn't
              // affect the result type/width.
            width_mode_t arg_mode = SIZED;
	    expr->test_width(des, scope, arg_mode);

	    expr_type_   = IVL_VT_BOOL;
	    expr_width_  = 1;
	    min_width_   = 1;
            signed_flag_ = false;

	    if (debug_elaborate)
		  cerr << get_fileline() << ": " << __func__ << ": "
		       << "test_width of $is_signed returns test_width"
		       << " of 1." << endl;

	    return expr_width_;
      }

	/* Get the return type of the system function by looking it up
	   in the sfunc_table. */
      const struct sfunc_return_type*sfunc_info = lookup_sys_func(name);

      expr_type_   = sfunc_info->type;
      expr_width_  = sfunc_info->wid;
      min_width_   = expr_width_;
      signed_flag_ = sfunc_info->signed_flag;

      is_overridden_ = sfunc_info->override_flag;

      if (debug_elaborate)
	    cerr << get_fileline() << ": " << __func__ << ": "
		 << "test_width of system function " << name
		 << " returns wid=" << expr_width_
		 << ", type=" << expr_type_ << "." << endl;

      return expr_width_;
}

/*
 * Get the function definition from the scope that we believe to be a
 * function. If it is not, return 0. If it is, handle the special case that we
 * may be still elaborating things. For example:
 *
 *    localparam foo = func(...)
 *
 * In this case, the function is not necessarily elaborated yet, and we need
 * to force enough elaboration that we can get a definition.
 */
static NetFuncDef* find_function_definition(Design*des, NetScope*,
					    NetScope*func)
{
      if (func && (func->type() == NetScope::FUNC)) {
	    if (func->elab_stage() < 2) {
		  func->need_const_func(true);
		  const PFunction*pfunc = func->func_pform();
		  ivl_assert(*func, pfunc);
		  pfunc->elaborate_sig(des, func);
	    }
	    return func->func_def();
      }
      return 0;
}

/* A one-dimensional fixed-size unpacked array variable. */
static const netuarray_t* fixed_array_method_receiver(const symbol_search_results&sr)
{
      if (!sr.net || sr.net->type() != NetNet::REG ||
	  sr.path_tail.size() != 1 || sr.path_head.empty() ||
	  !sr.path_head.back().index.empty() ||
	  !is_array_reduction_method(sr.path_tail.front().name))
	    return nullptr;

      const netuarray_t*utype =
	    dynamic_cast<const netuarray_t*>(sr.net->array_type());
      if (!utype || utype->static_dimensions().size() != 1) return nullptr;
      return utype;
}

void PECallFunction::prepare_fixed_iterator_(NetScope*scope, ivl_type_t element) const
{
      if (!fixed_item_ || fixed_item_->scope()->parent() != scope)
	    fixed_item_ = make_fixed_array_iterator(scope, *this, element, fixed_index_);
}

static NetExpr* elab_fixed_array_reduction(Design*des, const LineInfo&loc,
					   perm_string method, NetNet*net,
					   ivl_type_t element, PExpr*with_expr = nullptr,
					   NetNet*item = nullptr, NetNet*index = nullptr)
{
      if (!method_supports_integral(element) && !method_supports_real(element)) {
	    cerr << loc.get_fileline() << ": error: " << method
		 << "() reduction does not support this element type." << endl;
	    des->errors += 1;
	    return nullptr;
      }

      unique_ptr<NetExpr> value;
      if (with_expr) {
	      // The with expression determines the reduction type independently.
	    value.reset(elab_and_eval(des, item->scope(), with_expr, -1));
	    if (!value) return nullptr;
      }
      ivl_variable_type_t type = value ? value->expr_type() : element->base_type();
      if (!type_is_vectorable(type) &&
	  !(type == IVL_VT_REAL && (method == "sum" || method == "product"))) {
	    cerr << loc.get_fileline() << ": error: " << method
		 << "() reduction is not defined for " << type << "." << endl;
	    des->errors += 1;
	    return nullptr;
      }

      char name[64];
      snprintf(name, sizeof name, "$ivl_array_method$%s%s", method.str(),
	       value ? "_with" : "");
      NetESFunc*result;
      if (value) {
	    result = new NetESFunc(name, type, value->expr_width(), 4);
	    result->cast_signed(value->has_sign());
	    result->parm(1, value.release());
	    result->parm(2, new NetESignal(item));
	    result->parm(3, new NetESignal(index));
      } else {
	    result = new NetESFunc(name, element, 1);
      }
      result->set_line(loc);
      NetESignal*array = new NetESignal(net, nullptr);
      array->set_line(loc);
      result->parm(0, array);
      return result;
}

unsigned PECallFunction::test_width_reduction_(Design*des, NetScope*scope,
					       ivl_type_t element)
{
      if (!queue_item_ || queue_item_->scope()->parent() != scope)
	    queue_item_ = make_queue_iterator(scope, *this, element, queue_index_);
      width_mode_t mode = SIZED;
      with_expr_->test_width(des, queue_item_->scope(), mode);

      unsigned ew = ivl_type_packed_width(element);
      bool use_with_type = reduction_uses_with_type(with_expr_, ew,
						    peek_tail_name(path_));
      expr_type_ = use_with_type ? with_expr_->expr_type() : element->base_type();
      expr_width_ = use_with_type ? with_expr_->expr_width() : ew;
      signed_flag_ = use_with_type ? with_expr_->has_sign() : element->get_signed();
      min_width_ = expr_width_;
      return expr_width_;
}

/*
 * Set the type and width of a call of a built-in string method and
 * return the width, or return 0 if method_name is not a string method.
 */
unsigned PECallFunction::test_width_string_method_(perm_string method_name)
{
	// These string methods return an int.
      if ((method_name == "len") ||
	  (method_name == "compare") ||
	  (method_name == "icompare")) {
	    expr_type_  = IVL_VT_BOOL;
	    min_width_  = expr_width_ = 32;
	    signed_flag_= true;
	    return expr_width_;
      }

	// These string methods return a void.
	// They also cannot be used on a parameter.
      if ((method_name == "putc") ||
	  (method_name == "itoa") ||
	  (method_name == "hextoa") ||
	  (method_name == "octtoa") ||
	  (method_name == "bintoa") ||
	  (method_name == "realtoa")) {
	    expr_type_  = IVL_VT_VOID;
	    min_width_  = expr_width_ = 1;
	    signed_flag_= false;
	    return expr_width_;
      }

	// This string method returns a byte.
      if (method_name == "getc") {
	    expr_type_  = IVL_VT_BOOL;
	    min_width_  = expr_width_ = 8;
	    signed_flag_= true;
	    return expr_width_;
      }

	// These string methods return a string.
      if ((method_name == "toupper") ||
	  (method_name == "tolower") ||
	  (method_name == "substr")) {
	    expr_type_  = IVL_VT_STRING;
	    min_width_  = expr_width_ = 1;
	    signed_flag_= false;
	    return expr_width_;
      }

	// These string methods return an integer.
      if ((method_name == "atoi") ||
	  (method_name == "atohex") ||
	  (method_name == "atooct") ||
	  (method_name == "atobin")) {
	    expr_type_  = IVL_VT_LOGIC;
	    min_width_  = expr_width_ = integer_width;
	    signed_flag_= true;
	    return expr_width_;
      }

	// This string methods return a real.
      if (method_name == "atoreal") {
	    expr_type_   = IVL_VT_REAL;
	    min_width_   = expr_width_  = 1;
	    signed_flag_ = true;
	    return expr_width_;
      }

      return 0;
}

/*
 * Set the type and width of a call of a built-in enumeration method and
 * return the width, or return 0 if method_name is not an enumeration
 * method.
 */
unsigned PECallFunction::test_width_enum_method_(const netenum_t*enum_type,
						 perm_string method_name)
{
      if (method_name=="first" || method_name=="last"
	  || method_name=="prev" || method_name=="next") {
	    expr_type_  = IVL_VT_BOOL;
	    expr_width_ = enum_type->packed_width();
	    min_width_  = expr_width_;
	    signed_flag_= enum_type->get_signed();
	    return expr_width_;
      }
      if (method_name=="num") {
	    expr_type_  = IVL_VT_BOOL;
	    expr_width_ = 32;
	    min_width_  = expr_width_;
	    signed_flag_= true;
	    return expr_width_;
      }
      if (method_name=="name") {
	    expr_type_  = IVL_VT_STRING;
	    expr_width_ = 1;
	    min_width_  = 1;
	    signed_flag_= false;
	    return expr_width_;
      }
      return 0;
}

unsigned PECallFunction::test_width_method_(Design*des, NetScope*scope,
					    const symbol_search_results&search_results,
					    width_mode_t&)
{
      if (!gn_system_verilog())
	    return 0;

      if (NetNet*idx = fixed_array_index(search_results)) {
	    expr_type_ = idx->data_type();
	    expr_width_ = min_width_ = idx->vector_width();
	    signed_flag_ = idx->get_signed();
	    return expr_width_;
      }

      if (debug_elaborate) {
	    cerr << get_fileline() << ": PECallFunction::test_width_method_: "
		 << "search_results.path_head: " << search_results.path_head << endl;
	    cerr << get_fileline() << ": PECallFunction::test_width_method_: "
		 << "search_results.path_tail: " << search_results.path_tail << endl;
	    if (search_results.net)
		  cerr << get_fileline() << ": PECallFunction::test_width_method_: "
		       << "search_results.net->data_type: " << search_results.net->data_type() << endl;
	    if (search_results.net && search_results.net->net_type())
		  cerr << get_fileline() << ": PECallFunction::test_width_method_: "
		       << "search_results.net->net_type: " << *search_results.net->net_type() << endl;
	    if (search_results.par_val)
		  cerr << get_fileline() << ": PECallFunction::test_width_method_: "
		       << "search_results.par_val: " << *search_results.par_val << endl;
	    if (search_results.par_val && search_results.par_val->expr_type())
		  cerr << get_fileline() << ": PECallFunction::test_width_method_: "
		       << "search_results.par_val->expr_type: " << search_results.par_val->expr_type() << endl;
      }

      // A class-typed property method call gets its type from the
      // property class, not from the class that owns the property.
      if (search_results.path_tail.size() == 2) {
	    const netclass_t*owner = dynamic_cast<const netclass_t*>(
		  search_results.net ? search_results.net->net_type()
				     : search_results.type);
	    if (owner) {
		  perm_string prop_name = search_results.path_tail.front().name;
		  int pidx = owner->property_idx_from_name(prop_name);
		  if (pidx >= 0) {
			ivl_type_t prop = owner->get_prop_type(pidx);
			const auto*array = dynamic_cast<const netdarray_t*>(prop);
			if (with_expr_ && array && !dynamic_cast<const netassoc_t*>(array) &&
			    is_array_reduction_method(search_results.path_tail.back().name) &&
			    method_supports_integral(array->element_type()))
			      return test_width_reduction_(des, scope, array->element_type());

			if (prop && prop->base_type() == IVL_VT_STRING) {
			      if (unsigned wid = test_width_string_method_(
					search_results.path_tail.back().name))
				    return wid;
			}

			const netenum_t*prop_enum =
			      dynamic_cast<const netenum_t*>(prop);
			if (prop_enum && search_results.path_tail.front().index.empty())
			      return test_width_enum_method_(prop_enum,
					search_results.path_tail.back().name);

			const netclass_t*prop_cls =
			      dynamic_cast<const netclass_t*>(prop);
			if (prop_cls) {
			      NetScope*meth = prop_cls->method_from_name(
				    search_results.path_tail.back().name);
			      if (meth) {
				    const NetNet*res = meth->find_signal(meth->basename());
				    if (res) {
					  expr_type_   = res->data_type();
					  expr_width_  = res->vector_width();
					  min_width_   = expr_width_;
					  signed_flag_ = res->get_signed();
					  return expr_width_;
				    }
			      }
			}
		  }
	    }
      }

      // Chained class methods: obj.m1().m2() — width is that of the last call.
      if (search_results.path_tail.size() > 1) {
	    if (search_results.net && search_results.net->data_type()==IVL_VT_CLASS) {
		  const netclass_t* cur_class = dynamic_cast<const netclass_t*>(search_results.type);
		  if (cur_class) {
			size_t ntail = search_results.path_tail.size();
			size_t idx = 0;
			for (auto it = search_results.path_tail.begin()
				   ; it != search_results.path_tail.end() ; ++it, ++idx) {
			      perm_string mname = it->name;
			      NetScope*meth = cur_class->method_from_name(mname);
			      if (meth == 0) return 0;
			      const NetNet*res = meth->find_signal(meth->basename());
			      if (res == 0) return 0;
			      if (idx + 1 == ntail) {
				    expr_type_   = res->data_type();
				    expr_width_  = res->vector_width();
				    min_width_   = expr_width_;
				    signed_flag_ = res->get_signed();
				    return expr_width_;
			      }
			      cur_class = dynamic_cast<const netclass_t*>(res->net_type());
			      if (cur_class == 0) return 0;
			}
		  }
	    }
	    if (debug_elaborate) {
		  cerr << get_fileline() << ": PECallFunction::test_width_method_: "
		       << "Chained path tail (" << search_results.path_tail
		       << ") not supported for this expression type." << endl;
	    }
	    return 0;
      }

      ivl_assert(*this, search_results.path_tail.size() == 1);
      perm_string method_name = search_results.path_tail.back().name;

      if (const netuarray_t*utype = fixed_array_method_receiver(search_results)) {
	    ivl_type_t element = utype->element_type();
	    if (with_expr_ && (method_supports_integral(element) ||
			       method_supports_real(element))) {
		  prepare_fixed_iterator_(scope, element);
		  width_mode_t mode = SIZED;
		  with_expr_->test_width(des, fixed_item_->scope(), mode);
		  expr_type_ = with_expr_->expr_type();
		  expr_width_ = with_expr_->expr_width();
		  signed_flag_ = with_expr_->has_sign();
	    } else {
		  expr_type_ = element->base_type();
		  expr_width_ = ivl_type_packed_width(element);
		  signed_flag_ = element->get_signed();
	    }
	    min_width_ = expr_width_;
	    return expr_width_;
      }

	// Set the return value for a parameter or variable string method.
      if ((search_results.par_val && (search_results.par_val->expr_type() == IVL_VT_STRING)) ||
          (search_results.net     && (search_results.net->data_type()     == IVL_VT_STRING))) {
	    if (unsigned wid = test_width_string_method_(method_name))
		  return wid;
      }

      // Dynamic array variable without a select expression. The method
      // Dynamic array or queue without a select expression. The method
      // applies to the array itself. For example: <scope>.x.size();
      if (search_results.net &&
	  (search_results.net->data_type()==IVL_VT_DARRAY ||
	   search_results.net->data_type()==IVL_VT_QUEUE) &&
	  search_results.path_head.back().index.empty()) {

	    const NetNet*net = search_results.net;
	    const netdarray_t*darray = net->darray_type();
	    ivl_assert(*this, darray);

	    if (method_name == "size" ||
		(dynamic_cast<const netassoc_t*>(darray) &&
		 (method_name == "num" || method_name == "exists" ||
		  method_name == "first" || method_name == "last" ||
		  method_name == "next" || method_name == "prev"))) {
		  expr_type_  = IVL_VT_BOOL;
		  expr_width_ = 32;
		  min_width_  = expr_width_;
		  signed_flag_= true;
		  return expr_width_;
	    }

	    if (net->queue_type() &&
		(method_name=="pop_back" || method_name=="pop_front")) {
		  expr_type_  = darray->element_base_type();
		  expr_width_ = darray->element_width();
		  min_width_  = expr_width_;
		  signed_flag_= darray->get_signed();
		  return expr_width_;
	    }

	    if (is_array_reduction_method(method_name)) {
		  if (with_expr_ && !dynamic_cast<const netassoc_t*>(darray) &&
		      method_supports_integral(darray->element_type()))
			return test_width_reduction_(des, scope, darray->element_type());
		  expr_type_   = darray->element_base_type();
		  expr_width_  = darray->element_width();
		  min_width_   = expr_width_;
		  signed_flag_ = darray->get_signed();
		  return expr_width_;
	    }

	    if (method_name == "find" || method_name == "find_index" ||
		method_name == "unique" || method_name == "unique_index" ||
		method_name == "min" || method_name == "max") {
		  expr_type_   = IVL_VT_QUEUE;
		  expr_width_  = 1;
		  min_width_   = 1;
		  signed_flag_ = false;
		  return expr_width_;
	    }

	    if (method_name == "find_first" || method_name == "find_last") {
		  expr_type_   = darray->element_base_type();
		  expr_width_  = darray->element_width();
		  min_width_   = expr_width_;
		  signed_flag_ = darray->get_signed();
		  return expr_width_;
	    }

	    if (method_name == "find_first_index" || method_name == "find_last_index") {
		  expr_type_  = IVL_VT_BOOL;
		  expr_width_ = 32;
		  min_width_  = 32;
		  signed_flag_= true;
		  return expr_width_;
	    }

	    return 0;
      }

      // Queue variable with a select expression. The type of this expression
      // is the type of the object that will interpret the method. For
      // example:
      //    <scope>.x[e].len()
      // If for example x is a queue of strings, then x[e] is a string and
      // x[e].len() is the length of the string.
      if (search_results.net
	  && (search_results.net->data_type()==IVL_VT_QUEUE || search_results.net->data_type()==IVL_VT_DARRAY)
	  && search_results.path_head.back().index.size()) {

	    const NetNet*net = search_results.net;
	    const netdarray_t*darray = net->darray_type();
	    ivl_assert(*this, darray);

	      // Check for string methods if the base type is a string.
	    if (darray->element_base_type()==IVL_VT_STRING) {

		    // These string methods return an int.
		  if ((method_name == "len") ||
		      (method_name == "compare") ||
		      (method_name == "icompare")) {
			expr_type_  = IVL_VT_BOOL;
			min_width_  = expr_width_ = 32;
			signed_flag_= true;
			return expr_width_;
		  }

		    // These string methods return a void.
		    // They also cannot be used on a parameter.
		  if ((method_name == "putc") ||
		      (method_name == "itoa") ||
		      (method_name == "hextoa") ||
		      (method_name == "octtoa") ||
		      (method_name == "bintoa") ||
		      (method_name == "realtoa")) {
			expr_type_  = IVL_VT_VOID;
			min_width_  = expr_width_ = 1;
			signed_flag_= false;
			return expr_width_;
		  }

		    // This string method returns a byte.
		  if (method_name == "getc") {
			expr_type_  = IVL_VT_BOOL;
			min_width_  = expr_width_ = 8;
			signed_flag_= true;
			return expr_width_;
		  }

		    // These string methods return a string.
		  if ((method_name == "toupper") ||
		      (method_name == "tolower") ||
		      (method_name == "substr")) {
			expr_type_  = IVL_VT_STRING;
			min_width_  = expr_width_ = 1;
			signed_flag_= false;
			return expr_width_;
		  }

		    // These string methods return an integer.
		  if ((method_name == "atoi") ||
		      (method_name == "atohex") ||
		      (method_name == "atooct") ||
		      (method_name == "atobin")) {
			expr_type_  = IVL_VT_LOGIC;
			min_width_  = expr_width_ = integer_width;
			signed_flag_= true;
			return expr_width_;
		  }

		    // This string methods return a real.
		  if (method_name == "atoreal") {
			expr_type_   = IVL_VT_REAL;
			min_width_   = expr_width_  = 1;
			signed_flag_ = true;
			return expr_width_;
		  }
	    }
      }

      // Enumeration variable. Check for the various enumeration methods.
      if (search_results.net && search_results.net->enumeration())
	    return test_width_enum_method_(search_results.net->enumeration(),
					   method_name);

      // Class variables. In this case, the search found the class instance,
      // and the scope is the scope where the instance lives. The class method
      // in turn defines it's own scope. Use that to find the return value.
      if (search_results.net && search_results.net->data_type()==IVL_VT_CLASS) {
	    const netclass_t *class_type = dynamic_cast<const netclass_t*>(search_results.type);
	    ivl_assert(*this, class_type);
	    NetScope*method = class_type->method_from_name(method_name);

	    if (method == 0) {
		  return 0;
	    }

	    if (debug_elaborate) {
		  cerr << get_fileline() << ": PECallFunction::test_width_method_: "
		       << "Found method " << scope_path(method) << "(...)" << endl;
	    }

	    // Get the return value of the method function.
	    if (const NetNet*res = method->find_signal(method->basename())) {
		  expr_type_   = res->data_type();
		  expr_width_  = res->vector_width();
		  min_width_   = expr_width_;
		  signed_flag_ = res->get_signed();

		  if (debug_elaborate) {
			cerr << get_fileline() << ": PECallFunction::test_width_method_: "
			     << "test_width of class method returns width " << expr_width_
			     << ", type=" << expr_type_
			     << "." << endl;
		  }
		  return expr_width_;
	    }
	    return 0;
      }

      if (debug_elaborate) {
	    cerr << get_fileline() << ": PECallFunction::test_width_method_: "
		 << "I give up." << endl;
      }
      return 0;
}

unsigned PECallFunction::test_width_chain_(Design*des, NetScope*scope,
					   width_mode_t&)
{
      expr_width_ = 0;
      PECallFunction* inner_pf = dynamic_cast<PECallFunction*>(chain_prefix_);
      if (inner_pf == 0) return 0;

      const netclass_t* cls = resolve_call_chain_prefix_class(des, scope, inner_pf);
      if (cls == 0) return 0;

      perm_string mname = peek_tail_name(path_);
      NetScope* mscope = cls->method_from_name(mname);
      if (mscope == 0) return 0;

      const NetFuncDef* mdef = mscope->func_def();
      if (mdef == 0 || mdef->is_void()) return 0;

      const NetNet* mres = mscope->find_signal(mscope->basename());
      if (mres == 0) return 0;

      expr_type_   = mres->data_type();
      expr_width_  = mres->vector_width();
      min_width_   = expr_width_;
      signed_flag_ = mres->get_signed();
      return expr_width_;
}

unsigned PECallFunction::test_width(Design*des, NetScope*scope,
                                    width_mode_t&mode)
{
      if (chain_prefix_) return test_width_chain_(des, scope, mode);

      if (debug_elaborate) {
	    cerr << get_fileline() << ": PECallFunction::test_width: "
		 << "path_: " << path_ << endl;
	    cerr << get_fileline() << ": PECallFunction::test_width: "
		 << "mode: " << width_mode_name(mode) << endl;
      }

      if (peek_tail_name(path_)[0] == '$')
	    return test_width_sfunc_(des, scope, mode);

      // Search for the symbol. This should turn up a scope.
      symbol_search_results search_results;
      bool search_flag = symbol_search(this, des, scope, path_, lexical_pos(),
				       &search_results,
				       SYMBOL_SEARCH_ALLOW_FORWARD_REFERENCE);

      if (debug_elaborate) {
	    cerr << get_fileline() << ": PECallFunction::test_width: "
		 << "search_flag: " << (search_flag? "true" : "false") << endl;
	    if (search_results.scope)
		  cerr << get_fileline() << ": PECallFunction::test_width: "
		       << "search_results.scope: " << scope_path(search_results.scope) << endl;
	    if (search_results.net)
		  cerr << get_fileline() << ": PECallFunction::test_width: "
		       << "search_results.net: " << search_results.net->name() << endl;
	    cerr << get_fileline() << ": PECallFunction::test_width: "
		 << "search_results.path_head: " << search_results.path_head << endl;
	    cerr << get_fileline() << ": PECallFunction::test_width: "
		 << "search_results.path_tail: " << search_results.path_tail << endl;
      }

      // Nothing found? Return nothing.
      if (!search_flag) {
	    expr_width_ = 0;
	    min_width_ = 0;
	    signed_flag_ = false;
	    if (debug_elaborate) {
		  cerr << get_fileline() << ": PECallFunction::test_width: "
		       << "Not found, returning nil width results." << endl;
	    }
	    return expr_width_;
      }

      // Catch the special case that this is not a scope, but that we
      // are in fact in a function calling ourself recursively. For
      // example:
      //
      //   function integer factoral;
      //      input integer n;
      //      begin
      //        if (n > 1)
      //          factorial = n * factorial(n-1); <== HERE
      //        else
      //          factorial = n;
      //      end
      //    endfunction
      //
      // In this case, the call to factorial within itself will find the
      // net "factorial", but we can notice that the scope is a function
      // with the same name as the function.
      if (test_function_return_value(search_results)) {

	    if (debug_elaborate) {
		  cerr << get_fileline() << ": PECallFunction::test_width: "
		       << "Net " << search_results.net->name()
		       << " is actually a function call to " << scope_path(search_results.scope)
		       << "." << endl;
	    }

	    const NetNet*res = search_results.net;
	    expr_type_   = res->data_type();
	    expr_width_  = res->vector_width();
            min_width_   = expr_width_;
            signed_flag_ = res->get_signed();

	    if (debug_elaborate)
		  cerr << get_fileline() << ": PECallFunction::test_width: "
		       << "test_width of function returns width " << dec << expr_width_
		       << ", type=" << expr_type_
		       << "." << endl;

	    return expr_width_;

      }

      // If the symbol is found, but is not a scope...
      if (!search_results.is_scope()) {

	      // A function called through a virtual interface is not
	      // supported. The elaboration reports that.
	    if (is_vif_member_path(search_results))
		  return 0;

	    if (!search_results.path_tail.empty()) {
		  return test_width_method_(des, scope, search_results, mode);
	    }

	    // I don't know what to do about this.
	    if (debug_elaborate) {
		  cerr << get_fileline() << ": PECallFunction::test_width: "
		       << "I don't know how to handle non-scopes here." << endl;
	    }
	    return 0;
      }


      NetFuncDef*def = find_function_definition(des, scope, search_results.scope);
      if (def == 0) {
	    // If this is an access function, then the width and
	    // type are known by definition.
	    if (find_access_function(path_)) {
		  expr_type_   = IVL_VT_REAL;
		  expr_width_  = 1;
		  min_width_   = 1;
                  signed_flag_ = true;

		  return expr_width_;
	    }

	    // I don't know what to do about this.
	    if (debug_elaborate) {
		  cerr << get_fileline() << ": PECallFunction::test_width: "
		       << "Scope is not a function." << endl;
	    }
	    return 0;
      }

      if (def->is_void())
	    return 0;

      NetScope*dscope = def->scope();
      ivl_assert(*this, dscope);

      if (const NetNet*res = dscope->find_signal(dscope->basename())) {
	    expr_type_   = res->data_type();
	    expr_width_  = res->vector_width();
            min_width_   = expr_width_;
            signed_flag_ = res->get_signed();

	    if (debug_elaborate)
		  cerr << get_fileline() << ": PECallFunction::test_width: "
		       << "test_width of function returns width " << expr_width_
		       << ", type=" << expr_type_
		       << "." << endl;

	    return expr_width_;
      }

      ivl_assert(*this, 0);
      return 0;
}

NetExpr*PECallFunction::cast_to_width_(NetExpr*expr, unsigned wid) const
{
	// The argument failed to elaborate, and that has been reported.
      if (expr == 0) return 0;

      if (debug_elaborate) {
            cerr << get_fileline() << ": PECallFunction::cast_to_width_: "
		 << "cast to " << wid
                 << " bits " << (signed_flag_ ? "signed" : "unsigned")
		 << " from expr_width()=" << expr->expr_width() << endl;
      }

      return cast_to_width(expr, wid, signed_flag_, *this);
}

/*
 * Given a call to a system function, generate the proper expression
 * nodes to represent the call in the netlist. Since we don't support
 * size_tf functions, make assumptions about widths based on some
 * known function names.
 */
NetExpr* PECallFunction::elaborate_sfunc_(Design*des, NetScope*scope,
                                          unsigned expr_wid,
                                          unsigned flags) const
{
      perm_string name = peek_tail_name(path_);

      // System functions don't have named parameters
      for (const auto &parm : parms_) {
	    if (!parm.name.nil()) {
		  des->errors++;
		  cerr << parm.get_fileline() << ": error: "
		       << "The system function `" << name
		       << "` has no argument called `" << parm.name << "`."
		       << endl;
	    }
      }

	/* Catch the special case that the system function is the
	   $ivl_unsigned function. In this case the second argument is
	   the size of the expression, but should already be accounted
	   for so treat this very much like the $unsigned() function. */
      if (name=="$ivlh_to_unsigned") {
	    ivl_assert(*this, parms_.size()==2);

	    const PExpr *expr = parms_[0].parm;
	    ivl_assert(*this, expr);
	    NetExpr*sub = expr->elaborate_expr(des, scope, expr->expr_width(), flags);
	    return cast_to_width_(sub, expr_wid);
      }

	/* Catch the special case that the system function is the $signed
	   function. Its argument will be evaluated as a self-determined
           expression. */
      if (name=="$signed" || name=="$unsigned") {
	    if ((parms_.size() != 1) || !parms_[0].parm) {
		  cerr << get_fileline() << ": error: The " << name
		       << " function takes exactly one(1) argument." << endl;
		  des->errors += 1;
		  return 0;
	    }

            if (!type_is_vectorable(expr_type_)) {
	          cerr << get_fileline() << ": error: The argument to "
		       << name << " must be a vector type." << endl;
	          des->errors += 1;
	          return 0;
            }

	    if (debug_elaborate) {
		  cerr << get_fileline() << ": PECallFunction::elaborate_sfunc_: "
		       << name << " expression is the argument cast to expr_wid=" << expr_wid << endl;
	    }
	    const PExpr *expr = parms_[0].parm;
	    NetExpr*sub = expr->elaborate_expr(des, scope, expr_width_, flags);

	    return cast_to_width_(sub, expr_wid);
      }

	/* Interpret the internal $sizeof system function to return
	   the bit width of the sub-expression. The value of the
	   sub-expression is not used, so the expression itself can be
	   deleted. */
      if (name=="$sizeof" || name=="$bits") {
	    if ((parms_.size() != 1) || !parms_[0].parm) {
		  cerr << get_fileline() << ": error: The " << name
		       << " function takes exactly one(1) argument." << endl;
		  des->errors += 1;
		  return 0;
	    }

	    if (name=="$sizeof")
		  cerr << get_fileline() << ": warning: $sizeof is deprecated."
		       << " Use $bits() instead." << endl;

	    PExpr *expr = parms_[0].parm;

	    uint64_t use_width = 0;
	    if (expr->test_type(des, scope)) {
		  ivl_type_t data_type = expr->elaborate_type(des, scope);
		  if (!data_type)
			return nullptr;
		  use_width = 1;
		  while (const netuarray_t *utype =
			 dynamic_cast<const netuarray_t*>(data_type)) {
			use_width = netrange_width(utype->static_dimensions(),
			                           use_width);
			data_type = utype->element_type();
		  }
		  if (!data_type->packed()) {
			use_width = 0;
			cerr << get_fileline() << ": error: "
			     << "Invalid data type for " << name << "()."
			     << endl;
			des->errors++;
		  } else {
			use_width *= data_type->packed_width();
		  }
		  if (debug_elaborate) {
			cerr << get_fileline() << ": PECallFunction::elaborate_sfunc_: "
			     << " Packed width of type argument is " << use_width << endl;
		  }

	    } else {
		  switch(expr->expr_type()) {
		    case IVL_VT_BOOL:
		    case IVL_VT_LOGIC: // This also covers IVL_VT_VECTOR
		    case IVL_VT_STRING:
			break;
		    case IVL_VT_NO_TYPE:
			cerr << get_fileline() << ": error: Argument with no known data type '"
			     << *expr << "' passed to " << name << "()." << endl;
			des->errors++;
			break;
		    case IVL_VT_REAL:
			  // Traditionally iverilog returned 1 for the width of a real.
			  // Since 1800-2012 this is now forbidden by the standard.
			  // To support older code skip the error when requested.
			if (gn_allow_real_arg_to_bits) break;
			cerr << get_fileline() << ": error: Real argument '"
			     << *expr << "' passed to " << name << "()." << endl;
			des->errors++;
			break;
		    default:
			cerr << get_fileline() << ": sorry: Argument '" << *expr << "' of type '"
			     << expr->expr_type() << "' passed to " << name << "(). is not "
			        "currently supported" << endl;
			des->errors++;
		  }
		  use_width = expr->expr_width();
		  if (debug_elaborate) {
			cerr << get_fileline() << ": PECallFunction::elaborate_sfunc_: "
			     << " Width of expression argument is " << use_width << endl;
		  }
	    }

	    verinum val (use_width, integer_width);
	    NetEConst*sub = new NetEConst(val);
	    sub->set_line(*this);

	    return cast_to_width_(sub, expr_wid);
      }

	/* Interpret the internal $is_signed system function to return
	   a single bit flag -- 1 if the expression is signed, 0
	   otherwise. */
      if (name=="$is_signed") {
	    if ((parms_.size() != 1) || !parms_[0].parm) {
		  cerr << get_fileline() << ": error: The " << name
		       << " function takes exactly one(1) argument." << endl;
		  des->errors += 1;
		  return 0;
	    }

	    const PExpr *expr = parms_[0].parm;

	    verinum val (expr->has_sign() ? verinum::V1 : verinum::V0, 1);
	    NetEConst*sub = new NetEConst(val);
	    sub->set_line(*this);

	    return cast_to_width_(sub, expr_wid);
      }

      unsigned nparms = parms_.size();

      NetESFunc*fun = new NetESFunc(name, expr_type_, expr_width_, nparms, is_overridden_);
      fun->set_line(*this);

      bool need_const = NEED_CONST & flags;

	/* We don't support evaluating overridden functions. */
      if (is_overridden_ && (need_const || scope->need_const_func())) {
	    cerr << get_fileline() << ": sorry: Cannot evaluate "
		    "overridden system function." << endl;
	    des->errors += 1;
      }

      if (is_overridden_ || !fun->is_built_in()) {
	    if (scope->need_const_func()) {
		  cerr << get_fileline() << ": error: " << name
		       << " is not a built-in function, so cannot"
		       << " be used in a constant function." << endl;
		  des->errors += 1;
	    }
	    scope->is_const_func(false);
      }

	/* Now run through the expected parameters. If we find that
	   there are missing parameters, print an error message.

	   While we're at it, try to evaluate the function parameter
	   expression as much as possible, and use the reduced
	   expression if one is created. */

	/* These functions can work in a constant context with a signal expression. */
      if ((nparms == 1) && (dynamic_cast<PEIdent*>(parms_[0].parm))) {
	    if (strcmp(name, "$dimensions") == 0) need_const = false;
	    else if (strcmp(name, "$high") == 0) need_const = false;
	    else if (strcmp(name, "$increment") == 0) need_const = false;
	    else if (strcmp(name, "$left") == 0) need_const = false;
	    else if (strcmp(name, "$low") == 0) need_const = false;
	    else if (strcmp(name, "$right") == 0) need_const = false;
	    else if (strcmp(name, "$size") == 0) need_const = false;
	    else if (strcmp(name, "$unpacked_dimensions") == 0) need_const = false;
      }

      unsigned parm_errors = 0;
      unsigned missing_parms = 0;
      for (unsigned idx = 0 ;  idx < nparms ;  idx += 1) {
	    PExpr *expr = parms_[idx].parm;
	    if (expr) {
		  NetExpr*tmp = elab_sys_task_arg(des, scope, name, idx,
                                                  expr, need_const);
                  if (tmp) {
                        fun->parm(idx, tmp);
                  } else {
                        parm_errors += 1;
                        fun->parm(idx, 0);
                  }
	    } else {
		  missing_parms += 1;
		  fun->parm(idx, 0);
	    }
      }

      if (missing_parms > 0) {
	    cerr << get_fileline() << ": error: The function " << name
		 << " has been called with missing/empty parameters." << endl;
	    cerr << get_fileline() << ":      : Verilog doesn't allow "
		 << "passing empty parameters to functions." << endl;
	    des->errors += 1;
      }

      if (missing_parms || parm_errors)
            return 0;

      if (name=="$cast") {
	    if (nparms != 2) {
		  cerr << get_fileline() << ": error: The $cast function "
		       << "takes exactly two(2) arguments." << endl;
		  des->errors += 1;
		  return 0;
	    }
	    if (!check_class_cast_args(des, this, fun->parm(0), fun->parm(1)))
		  return 0;
      }

	/* The run time $size cannot handle a string class property (or an
	   element of a class property that is an array of strings). The
	   $size of a string is its length, so use the string length. */
      if (name=="$size" && nparms==1 && !is_overridden_
	  && dynamic_cast<const NetEProperty*>(fun->parm(0))
	  && fun->parm(0)->expr_type()==IVL_VT_STRING) {
	    NetESFunc*len = new NetESFunc("$ivl_string_method$len",
					  &netvector_t::atom2s32, 1);
	    len->set_line(*this);
	    len->parm(0, fun->parm(0)->dup_expr());
	    delete fun;
	    fun = len;
      }

      return pad_to_width(fun, expr_wid, signed_flag_, *this);
}

NetExpr* PECallFunction::elaborate_access_func_(Design*des, NetScope*scope,
						ivl_nature_t nature) const
{
	// An access function must have 1 or 2 arguments.
      ivl_assert(*this, parms_.size()==2 || parms_.size()==1);

      NetBranch*branch = 0;

      if (parms_.size() == 1) {
	    PExpr *arg1 = parms_[0].parm;
	    const PEIdent*arg_ident = dynamic_cast<PEIdent*> (arg1);
	    ivl_assert(*this, arg_ident);

	    const pform_name_t&path = arg_ident->path().name;
	    ivl_assert(*this, path.size()==1);
	    perm_string name = peek_tail_name(path);

	    NetNet*sig = scope->find_signal(name);
	    ivl_assert(*this, sig);

	    ivl_discipline_t dis = sig->get_discipline();
	    ivl_assert(*this, dis);
	    ivl_assert(*this, nature == dis->potential() || nature == dis->flow());

	    NetNet*gnd = des->find_discipline_reference(dis, scope);

	    if ( (branch = find_existing_implicit_branch(sig, gnd)) ) {
		  if (debug_elaborate)
			cerr << get_fileline() << ": debug: "
			     << "Re-use implicit branch from "
			     << branch->get_fileline() << endl;
	    } else {
		  branch = new NetBranch(dis);
		  branch->set_line(*this);
		  connect(branch->pin(0), sig->pin(0));
		  connect(branch->pin(1), gnd->pin(0));

		  des->add_branch(branch);
		  join_island(branch);

		  if (debug_elaborate)
			cerr << get_fileline() << ": debug: "
			     << "Create implicit branch." << endl;

	    }

      } else {
	    ivl_assert(*this, 0);
      }

      NetExpr*tmp = new NetEAccess(branch, nature);
      tmp->set_line(*this);
      return tmp;
}

/*
 * Routine to look for and build enumeration method calls.
 */
static NetExpr* check_for_enum_methods(const LineInfo*li,
                                       Design*des, NetScope*scope,
                                       const netenum_t*netenum,
                                       const pform_scoped_name_t&use_path,
                                       perm_string method_name,
                                       NetExpr*expr,
                                       const std::vector<named_pexpr_t> &parms)
{
      if (debug_elaborate) {
	    cerr << li->get_fileline() << ": " << __func__ << ": "
		 << "Check for method " << method_name
		 << " of enumeration at " << netenum->get_fileline()
		 << endl;
	    cerr << li->get_fileline() << ": " << __func__ << ": "
		 << "use_path=" << use_path << endl;
	    cerr << li->get_fileline() << ": " << __func__ << ": "
		 << "expr=" << *expr << endl;
      }

      // First, look for some special methods that can be replace with
      // constant literals. These get properties of the enumeration type, and
      // so can be fully evaluated at compile time.

      if (method_name == "num") {
	    // The "num()" method returns the number of elements. This is
	    // actually a static constant, and can be replaced at compile time
	    // with a constant value.
	    if (parms.size() != 0) {
		  cerr << li->get_fileline() << ": error: enumeration "
		          "method " << use_path << " does not "
		          "take an argument." << endl;
		  des->errors += 1;
	    }
	    NetEConst*tmp = make_const_val(netenum->size());
	    tmp->set_line(*li);
	    delete expr; // The elaborated enum variable is not needed.
	    return tmp;
      }

      if (method_name == "first") {
	    // The "first()" method returns the first enumeration value. This
	    // doesn't actually care about the constant value, and instead
	    // returns as a constant literal the first value of the enumeration.
	    if (parms.size() != 0) {
		  cerr << li->get_fileline() << ": error: enumeration "
		          "method " << use_path << " does not "
		          "take an argument." << endl;
		  des->errors += 1;
	    }
	    netenum_t::iterator item = netenum->first_name();
	    NetEConstEnum*tmp = new NetEConstEnum(item->first, netenum, item->second);
	    tmp->set_line(*li);
	    delete expr; // The elaborated enum variable is not needed.
	    return tmp;
      }

      if (method_name == "last") {
	    // The "last()" method returns the first enumeration value. This
	    // doesn't actually care about the constant value, and instead
	    // returns as a constant literal the last value of the enumeration.
	    if (parms.size() != 0) {
		  cerr << li->get_fileline() << ": error: enumeration "
		          "method " << use_path << " does not "
		          "take an argument." << endl;
		  des->errors += 1;
	    }
	    netenum_t::iterator item = netenum->last_name();
	    NetEConstEnum*tmp = new NetEConstEnum(item->first, netenum, item->second);
	    tmp->set_line(*li);
	    delete expr; // The elaborated enum variable is not needed.
	    return tmp;
      }

      NetESFunc*sys_expr;

      if (method_name == "name") {
	    // The "name()" method returns the name of the current enumeration
	    // value. The generated system task takes the enumeration
	    // definition and the enumeration value. The return value is the
	    // string name of the enumeration.
	    if (parms.size() != 0) {
		  cerr << li->get_fileline() << ": error: enumeration "
		          "method " << use_path << " does not "
		          "take an argument." << endl;
		  des->errors += 1;
	    }

	    // Generate the internal system function. Make sure the return
	    // value is "string" type.
	    sys_expr = new NetESFunc("$ivl_enum_method$name",
				     &netstring_t::type_string, 2);
	    NetENetenum* def = new NetENetenum(netenum);
	    def->set_line(*li);
	    sys_expr->parm(0, def);
	    sys_expr->parm(1, expr);

      } else if (method_name == "next" || method_name == "prev") {
	    static const std::vector<perm_string> parm_names = {
		  perm_string::literal("N"),
	    };
	    auto args = map_named_args(des, parm_names, parms);

	      // Process the method argument if it is available.
	    NetExpr *count = nullptr;
	    if (args.size() != 0 && args[0]) {
		  count = elaborate_rval_expr(des, scope, &netvector_t::atom2u32,
					      args[0]);
		  if (!count) {
			cerr << li->get_fileline() << ": error: unable to elaborate "
				"enumeration method argument " << use_path << "."
			     << method_name << "(" << args[0] << ")." << endl;
			des->errors++;
		  } else if (const NetEEvent *evt = dynamic_cast<NetEEvent*> (count)) {
			cerr << evt->get_fileline() << ": error: An event '"
			     << evt->event()->name() << "' cannot be an enumeration "
				"method argument." << endl;
			des->errors++;
		  }
	    }

	    // The "next()" and "prev()" methods returns the next or previous enumeration value.
	    if (args.size() > 1) {
		  cerr << li->get_fileline() << ": error: enumeration "
		          "method " << use_path << " takes at "
		          "most one argument." << endl;
		  des->errors += 1;
	    }

	    const char *func_name;
	    if (method_name == "next")
		  func_name = "$ivl_enum_method$next";
	    else
		  func_name = "$ivl_enum_method$prev";

	    sys_expr = new NetESFunc(func_name, netenum,
	                             2 + (count != nullptr));
	    NetENetenum* def = new NetENetenum(netenum);
	    def->set_line(*li);
	    sys_expr->parm(0, def);
	    sys_expr->parm(1, expr);
	    if (count) sys_expr->parm(2, count);

      } else {
	    // This is an unknown enumeration method.
	    cerr << li->get_fileline() << ": error: Unknown enumeration "
	            "method " << use_path << "." << method_name << "()."
	         << endl;
	    des->errors += 1;
	    return expr;
      }

      sys_expr->set_line(*li);

      if (debug_elaborate) {
	    cerr << li->get_fileline() << ": " << __func__ << ": Generate "
	         << sys_expr->name() << "(" << use_path << ")" << endl;
      }

      return sys_expr;
}

bool calculate_part(const LineInfo*li, Design*des, NetScope*scope,
		    const index_component_t&index, long&off, unsigned long&wid)
{
      if (index.sel == index_component_t::SEL_BIT_LAST) {
	    cerr << li->get_fileline() << ": sorry: "
		 << "Last element select expression "
		 << "not supported." << endl;
	    des->errors += 1;
	    return false;
      }

	// Evaluate the last index expression into a constant long.
      NetExpr*texpr = elab_and_eval(des, scope, index.msb, -1, true);
      long msb;
      if (texpr == 0 || !eval_as_long(msb, texpr)) {
	    cerr << li->get_fileline() << ": error: "
		  "Array/part index expressions must be constant here." << endl;
	    des->errors += 1;
	    return false;
      }

      delete texpr;

      long lsb = msb;
      if (index.lsb) {
	    texpr = elab_and_eval(des, scope, index.lsb, -1, true);
	    if (texpr==0 || !eval_as_long(lsb, texpr)) {
		  cerr << li->get_fileline() << ": error: "
			"Array/part index expressions must be constant here." << endl;
		  des->errors += 1;
		  return false;
	    }

	    delete texpr;
      }

      switch (index.sel) {
	  case index_component_t::SEL_BIT:
	    off = msb;
	    wid = 1;
	    return true;

	  case index_component_t::SEL_PART:
	    off = lsb;
	    if (msb >= lsb) {
		  wid = msb - lsb + 1;
	    } else {
		  wid = lsb - msb + 1;
	    }
	    return true;

	  case index_component_t::SEL_IDX_UP:
	    wid = lsb;
	    off = msb;
	    break;

	  case index_component_t::SEL_IDX_DO:
	    wid = lsb;
	    off = msb - lsb + 1;
	    break;

	  default:
	    ivl_assert(*li, 0);
	    break;
      }
      return true;
}

/*
 * Follow the member path through the packed struct type, and calculate
 * the part of the struct that it selects: the offset of the part from
 * the LSB of the struct, its width and the type of the last member. The
 * name is the name of the object, for error messages. Return false if
 * there are errors. If a constant select of a member is out of range,
 * set out_of_range; the selected part is then all 'bx.
 */
static bool calculate_struct_member_part(const LineInfo*li,
					 Design*des, NetScope*scope,
					 const netstruct_t*struct_type,
					 perm_string name,
					 pform_name_t member_path,
					 unsigned long&off,
					 unsigned long&use_width,
					 ivl_type_t&member_type,
					 bool&out_of_range)
{
	// These make up the "part" select that is the equivilent of
	// following the member path through the nested structs. To
	// start with, the off[set] is zero, and use_width is the
	// width of the entire variable. The first member_comp is at
	// some offset within the variable, and will have a reduced
	// width. As we step through the member_path the off
	// increases, and use_width shrinks.
      off = 0;
      use_width = struct_type->packed_width();
      member_type = 0;
      out_of_range = false;

      pform_name_t completed_path;
      do {
	    const name_component_t member_comp = member_path.front();
	    const perm_string&member_name = member_comp.name;

	    if (debug_elaborate) {
		  cerr << li->get_fileline() << ": check_for_struct_members: "
		       << "Processing member_comp=" << member_comp
		       << " (completed_path=" << completed_path << ")"
		       << endl;
	    }

	      // Calculate the offset within the packed structure of the
	      // member, and any indices. We will add in the offset of the
	      // struct into the packed array later. Note that this works
	      // for packed unions as well (although the offset will be 0
	      // for union members).
	    unsigned long tmp_off;
	    const netstruct_t::member_t* member = struct_type->packed_member(member_name, tmp_off);

	    if (member == 0) {
		  cerr << li->get_fileline() << ": error: Member " << member_name
		       << " is not a member of struct type of "
		       << name;
		  if (!completed_path.empty())
			cerr << "." << completed_path;
		  cerr << "." << endl;
		  des->errors += 1;
		  return false;
	    }
	    member_type = member->net_type;
	    if (debug_elaborate) {
		  cerr << li->get_fileline() << ": check_for_struct_members: "
		       << "Member type: " << *member_type
		       << " (" << typeid(*member_type).name() << ")"
		       << endl;
	    }

	    off += tmp_off;
	    ivl_assert(*li, use_width >= (unsigned long)member_type->packed_width());
	    use_width = member_type->packed_width();

	      // At this point, off and use_width are the part select
	      // expressed by the member_comp, which is a member of the
	      // struct. We can further refine the part select with any
	      // indices that might be present.

	    if (const netstruct_t*tmp_struct = dynamic_cast<const netstruct_t*>(member_type)) {
		    // If the member is itself a struct, then get
		    // ready to go on to the next iteration.
		  struct_type = tmp_struct;

	    } else if (const netenum_t*tmp_enum = dynamic_cast<const netenum_t*> (member_type)) {

		    // If the element is an enum, then we only need to check if
		    // there is a part select for it
		  if (debug_elaborate) {
			cerr << li->get_fileline() << ": check_for_struct_members: "
			     << "Tail element is an enum" << *tmp_enum
			     << endl;
		  }
		  struct_type = 0;

		  if (!member_comp.index.empty()) {

			if (member_comp.index.size() > 1) {
			      cerr << li->get_fileline() << ": error: "
				   << "Too many index expressions for enum member." << endl;
			      des->errors += 1;
			      return false;
			}

			long tail_off = 0;
			unsigned long tail_wid = 0;
			bool rc = calculate_part(li, des, scope, member_comp.index.back(), tail_off, tail_wid);
			if (! rc) return false;

			off += tail_off;
			use_width = tail_wid;
		  }

	    } else if (const netvector_t*mem_vec = dynamic_cast<const netvector_t*>(member_type)) {

		  if (debug_elaborate) {
			cerr << li->get_fileline() << ": check_for_struct_members: "
			     << "member_comp=" << member_comp
			     << " has " << member_comp.index.size() << " indices."
			     << endl;
		  }

		    // If the member type is a netvector_t, then it is a
		    // vector of atom or scaler objects. For example, if the
		    // l-value expression is "foo.member[1][2]",
		    // then the member should be something like:
		    //    ... logic [h:l][m:n] member;
		    // There should be index expressions index the vector
		    // down, but there doesn't need to be all of them. We
		    // can, for example, be selecting a part of the vector.

		    // We only need to process this if there are any
		    // index expressions. If not, then the packed
		    // vector can be handled atomically.

		    // In any case, this should be the tail of the
		    // member_path, because the array element of this
		    // kind of array cannot be a struct.
		  if (!member_comp.index.empty()) {
			  // These are the dimensions defined by the type
			const netranges_t&mem_packed_dims = mem_vec->packed_dims();

			if (member_comp.index.size() > mem_packed_dims.size()) {
			      cerr << li->get_fileline() << ": error: "
				   << "Too many index expressions for member." << endl;
			      des->errors += 1;
			      return false;
			}

			  // Evaluate all but the last index expression, into prefix_indices.
			list<long>prefix_indices;
			bool rc = evaluate_index_prefix(des, scope, prefix_indices, member_comp.index);
			ivl_assert(*li, rc);

			if (debug_elaborate) {
			      cerr << li->get_fileline() << ": check_for_struct_members: "
				   << "prefix_indices.size()==" << prefix_indices.size()
				   << ", mem_packed_dims.size()==" << mem_packed_dims.size()
				   << endl;
			}

			long tail_off = 0;
			unsigned long tail_wid = 0;
			rc = calculate_part(li, des, scope, member_comp.index.back(), tail_off, tail_wid);
			if (! rc) return false;

			if (debug_elaborate) {
			      cerr << li->get_fileline() << ": check_for_struct_member: "
				   << "calculate_part for tail returns tail_off=" << tail_off
				   << ", tail_wid=" << tail_wid
				   << endl;
			}


			  // Now use the prefix_to_slice function to calculate the
			  // offset and width of the addressed slice
			  // of the member. The lwid comming out of
			  // the prefix_to_slice is the number of
			  // elements, and should be 1. The tmp_wid it
			  // the bit with of the result.
			long loff;
			unsigned long lwid;
			if (!prefix_to_slice(mem_packed_dims, prefix_indices, tail_off, loff, lwid)) {
			      if (warn_ob_select) {
				    cerr << li->get_fileline() << ": warning: "
					 << "Select of member " << member_name
					 << " is out of range, returning 'bx." << endl;
			      }
			      use_width = lwid * tail_wid;
			      out_of_range = true;
			      return true;
			}

			if (debug_elaborate) {
			      cerr << li->get_fileline() << ": check_for_struct_members: "
				   << "Calculate loff=" << loff << " lwid=" << lwid
				   << " tail_off=" << tail_off << " tail_wid=" << tail_wid
				   << " off=" << off << " use_width=" << use_width
				   << endl;
			}

			off += loff;
			use_width = lwid * tail_wid;
		  }

		    // The netvector_t only has atom elements, so
		    // there is no next struct type.
		  struct_type = 0;

	    } else if (const netparray_t*array = dynamic_cast<const netparray_t*>(member_type)) {

		    // If the member is a parray, then the elements
		    // are themselves packed object, including
		    // possibly a struct. Handle this by taking the
		    // part select of the current part of the
		    // variable, then stepping to the element type to
		    // possibly iterate through more of the member_path.
		  ivl_assert(*li, array->packed());

		    // We only need to process this if there are any
		    // index expressions. If not, then the packed
		    // array can be handled atomically.
		  if (member_comp.index.empty()) {
			struct_type = 0;
			continue;
		  }

		    // These are the dimensions defined by the type
		  const netranges_t&mem_packed_dims = array->static_dimensions();

		  if (member_comp.index.size() > mem_packed_dims.size()) {
			cerr << li->get_fileline() << ": error: "
			     << "Too many index expressions for member "
			     << member_name << "." << endl;
			des->errors += 1;
			return false;
		  }

		    // Evaluate all but the last index expression, into prefix_indices.
		  list<long>prefix_indices;
		  bool rc = evaluate_index_prefix(des, scope, prefix_indices, member_comp.index);
		  ivl_assert(*li, rc);

		    // Evaluate the last index expression into a constant long.
		  NetExpr*texpr = elab_and_eval(des, scope, member_comp.index.back().msb, -1, true);
		  long tmp;
		  if (texpr == 0 || !eval_as_long(tmp, texpr)) {
			cerr << li->get_fileline() << ": error: "
			     << "Array index expressions for member " << member_name
			     << " must be constant here." << endl;
			des->errors += 1;
			return false;
		  }

		  delete texpr;

		    // Now use the prefix_to_slice function to calculate the
		    // offset and width of the addressed slice of the member.
		  long loff;
		  unsigned long lwid;
		  bool in_range = prefix_to_slice(mem_packed_dims, prefix_indices, tmp, loff, lwid);

		  ivl_type_t element_type = array->element_type();
		  long element_width = element_type->packed_width();
		  if (!in_range) {
			if (warn_ob_select) {
			      cerr << li->get_fileline() << ": warning: "
				   << "Select of member " << member_name
				   << " is out of range, returning 'bx." << endl;
			}
			use_width = lwid * element_width;
			out_of_range = true;
			return true;
		  }
		  if (debug_elaborate) {
			cerr << li->get_fileline() << ": PEIdent::elaborate_lval_net_packed_member_: "
			     << "parray subselection loff=" << loff
			     << ", lwid=" << lwid
			     << ", element_width=" << element_width
			     << endl;
		  }

		    // The width and offset calculated from the
		    // indices is actually in elements, and not
		    // bits.
		  off += loff * element_width;
		  use_width = lwid * element_width;

		    // To move on to the next component in the member
		    // path, get the element type. For example, for
		    // the path a.b[1].c, we are processing b[1] here,
		    // and the element type should be a netstruct_t
		    // that will wind up containing the member c.
		  struct_type = dynamic_cast<const netstruct_t*> (element_type);

	    } else {
		    // Unknown type?
		  cerr << li->get_fileline() << ": internal error: "
		       << "Unexpected member type? " << *member_type
		       << endl;
		  des->errors += 1;
		  struct_type = 0;
	    }

	      // Complete this component of the path, mark it
	      // completed, and set up for the next component.
	    completed_path .push_back(member_comp);
	    member_path.pop_front();

      } while (!member_path.empty() && struct_type != 0);

      return true;
}

/*
 * Reading an array word with an invalid or undefined index returns the
 * default value of the word type: 0 if it is 2-state, otherwise X.
 */
static NetEConst* make_default_word(const NetNet*net, unsigned long wid)
{
      if (net->data_type() == IVL_VT_BOOL)
	    return make_const_0(wid);

      return make_const_x(wid);
}

static const char* default_word_name(const NetNet*net)
{
      return net->data_type() == IVL_VT_BOOL ? "'b0" : "'bx";
}

/*
 * Test if the tail name (method_name argument) is a member name and
 * the net is a struct. If that turns out to be the case, and the
 * struct is packed, then return a NetExpr that selects the member out
 * of the variable.
 */
static NetExpr* check_for_struct_members(const LineInfo*li,
					 Design*des, NetScope*scope,
					 NetNet*net,
					 const list<index_component_t>&base_index,
					 const pform_name_t&member_path)
{
      const netstruct_t*struct_type = net->struct_type();
      ivl_assert(*li, struct_type);

      if (! struct_type->packed()) {
	    cerr << li->get_fileline() << ": sorry: "
		 << "Unpacked structures not supported here."
		 << endl;
	    des->errors += 1;
	    return nullptr;
      }
      const unsigned unpacked_dimensions = net->unpacked_dimensions();

      if (base_index.size() < unpacked_dimensions) {
            cerr << li->get_fileline() << ": error: Array "
                 << net->name() << " needs "
                 << unpacked_dimensions << " indices, but got only "
                 << base_index.size() << "." << endl;
            des->errors += 1;
            return nullptr;
      }

	// Remove the unpacked indices from the list that will later
	// be treated as packed indices.
      list<index_component_t> packed_base_index(base_index);
      for (unsigned idx = 0; idx < unpacked_dimensions; idx += 1)
            packed_base_index.pop_front();

      unsigned long off;
      unsigned long use_width;
      ivl_type_t member_type;
      bool out_of_range;
      if (!calculate_struct_member_part(li, des, scope, struct_type,
					net->name(), member_path, off,
					use_width, member_type, out_of_range))
	    return nullptr;

      if (out_of_range) {
	    NetEConst*xxx = make_const_x(use_width);
	    xxx->set_line(*li);
	    return xxx;
      }

      // Convert the leading unpacked-array indices into one canonical
      // array-element index.
      NetExpr*canon_index = 0;

      if (unpacked_dimensions > 0) {
            list<NetExpr*>unpacked_indices;
            list<long>unpacked_indices_const;
            indices_flags idx_flags;

            indices_to_expressions(des, scope, li,
                                   base_index, unpacked_dimensions,
                                   false,
                                   idx_flags,
                                   unpacked_indices,
                                   unpacked_indices_const);

            if (idx_flags.invalid)
                  return nullptr;

            if (idx_flags.undefined) {
                  cerr << li->get_fileline() << ": warning: "
                       << "returning " << default_word_name(net)
                       << " for undefined array access "
                       << net->name()
                       << as_indices(unpacked_indices) << "." << endl;

                  NetEConst*xxx = make_default_word(net, use_width);
                  xxx->set_line(*li);
                  return xxx;
            }

            if (idx_flags.variable) {
                  canon_index =
                        normalize_variable_unpacked(net, unpacked_indices);
            } else {
                  canon_index =
                        normalize_variable_unpacked(net,
                                                    unpacked_indices_const);
            }

            if (canon_index == 0) {
                  cerr << li->get_fileline() << ": warning: "
                       << "returning " << default_word_name(net)
                       << " for out of bounds array access "
                       << net->name()
                       << as_indices(unpacked_indices_const) << "." << endl;

                  NetEConst*xxx = make_default_word(net, use_width);
                  xxx->set_line(*li);
                  return xxx;
            }

            canon_index->set_line(*li);
      }
	// The dimensions in the expression must match the packed
	// dimensions that are declared for the variable. For example,
	// if foo is a packed array of struct, then this expression
	// must be "b[n][m]" with the right number of dimensions to
	// match the declaration of "b".
	// Note that one of the packed dimensions is the packed struct
	// itself.
      ivl_assert(*li, packed_base_index.size()+1
                 == net->packed_dimensions());

      NetExpr*packed_base = 0;
      if (net->packed_dimensions() > 1) {
	    list<index_component_t>tmp_index = packed_base_index;
	    index_component_t member_select;
	    member_select.sel = index_component_t::SEL_BIT;
	    member_select.msb = new PENumber(new verinum(off));
	    tmp_index.push_back(member_select);
	    packed_base = collapse_array_exprs(des, scope, li, net, tmp_index);
	    ivl_assert(*li, packed_base);
	    if (debug_elaborate) {
		  cerr << li->get_fileline() << ": debug: check_for_struct_members: "
		       << "Got collapsed array expr: " << *packed_base << endl;
	    }
      }

      long tmp;
      if (packed_base && eval_as_long(tmp, packed_base)) {
	    off += tmp;
	    delete packed_base;
	    packed_base = 0;
      }

      NetESignal*sig;
      if (canon_index)
	    sig = new NetESignal(net, canon_index);
      else
	    sig = new NetESignal(net);

      NetExpr   *base = packed_base? packed_base : make_const_val(off);
      NetESelect*sel = new NetESelect(sig, base, use_width, member_type);

      if (debug_elaborate) {
	    cerr << li->get_fileline() << ": check_for_struct_member: "
		 << "Finally, member_path=" << member_path
		 << ", off=" << off << ", use_width=" << use_width
		 << ", base=" << *base
		 << endl;
      }

      return sel;
}

/*
 * A virtual interface handle that is reached through a chain of class
 * properties, such as cfg.vif or e.drv.cfg.vif. Each property but the
 * last selects the object of the next one. Return nil if the path is
 * not such a chain.
 */
NetExpr* PEIdent::elaborate_vif_handle_path_(Design*des, NetScope*scope,
					     const symbol_search_results&sr,
					     unsigned expr_wid,
					     unsigned flags) const
{
      ivl_type_t type = sr.type;
      NetNet*net = sr.net;
      NetExpr::Ptr obj;
      int pidx = -1;
      for (const name_component_t&comp : sr.path_tail) {
	    const netclass_t*class_type = dynamic_cast<const netclass_t*>(type);
	    if (!class_type || !comp.index.empty())
		  return nullptr;
	    int next_pidx = class_type->property_idx_from_name(comp.name);
	    if (next_pidx < 0)
		  return nullptr;
	    if (pidx >= 0) {
		  NetExpr*tmp = obj ? new NetEProperty(obj.release(), pidx)
				    : new NetEProperty(net, pidx);
		  tmp->set_line(*this);
		  obj.reset(tmp);
	    }
	    pidx = next_pidx;
	    type = class_type->get_prop_type(pidx);
	    property_qualifier_t qual = class_type->get_prop_qual(pidx);
	    if (qual.test_local() &&
		!class_type->get_prop_owner(pidx)->test_scope_is_method(scope)) {
		  cerr << get_fileline() << ": error: "
		       << "Local property " << class_type->get_prop_name(pidx)
		       << " is not accessible in this context."
		       << " (scope=" << scope_path(scope) << ")" << endl;
		  des->errors += 1;
	    }
	    if (qual.test_static()) {
		  net = class_type->find_static_property(comp.name);
		  ivl_assert(*this, net);
		  obj.reset();
		  pidx = -1;
	    }
      }

      if (!dynamic_cast<const netvirtual_interface_t*>(type))
	    return nullptr;

      if (pidx < 0)
	    return elaborate_expr_net(des, scope, net, net->scope(),
				      expr_wid, flags);

      NetExpr*tmp = obj ? new NetEProperty(obj.release(), pidx)
			: new NetEProperty(net, pidx);
      tmp->set_line(*this);
      return tmp;
}

/*
 * Test if the type is a packed struct, or an array of packed structs.
 */
static bool is_packed_struct_or_array(ivl_type_t type)
{
      if (const netuarray_t*array = dynamic_cast<const netuarray_t*>(type))
	    type = array->element_type();
      return packed_struct_element(type) != nullptr;
}

NetExpr* PEIdent::elaborate_expr_class_field_(Design*des, NetScope*scope,
					      const symbol_search_results &sr,
					      unsigned expr_wid,
					      unsigned flags) const
{
      const netclass_t *class_type = dynamic_cast<const netclass_t*>(sr.type);
      const name_component_t comp = sr.path_tail.front();

      if (debug_elaborate) {
	    cerr << get_fileline() << ": PEIdent::elaborate_expr: "
		 << "Ident " << sr.path_head
		 << " look for property " << comp << endl;
      }

	// The members after the property can only be members of a packed
	// struct.
      bool struct_member = false;
      if (sr.path_tail.size() > 1) {
	    int idx = class_type->property_idx_from_name(comp.name);
	    struct_member = idx >= 0
		  && is_packed_struct_or_array(class_type->get_prop_type(idx));
      }

      if (sr.path_tail.size() > 1 && !struct_member) {
	    if (NetExpr*tmp = elaborate_vif_handle_path_(des, scope, sr,
							 expr_wid, flags))
		  return tmp;
	    cerr << get_fileline() << ": sorry: "
		 << "Nested member path not yet supported for class properties."
		 << endl;
	    des->errors += 1;
	    return nullptr;
      }

      ivl_type_t par_type;
      const NetExpr *par_val = class_type->get_parameter(des, comp.name, par_type);
      if (par_val)
	    return elaborate_expr_param_(des, scope, par_val,
				         class_type->class_scope(), par_type,
				         expr_wid, flags);

      int pidx = class_type->property_idx_from_name(comp.name);
      if (pidx < 0) {
	    cerr << get_fileline() << ": error: "
		 << "Class " << class_type->get_name()
		 << " has no property " << comp.name << "." << endl;
	    des->errors += 1;
	    return 0;
      }

      if (debug_elaborate) {
	    cerr << get_fileline() << ": check_for_class_property: "
		 << "Property " << comp.name
		 << " of net " << sr.net->name()
		 << ", context scope=" << scope_path(scope)
		 << endl;
      }

	// An event is elaborated by the event trigger or the event
	// control that names it. It has no value for an expression.
      if (dynamic_cast<const netevent_t*>(class_type->get_prop_type(pidx))) {
	    cerr << get_fileline() << ": sorry: "
		 << "The event " << comp.name << " of class "
		 << class_type->get_name() << " can only be used in an "
		 << "event trigger or an event control." << endl;
	    des->errors += 1;
	    return nullptr;
      }

      property_qualifier_t qual = class_type->get_prop_qual(pidx);
      if (qual.test_local() &&
	  !class_type->get_prop_owner(pidx)->test_scope_is_method(scope)) {
	    cerr << get_fileline() << ": error: "
		 << "Local property " << class_type->get_prop_name(pidx)
		 << " is not accessible in this context."
		 << " (scope=" << scope_path(scope) << ")" << endl;
	    des->errors += 1;
      }

      NetNet*static_sig = nullptr;
      if (qual.test_static()) {
	    perm_string prop_name = lex_strings.make(class_type->get_prop_name(pidx));
	    static_sig = class_type->find_static_property(prop_name);
	    ivl_assert(*this, static_sig);

	    if (!struct_member)
		  return elaborate_expr_net(des, scope, static_sig,
					    static_sig->scope(),
					    expr_wid, flags);
      }

      NetExpr *canon_index = nullptr;
      ivl_type_t tmp_type = class_type->get_prop_type(pidx);
      if (const netuarray_t *tmp_ua = dynamic_cast<const netuarray_t*>(tmp_type)) {
	    const auto &dims = tmp_ua->static_dimensions();

	    if (debug_elaborate) {
		  cerr << get_fileline() << ": PEIdent::elaborate_expr_class_member_: "
		       << "Property " << class_type->get_prop_name(pidx)
		       << " has " << dims.size() << " dimensions, "
		       << " got " << comp.index.size() << " indices." << endl;
	    }

	    if (!comp.index.empty() || !(WHOLE_VARIABLE & flags)
		|| struct_member) {
		  if (dims.size() != comp.index.size()) {
			cerr << get_fileline() << ": error: "
			     << "Got " << comp.index.size() << " indices, "
			     << "expecting " << dims.size()
			     << " to index the property "
			     << class_type->get_prop_name(pidx) << "." << endl;
			des->errors++;
		  } else {
			canon_index = make_property_index(des, scope, this,
							  comp.index, tmp_ua);
		  }
	    }
      } else if (dynamic_cast<const netdarray_t*>(tmp_type)) {
	      /* Queue or dynamic-array property: optional index, e.g. c.q[i]
	       * or whole-container reference c.q. */
	    const std::list<index_component_t>*idx_list = &comp.index;
	    if (idx_list->empty() && !path_.back().index.empty()) {
		  idx_list = &path_.back().index;
	    }
	    if (idx_list->size() == 0) {
		  canon_index = nullptr;
	    } else if (idx_list->size() != 1) {
		  cerr << get_fileline() << ": error: "
		       << "Got " << idx_list->size() << " indices, "
		       << "expecting 0 or 1 for the queue/dynamic-array property "
		       << class_type->get_prop_name(pidx) << "." << endl;
		  des->errors++;
	    } else {
		  const index_component_t&use_index = idx_list->back();
		  if (dynamic_cast<const netassoc_t*>(tmp_type)) {
			cerr << get_fileline() << ": sorry: "
			     << "Reading a word of an associative array class "
			     << "property that is not static is not supported yet."
			     << endl;
			des->errors++;
			return nullptr;
		  }
		  if (use_index.sel == index_component_t::SEL_PART ||
		      use_index.sel == index_component_t::SEL_QUEUE_BOUND) {
			cerr << get_fileline() << ": sorry: "
			     << "a slice of the queue/dynamic-array property "
			     << class_type->get_prop_name(pidx)
			     << " is not supported." << endl;
			des->errors++;
			return nullptr;
		  }
		  if (use_index.sel != index_component_t::SEL_BIT &&
		      use_index.sel != index_component_t::SEL_BIT_LAST) {
			cerr << get_fileline() << ": error: "
			     << "A part select of a queue/dynamic array "
			     << "property is not supported." << endl;
			des->errors++;
			return nullptr;
		  }
		  const bool is_queue = dynamic_cast<const netqueue_t*>(tmp_type) != nullptr;
		  if (use_index.sel == index_component_t::SEL_BIT_LAST) {
			if (!is_queue) {
			      cerr << get_fileline() << ": error: "
				   << "The $ index is only allowed for queues."
				   << endl;
			      des->errors++;
			      return nullptr;
			}
			canon_index = make_property_last_index(this, sr.net, pidx);
		  } else {
			ivl_assert(*this, use_index.msb != 0);
			dollar_queue_scope queue_scope(sr.net, pidx, is_queue);
			canon_index = elab_and_eval(des, scope, use_index.msb, -1, false);
			if (canon_index && is_whole_unpacked_array_expr(canon_index)) {
			      cerr << get_fileline() << ": error: An array index "
				      "cannot be an unpacked array." << endl;
			      cerr << get_fileline() << ":      : use an element "
				      "of the array as the index." << endl;
			      des->errors++;
			      return nullptr;
			}
		  }
	    }
      } else if (!comp.index.empty() && !struct_member) {
	      // A select of a packed property (IEEE1800-2023 11.5.1), such
	      // as c.vect[i], c.vect[7:4] or c.vect[i +: 8].
	    NetExpr*base;
	    unsigned long wid;
	    if (!calculate_packed_select_(des, scope, tmp_type, comp.index,
					  base, wid))
		  return nullptr;
	    if (!base) {
		  NetEConst*tmp = make_const_x(min_width_);
		  tmp->set_line(*this);
		  return tmp;
	    }

	    NetEProperty *prop = new NetEProperty(sr.net, pidx, nullptr);
	    prop->set_line(*this);

	    NetESelect *sel = new NetESelect(prop, base, wid);
	    sel->set_line(*this);
	    return sel;
      }

      if (debug_elaborate && canon_index) {
	    cerr << get_fileline() << ": PEIdent::elaborate_expr_class_member_: "
		 << "Property " << class_type->get_prop_name(pidx)
		 << " canonical index: " << *canon_index << endl;
      }

      if (struct_member) {
	      // Select a member of a packed struct, such as c.pt.x or
	      // c.pt[i].x. The indices of an unpacked array are done.
	    pform_name_t member_path = sr.path_tail;
	    if (const netuarray_t*array = dynamic_cast<const netuarray_t*>(tmp_type)) {
		  if (!canon_index)
			return nullptr;
		  tmp_type = array->element_type();
		  member_path.front().index.clear();
	    }

	    packed_part_t part;
	    if (!calculate_packed_member_(des, scope, tmp_type, member_path, part)) {
		  delete canon_index;
		  return nullptr;
	    }
	    if (!part.base) {
		  delete canon_index;
		  NetEConst*tmp = make_const_x(part.wid);
		  tmp->set_line(*this);
		  return tmp;
	    }

	      // There is no word of a static property to read if the
	      // index is a constant that is undefined or out of range.
	    const NetEConst*const_index = dynamic_cast<const NetEConst*>(canon_index);
	    if (static_sig && const_index && !const_index->value().is_defined()) {
		  delete canon_index;
		  delete part.base;
		  NetEConst*tmp = make_default_word(static_sig, part.wid);
		  tmp->set_line(*this);
		  return tmp;
	    }

	    NetExpr*prop;
	    if (static_sig && canon_index)
		  prop = new NetESignal(static_sig, canon_index);
	    else if (static_sig)
		  prop = new NetESignal(static_sig);
	    else
		  prop = new NetEProperty(sr.net, pidx, canon_index);
	    prop->set_line(*this);

	    NetESelect*sel = part.whole
		  ? new NetESelect(prop, part.base, part.wid, part.type)
		  : new NetESelect(prop, part.base, part.wid);
	    sel->set_line(*this);
	    return sel;
      }

      NetEProperty *tmp = new NetEProperty(sr.net, pidx, canon_index);
      tmp->set_line(*this);
      return tmp;
}

/*
 * Test if this identifier is a member of an interface that is accessed
 * through a virtual interface (IEEE1800-2017 25.9). If it is, return
 * true and elaborate the handle, which is a variable, a word of an
 * array of variables, or a property of a class object. The member is
 * taken from an instance of the interface and is used for its name and
 * type. The handle selects the instance that is accessed at run time.
 * A named event member is only returned if the caller asks for it. On
 * errors, the handle is nil.
 */
bool PEIdent::elaborate_vif_member(Design*des, NetScope*scope,
				   NetExpr*&handle, NetNet*&member,
				   NetEvent**event) const
{
      handle = nullptr;
      member = nullptr;
      if (event)
	    *event = nullptr;
      if (path_.size() < 2)
	    return false;

      symbol_search_results sr;
      symbol_search(this, des, scope, path_, lexical_pos(), &sr,
		    SYMBOL_SEARCH_QUIET);
      if (!sr.net || sr.path_tail.empty())
	    return false;

      ivl_type_t type = sr.type;
      NetNet*net = sr.net;
      int pidx = -1;
	// The handle can be reached through a chain of class properties,
	// such as cfg.vif.data. Each property but the last is the object
	// of the next one. The last is the handle, the property pidx of
	// obj, or of net if obj is nil. A static property starts the
	// chain again at its own variable.
      NetExpr::Ptr obj;
	// The indices that select a word of an array variable of handles.
      const list<index_component_t>*word_index = &sr.path_head.back().index;
	// The canonical index of an element of an array property.
      NetExpr::Ptr prop_index;
      auto cur = sr.path_tail.begin();
      while (const netclass_t*class_type = dynamic_cast<const netclass_t*>(type)) {
	    if (std::next(cur) == sr.path_tail.end())
		  return false;
	    const name_component_t&prop_comp = *cur;
	    perm_string prop_name = prop_comp.name;
	    int next_pidx = class_type->property_idx_from_name(prop_name);
	    if (next_pidx < 0)
		  return false;
	    ivl_type_t prop_type = class_type->get_prop_type(next_pidx);
	    const netuarray_t*array_type = dynamic_cast<const netuarray_t*>(prop_type);
	    if (array_type && dynamic_cast<const netvirtual_interface_t*>
				(array_type->element_type())) {
		  if (prop_comp.index.size() != array_type->static_dimensions().size()) {
			cerr << get_fileline() << ": error: Array " << prop_name
			     << " needs " << array_type->static_dimensions().size()
			     << " indices to select a virtual interface." << endl;
			des->errors += 1;
			return true;
		  }
		  prop_type = array_type->element_type();
	    } else {
		  array_type = nullptr;
	    }
	    if (!array_type && dynamic_cast<const netvirtual_interface_t*>(prop_type)
		&& !prop_comp.index.empty()) {
		  cerr << get_fileline() << ": error: Property " << prop_name
		       << " is not an array, so it cannot be indexed." << endl;
		  des->errors += 1;
		  return true;
	    }
	      // Only a whole class property selects the next object.
	    if (dynamic_cast<const netclass_t*>(prop_type)
		&& !prop_comp.index.empty())
		  return false;
	    if (pidx >= 0) {
		  NetExpr*tmp = obj ? new NetEProperty(obj.release(), pidx)
				    : new NetEProperty(net, pidx);
		  tmp->set_line(*this);
		  obj.reset(tmp);
	    }
	    pidx = next_pidx;
	    type = prop_type;
	    if (class_type->get_prop_qual(pidx).test_static()) {
		    // A static property is a variable. Its word is
		    // selected as for any other array variable.
		  net = class_type->find_static_property(prop_name);
		  word_index = &prop_comp.index;
		  obj.reset();
		  pidx = -1;
	    } else if (array_type) {
		  prop_index.reset(make_canonical_index(des, scope, this,
							prop_comp.index,
							array_type, false));
		  if (!prop_index)
			return true;
	    }
	    ++cur;
      }

      const netvirtual_interface_t*vif = dynamic_cast<const netvirtual_interface_t*>(type);
      if (!vif)
	    return false;

      if (std::next(cur) != sr.path_tail.end()) {
	    cerr << get_fileline() << ": sorry: Only a variable, net or named"
		 << " event of the interface itself can be accessed through a"
		 << " virtual interface (" << path_ << ")." << endl;
	    des->errors += 1;
	    return true;
      }

      const name_component_t&comp = *cur;
      if (!vif->instance()) {
	    cerr << get_fileline() << ": sorry: Interface " << vif->name()
		 << " has no instance with the default parameter values, so"
		 << " its members cannot be accessed through a virtual"
		 << " interface." << endl;
	    des->errors += 1;
	    return true;
      }

      NetNet*sig = vif->instance()->find_signal(comp.name);
      NetEvent*ev = sig ? nullptr : vif->instance()->find_event(comp.name);
      if (ev && (!event || !comp.index.empty())) {
	    cerr << get_fileline() << ": sorry: A named event of an interface"
		 << " can only be waited for through a virtual interface ("
		 << path_ << ")." << endl;
	    des->errors += 1;
	    return true;
      }
      if (!sig && !ev && vif->instance()->parameters.count(comp.name)) {
	    cerr << get_fileline() << ": sorry: Reading a parameter through a"
		 << " virtual interface is not supported (" << path_ << ")."
		 << endl;
	    des->errors += 1;
	    return true;
      }
      if (!sig && !ev) {
	    cerr << get_fileline() << ": error: Interface " << vif->name()
		 << " has no variable, net or named event " << comp.name
		 << "." << endl;
	    des->errors += 1;
	    return true;
      }

      if (sig && (sig->unpacked_dimensions()
		  || !(type_is_vectorable(sig->data_type())
		       || sig->data_type() == IVL_VT_REAL
		       || sig->data_type() == IVL_VT_STRING))) {
	    cerr << get_fileline() << ": sorry: Only vector, real and string"
		 << " members of an interface can be accessed through a"
		 << " virtual interface (" << path_ << ")." << endl;
	    des->errors += 1;
	    return true;
      }

      if (sig && !comp.index.empty() && !type_is_vectorable(sig->data_type())) {
	    cerr << get_fileline() << ": sorry: A select of a real or string"
		 << " member is not supported through a virtual interface ("
		 << path_ << ")." << endl;
	    des->errors += 1;
	    return true;
      }

	// The handle can be a word of an array of handles.
      NetExpr*word = nullptr;
      if (pidx < 0 && net->unpacked_dimensions() > 0) {
	    const list<index_component_t>&index = *word_index;
	    if (index.size() != net->unpacked_dimensions()) {
		  cerr << get_fileline() << ": error: Array " << net->name()
		       << " needs " << net->unpacked_dimensions()
		       << " indices to select a virtual interface." << endl;
		  des->errors += 1;
		  return true;
	    }
	    list<NetExpr*> indices;
	    list<long> indices_const;
	    indices_flags flags;
	    indices_to_expressions(des, scope, this, index,
				   net->unpacked_dimensions(), false, flags,
				   indices, indices_const);
	    if (flags.invalid)
		  return true;
	    if (flags.variable)
		  word = normalize_variable_unpacked(net, indices);
	    else if (!flags.undefined)
		  word = normalize_variable_unpacked(net, indices_const);
	    if (!word) {
		    // An undefined or out of bounds word is a null handle.
		  cerr << get_fileline() << ": warning: Undefined or out of"
		       << " bounds index of " << net->name()
		       << ", the virtual interface is null." << endl;
		  handle = new NetENull;
	    }
      }

      if (handle)
	    ;
      else if (pidx >= 0 && obj)
	    handle = new NetEProperty(obj.release(), pidx, prop_index.release());
      else if (pidx >= 0)
	    handle = new NetEProperty(net, pidx, prop_index.release());
      else if (word)
	    handle = new NetESignal(net, word);
      else
	    handle = new NetESignal(net);
      handle->set_line(*this);
      member = sig;
      if (event)
	    *event = ev;
      return true;
}

/*
 * While this is set, the reads of members through virtual interfaces
 * are listed in it, so that a wait can wait for changes of the
 * members.
 */
std::vector<NetESFunc*>*PEIdent::vif_loads = nullptr;

/*
 * Read a member of an interface through a virtual interface. The
 * instance is selected at run time, so the code generator gets this as
 * a call of an internal function with the handle and the member name.
 * A select of the member is elaborated as a select of the member of an
 * instance, with the read in place of the member.
 */
NetExpr* PEIdent::elaborate_expr_vif_member_(Design*des, NetScope*scope,
					     unsigned expr_wid, unsigned flags,
					     bool&vif_flag) const
{
      NetExpr*handle;
      NetNet*member;
      vif_flag = elaborate_vif_member(des, scope, handle, member);
      if (!handle)
	    return nullptr;

      NetESFunc*fun = new NetESFunc("$ivl_vif$load", member->net_type(), 2);
      fun->set_line(*this);
      fun->parm(0, handle);
      fun->parm(1, new NetEConst(verinum(member->name().str())));
      if (vif_loads)
	    vif_loads->push_back(fun);

      if (path_.back().index.empty())
	    return fun;

      NetExpr*tmp = elaborate_expr_net(des, scope, member, member->scope(),
				       expr_wid, flags);
      if (dynamic_cast<NetEConst*>(tmp)) {
	      // A constant select that is out of range.
	    if (vif_loads)
		  vif_loads->pop_back();
	    delete fun;
	    return tmp;
      }

      NetESelect*sel = dynamic_cast<NetESelect*>(tmp);
      if (!sel || !dynamic_cast<const NetESignal*>(sel->sub_expr())) {
	    if (tmp) {
		  cerr << get_fileline() << ": sorry: This select of a member"
		       << " is not supported through a virtual interface ("
		       << path_ << ")." << endl;
		  des->errors += 1;
	    }
	    if (vif_loads)
		  vif_loads->pop_back();
	    delete tmp;
	    delete fun;
	    return nullptr;
      }

      NetExpr*base = sel->select() ? sel->select()->dup_expr() : nullptr;
      NetESelect*res = new NetESelect(fun, base, sel->expr_width(),
				      sel->select_type());
      res->cast_signed(sel->has_sign());
      res->set_line(*this);
      delete tmp;
      return res;
}

NetExpr* PECallFunction::elaborate_expr(Design*des, NetScope*scope,
					unsigned expr_wid, unsigned flags) const
{
      if (debug_elaborate) {
	    cerr << get_fileline() << ": PECallFunction::elaborate_expr: "
		 << "path_: " << path_ << endl;
	    cerr << get_fileline() << ": PECallFunction::elaborate_expr: "
		 << "expr_wid: " << expr_wid << endl;
      }

      if (peek_tail_name(path_)[0] == '$')
	    return elaborate_sfunc_(des, scope, expr_wid, flags);

      NetExpr *result = elaborate_expr_(des, scope, flags);
      if (!result || !type_is_vectorable(expr_type_))
	    return result;

      return pad_to_width(result, expr_wid, signed_flag_, *this);
}

NetExpr* PECallFunction::elaborate_expr_(Design*des, NetScope*scope,
					 unsigned flags) const
{
      flags &= ~SYS_TASK_ARG; // don't propagate the SYS_TASK_ARG flag

      if (chain_prefix_) return elaborate_expr_chain_(des, scope, flags);

      // Search for the symbol. This should turn up a scope.
      symbol_search_results search_results;
      bool search_flag = symbol_search(this, des, scope, path_, lexical_pos(),
				       &search_results,
				       SYMBOL_SEARCH_ALLOW_FORWARD_REFERENCE);

      if (debug_elaborate) {
	    cerr << get_fileline() << ": PECallFunction::elaborate_expr: "
		 << "search_flag: " << (search_flag? "true" : "false") << endl;
	    if (search_results.scope)
		  cerr << get_fileline() << ": PECallFunction::elaborate_expr: "
		       << "search_results.scope: " << scope_path(search_results.scope) << endl;
	    if (search_results.net)
		  cerr << get_fileline() << ": PECallFunction::elaborate_expr: "
		       << "search_results.net: " << search_results.net->name() << endl;
	    if (search_results.par_val)
		  cerr << get_fileline() << ": PECallFunction::elaborate_expr: "
		       << "search_results.par_val: " << *search_results.par_val << endl;
	    cerr << get_fileline() << ": PECallFunction::elaborate_expr: "
		 << "search_results.path_head: " << search_results.path_head << endl;
	    cerr << get_fileline() << ": PECallFunction::elaborate_expr: "
		 << "search_results.path_tail: " << search_results.path_tail << endl;
      }

      // If the symbol is not found at all...
      if (!search_flag) {
	    cerr << get_fileline() << ": error: No function named `" << path_
		 << "' found in this context (" << scope_path(scope) << ")."
		 << endl;
	    des->errors += 1;
	    return 0;
      }

      if (!search_results.require_non_type(this, des, "in a function call"))
	    return 0;

      if (is_vif_member_path(search_results)) {
	    cerr << get_fileline() << ": sorry: Calling a function through a"
		 << " virtual interface is not supported (" << path_ << ")."
		 << endl;
	    des->errors += 1;
	    return 0;
      }

      if (path_.class_scope && search_results.is_scope()
	  && search_results.scope->type() == NetScope::FUNC
	  && search_results.scope->get_class_scope()) {
	    const NetScope*method = search_results.scope;
	    NetExpr*this_expr = class_scope_method_this(*this, des, method,
							path_);
	    if (!this_expr)
		  return 0;
	    return elaborate_class_method_net_this_(
		  des, scope, this_expr,
		  method->get_class_scope()->class_def(),
		  method->basename(), nullptr, true);
      }

      // If the symbol is found, but is not a scope...
      if (! search_results.is_scope() && !test_function_return_value(search_results)) {

	    // Maybe this is a method of an object? Give it a try.
	    if (!search_results.path_tail.empty()) {
		  const NetNet*net = search_results.net;
		  if (net && net->darray_type() &&
		      dynamic_cast<const netclass_t*>(net->darray_type()->element_type()) &&
		      !search_results.path_head.back().index.empty()) {
			cerr << get_fileline() << ": sorry: Member access through a "
			     << "dynamic array or queue element of class handles is "
			     << "not supported yet. Assign the element to a class "
			     << "variable first." << endl;
			des->errors += 1;
			return 0;
		  }
		  NetExpr*tmp = elaborate_expr_method_(des, scope, search_results);
		  if (tmp) {
			if (debug_elaborate) {
			      cerr << get_fileline() << ": PECallFunction::elaborate_expr: "
				   << "Elaborated method: " << *tmp << endl;
			}
			return tmp;
		  } else {
			cerr << get_fileline() << ": error: "
			     << "Object " << scope_path(search_results.scope)
			     << "." << search_results.path_head.back()
			     << " has no method \"" << search_results.path_tail
			     << "(...)\"." << endl;
			des->errors += 1;
			return 0;
		  }
	    }

	    cerr << get_fileline() << ": error: Object " << search_results.path_head.back()
		 << " in " << scope_path(search_results.scope)
		 << " is not a function." << endl;
	    des->errors += 1;
	    return 0;
      }

      // If the symbol is found, but is not a _function_ scope...
      if (search_results.scope->type() != NetScope::FUNC) {
	      // Not a user defined function. Maybe it is an access
	      // function for a nature? If so then elaborate it that
	      // way.
	    ivl_nature_t access_nature = find_access_function(path_);
	    if (access_nature)
		  return elaborate_access_func_(des, scope, access_nature);

	      // Nothing was found so report this as an error.
	    cerr << get_fileline() << ": error: No function named `" << path_
	         << "' found in this context (" << scope_path(scope) << ")."
                 << endl;
	    des->errors += 1;
	    return 0;
      }
      NetFuncDef*def = search_results.scope->func_def();

      ivl_assert(*this, def);
      ivl_assert(*this, def->scope() == search_results.scope);
      NetScope*dscope = search_results.scope;

      // In SystemVerilog, a method calling another method in the current
      // class needs to be elaborated as a method with an implicit "this"
      // added. This is a special case. If we detect this case, then
      // synthesize a new symbol_search_results thast properly reflects the
      // implicit "this", and treat this item as a class method.
      if (gn_system_verilog() && (path_.size() == 1)) {
           const NetScope *c_scope = scope->get_class_scope();
           if (is_own_class_method(scope, dscope)) {
		 if (debug_elaborate) {
		       cerr << get_fileline() << ": PECallFunction::elaborate_expr: "
			    << "Found a class method calling another method." << endl;
		       cerr << get_fileline() << ": PECallFunction::elaborate_expr: "
			    << "scope: " << scope_path(scope) << endl;
		       cerr << get_fileline() << ": PECallFunction::elaborate_expr: "
			    << "c_scope: " << scope_path(c_scope) << endl;
		 }
		 symbol_search_results use_search_results;
		 use_search_results.scope = scope;
		 use_search_results.path_tail.push_back(search_results.path_head.back());
		 use_search_results.path_head.push_back(name_component_t(perm_string::literal(THIS_TOKEN)));
		 NetScope *method_scope = find_method_containing_scope(*this, scope);
		   // A static method has no object to call a method of.
		   // A static property initializer is not inside a method at all.
		 if (!method_scope || method_scope->is_static_method()) {
		       NetExpr*this_expr = class_scope_method_this(*this, des,
								   dscope, path_);
		       if (!this_expr)
			     return 0;
		       return elaborate_class_method_net_this_(
			     des, scope, this_expr, c_scope->class_def(),
			     dscope->basename(), nullptr, true);
		 }
		 use_search_results.net = method_scope->find_signal(
		       perm_string::literal(THIS_TOKEN));
		 ivl_assert(*this, use_search_results.net);
		 use_search_results.type = use_search_results.net->net_type();

		 return elaborate_expr_method_(des, scope, use_search_results);
           }
      }

      bool need_const = NEED_CONST & flags;

        // It is possible to get here before the called function has been
        // fully elaborated. If this is the case, elaborate it now. This
        // ensures we know whether or not it is a constant function.
      if (dscope->elab_stage() < 3) {
            dscope->need_const_func(need_const || scope->need_const_func());
            const PFunction*pfunc = dscope->func_pform();
            ivl_assert(*this, pfunc);
            pfunc->elaborate(des, dscope);
      }

	// From IEEE 1800-2023 section 13.4.3:
	// A constant function call is a function call of a constant function
	// wherein the constant function's declaration is local to the calling
	// design element or is in a package or $unit.
      bool is_const_func_call = false;
      if (dscope->is_const_func()) {
	    NetScope*caller_scope = scope;
	    while (caller_scope && caller_scope->type() != NetScope::MODULE
				&& caller_scope->type() != NetScope::PACKAGE) {
		  caller_scope = caller_scope->parent();
	    }
	    NetScope*callee_scope = dscope->parent();
	    while (callee_scope && callee_scope->type() != NetScope::MODULE
				&& callee_scope->type() != NetScope::PACKAGE) {
		  callee_scope = callee_scope->parent();
	    }
	    ivl_assert(*this, caller_scope);
	    ivl_assert(*this, callee_scope);
	    is_const_func_call = (callee_scope == caller_scope) ||
				 (callee_scope->type() == NetScope::PACKAGE);
      }
      if (!is_const_func_call) {
            if (scope->need_const_func()) {
	          cerr << get_fileline() << ": error: A function invoked by "
                          "a constant function must be a constant function "
                          "local to the current module or provided by a "
                          "package." << endl;
                  des->errors += 1;
            }
            scope->is_const_func(false);
      }

      return elaborate_base_(des, scope, dscope, flags);
}

NetExpr* PECallFunction::elaborate_expr(Design*des, NetScope*scope,
					ivl_type_t type, unsigned flags) const
{
      const netdarray_t*darray = dynamic_cast<const netdarray_t*>(type);
      unsigned int width = 1;
        // Icarus allows a dynamic array to be initialised with a single
        // elementary value, in that case the expression needs to be evaluated
        // with the rigth width.
      if (darray)
	    width = darray->element_type()->packed_width();
      return elaborate_expr(des, scope, width, flags);
}

NetExpr* PECallFunction::elaborate_base_(Design*des, NetScope*scope, NetScope*dscope,
					 unsigned flags) const
{

      if (! check_call_matches_definition_(des, dscope))
	    return 0;

      const NetFuncDef*def = dscope->func_def();

      bool need_const = NEED_CONST & flags;

	// If this is a constant expression, it is possible that we
	// are being elaborated before the function definition. If
	// that's the case, try to elaborate the function as a const
	// function.
      if (need_const && ! def->proc()) {
	    if (debug_elaborate) {
		  cerr << get_fileline() << ": PECallFunction::elaborate_base_: "
		       << "Try to elaborate " << scope_path(dscope)
		       << " as constant function." << endl;
	    }
	    dscope->set_elab_stage(2);
	    dscope->need_const_func(true);
	    const PFunction*pfunc = dscope->func_pform();
	    ivl_assert(*this, pfunc);
	    pfunc->elaborate(des, dscope);
      }

      unsigned parms_count = def->port_count();
      vector<NetExpr*> parms (parms_count);

      if (debug_elaborate) {
	    cerr << get_fileline() << ": PECallFunction::elaborate_base_: "
		 << "Expecting " << parms_count
		 << " argument for function " << scope_path(dscope) << "." << endl;
      }

	/* Elaborate the input expressions for the function. This is
	   done in the scope of the function call, and not the scope
	   of the function being called. The scope of the called
	   function is elaborated when the definition is elaborated. */
      unsigned parm_errors = elaborate_arguments_(des, scope,
						  def, need_const,
						  parms, 0);

      if (need_const && !dscope->is_const_func()) {

              // If this is the first time the function has been called in
              // a constant context, force the function to be re-elaborated.
              // This will generate the necessary error messages to allow
              // the user to diagnose the fault.
            if (!dscope->need_const_func()) {
                  dscope->set_elab_stage(2);
                  dscope->need_const_func(true);
                  const PFunction*pfunc = dscope->func_pform();
                  ivl_assert(*this, pfunc);
                  pfunc->elaborate(des, dscope);
            }

            cerr << get_fileline() << ": error: `" << dscope->basename()
                 << "' is not a constant function." << endl;
            des->errors += 1;
            return 0;
      }

      if (parm_errors)
            return 0;

      if (def->is_void()) {
	    cerr << get_fileline() << ": error: void function `"
		 << dscope->basename() << "` can not be called in an expression."
		 << endl;
	    des->errors++;
	    return nullptr;
      }

	/* Look for the return value signal for the called
	   function. This return value is a magic signal in the scope
	   of the function, that has the name of the function. The
	   function code assigns to this signal to return a value.

	   dscope, in this case, is the scope of the function, so the
	   return value is the name within that scope. */

      if (NetNet*res = dscope->find_signal(dscope->basename())) {
	      // A function that returns an unpacked array can be evaluated in a
	      // constant context (its result is folded into a constant), but the
	      // run-time code generator has no representation for returning a
	      // whole unpacked array. Reject a run-time call with a clean
	      // diagnostic rather than emitting something that cannot be drawn.
	    bool res_is_uarray = res->unpacked_dimensions() > 0
		  || dynamic_cast<const netuarray_t*>(res->net_type());
	    if (res_is_uarray && !need_const) {
		  cerr << get_fileline() << ": sorry: a function that returns an "
		          "unpacked array can only be called in a constant context "
		          "(such as a parameter or localparam initializer)." << endl;
		  des->errors += 1;
		  return 0;
	    }
	    NetESignal*eres = new NetESignal(res);
	    NetEUFunc*func = new NetEUFunc(scope, dscope, eres, parms, need_const);
	    func->set_line(*this);
	    return func;
      }

      cerr << get_fileline() << ": internal error: Unable to locate "
              "function return value for " << path_
           << " in " << dscope->basename() << "." << endl;
      des->errors += 1;
      return 0;
}

/*
 * Elaborate the arguments of a function or method. The parms vector
 * is where to place the elaborated expressions, so it an output. The
 * parm_off is where in the parms vector to start writing
 * arguments. This value is normally 0, but is 1 if this is a method
 * so that parms[0] can hold the "this" argument. In this latter case,
 * def->port(0) will be the "this" argument and should be skipped.
 */
unsigned PECallFunction::elaborate_arguments_(Design*des, NetScope*scope,
					      const NetFuncDef*def, bool need_const,
					      vector<NetExpr*>&parms,
					      unsigned parm_off,
					      const vector<named_pexpr_t>*src_parms) const
{
      unsigned parm_errors = 0;
      unsigned missing_parms = 0;

      const vector<named_pexpr_t>&use_parms = src_parms ? *src_parms : parms_;

      const unsigned parm_count = parms.size() - parm_off;
      const unsigned actual_count = use_parms.size();

      if (parm_count == 0 && actual_count == 0)
	    return 0;

      if (actual_count > parm_count) {
	    cerr << get_fileline() << ": error: "
		 << "Too many arguments (" << actual_count
		 << ", expecting " << parm_count << ")"
		 << " in call to function." << endl;
	    des->errors += 1;
      }

      auto args = map_named_args(des, def, use_parms, parm_off);

      for (unsigned idx = 0 ; idx < parm_count ; idx += 1) {
	    unsigned pidx = idx + parm_off;
	    PExpr *tmp = args[idx];

	    if (tmp) {
		    // For a formal with unpacked dimensions the context type is
		    // the array type; net_type() would give the element type
		    // and the actual would then be rejected as needing an
		    // index.
		  const NetNet*formal = def->port(pidx);
		  ivl_type_t ctype = formal->net_type();
		  if (formal->unpacked_dimensions() > 0) {
			if (const netarray_t*at = formal->array_type())
			      ctype = at;
		  }
		  if (formal->port_type() == NetNet::PREF)
			parms[pidx] = elaborate_ref_argument(des, scope,
							     formal, tmp);
		  else if (formal->port_type() == NetNet::POUTPUT ||
			   formal->port_type() == NetNet::PINOUT)
			parms[pidx] = elaborate_output_argument(des, scope,
								formal, tmp);
		  else
			parms[pidx] = elaborate_rval_expr(des, scope, ctype,
							  tmp, need_const);
		  if (parms[pidx] == 0) {
			parm_errors += 1;
			continue;
		  }

		  if (const NetEEvent*evt = dynamic_cast<NetEEvent*> (parms[pidx])) {
			cerr << evt->get_fileline() << ": error: An event '"
			     << evt->event()->name() << "' can not be a user "
			        "function argument." << endl;
			des->errors += 1;
		  }
		  if (debug_elaborate)
			cerr << get_fileline() << ": debug:"
			     << " function " << path_
			     << " arg " << (idx+1)
			     << " argwid=" << parms[pidx]->expr_width()
			     << ": " << *parms[idx] << endl;

	    } else if (def->port_defe(pidx)) {
		  if (! gn_system_verilog()) {
			cerr << get_fileline() << ": internal error: "
			     << "Found (and using) default function argument "
			     << "requires SystemVerilog." << endl;
			des->errors += 1;
		  }
		  parms[pidx] = def->port_defe(pidx)->dup_expr();

	    } else {
		  missing_parms += 1;
		  parms[pidx] = 0;
	    }
      }

      if (missing_parms > 0) {
	    cerr << get_fileline() << ": error: The function " << path_
		 << " has been called with missing/empty parameters." << endl;
	    cerr << get_fileline() << ":      : Verilog doesn't allow "
		 << "passing empty parameters to functions." << endl;
	    parm_errors += 1;
	    des->errors += 1;
      }

      return parm_errors;
}

/*
 * Elaborate a call to a single class method, optionally using an alternate
 * argument vector (for chained calls where inner methods use no user args).
 */
NetExpr* PECallFunction::elaborate_class_method_net_(Design*des, NetScope*scope,
						     NetNet*net, const netclass_t*class_type,
						     perm_string method_name,
						     const vector<named_pexpr_t>*src_parms,
						     bool nonvirtual) const
{
      NetESignal*ethis = new NetESignal(net);
      ethis->set_line(*this);
      return elaborate_class_method_net_this_(des, scope, ethis, class_type,
						method_name, src_parms, nonvirtual);
}

NetExpr* PECallFunction::elaborate_class_method_net_this_(Design*des, NetScope*scope,
							  NetExpr* this_expr,
							  const netclass_t*class_type,
							  perm_string method_name,
							  const vector<named_pexpr_t>*src_parms,
							  bool nonvirtual) const
{
      NetScope*method = class_type->method_from_name(method_name);

      if (method == 0) {
	    cerr << get_fileline() << ": Error: " << method_name
		 << " is not a method of class " << class_type->get_name()
		 << "." << endl;
	    des->errors += 1;
	    return 0;
      }

      if (method->type() != NetScope::FUNC) {
	    cerr << get_fileline() << ": error: Method " << method_name
		 << " of class " << class_type->get_name()
		 << " is not a function." << endl;
	    des->errors += 1;
	    return 0;
      }

      const NetFuncDef*def = method->func_def();
      ivl_assert(*this, def);

      NetNet*res = method->find_signal(method->basename());
      ivl_assert(*this, res);

      vector<NetExpr*> parms(def->port_count());
      ivl_assert(*this, def->port_count() >= 1);

      parms[0] = this_expr;

      elaborate_arguments_(des, scope, def, false, parms, 1, src_parms);

	// A call to a virtual method is bound to the virtual declaration
	// of the method. That is where the run-time dispatch to the
	// override that matches the class of the object happens.
      NetScope*callee = method;
      if (!nonvirtual) {
	    if (NetScope*root = netclass_t::virtual_root(method))
		  callee = root;
      }

      NetESignal*eres = new NetESignal(res);
      NetEUFunc*call = new NetEUFunc(scope, callee, eres, parms, false);
      call->set_nonvirtual(nonvirtual);
      call->set_line(*this);
      return call;
}

NetExpr* PECallFunction::elaborate_expr_chain_(Design*des, NetScope*scope,
					     unsigned flags) const
{
      ivl_assert(*this, chain_prefix_);
      NetExpr* inner = chain_prefix_->elaborate_expr(des, scope, -1, flags);
      if (inner == 0) return 0;

      const netclass_t* cls = dynamic_cast<const netclass_t*>(inner->net_type());
      if (cls == 0) {
	    cerr << get_fileline() << ": error: "
		 << "The prefix of a chained call (a().b()) must be an expression "
		 << "with class type." << endl;
	    des->errors += 1;
	    delete inner;
	    return 0;
      }

      perm_string method_name = peek_tail_name(path_);
      return elaborate_class_method_net_this_(des, scope, inner, cls,
					      method_name, &parms_);
}

/*
 * Handle obj.m1().m2(args): arguments apply only to the last call; intermediate
 * methods must be class methods returning class handles.
 */
NetExpr* PECallFunction::elaborate_expr_method_chained_(Design*des, NetScope*scope,
						      symbol_search_results&search_results) const
{
      static const vector<named_pexpr_t> no_parms;

      if (search_results.par_val && search_results.type) {
	    cerr << get_fileline() << ": sorry: "
		 << "Method name nesting is not supported for parameter methods yet." << endl;
	    des->errors += 1;
	    return 0;
      }

      NetExpr* sub_expr = 0;
      if (search_results.net) {
	    NetESignal*tmp = new NetESignal(search_results.net);
	    tmp->set_line(*this);
	    sub_expr = tmp;
      }

      if (search_results.net && search_results.net->data_type()==IVL_VT_QUEUE &&
          search_results.path_head.back().index.size()==1) {

	    const NetNet*net = search_results.net;
	    const netdarray_t*darray = net->darray_type();
	    const index_component_t&use_index = search_results.path_head.back().index.back();
	    ivl_assert(*this, use_index.msb != 0);
	    ivl_assert(*this, use_index.lsb == 0);

	    NetExpr*mux = elab_and_eval(des, scope, use_index.msb, -1, false);
	    if (!mux) return 0;

	    NetESelect*tmp = new NetESelect(sub_expr, mux, darray->element_width(), darray->element_type());
	    tmp->set_line(*this);
	    sub_expr = tmp;
      }

      if (!sub_expr) {
	    cerr << get_fileline() << ": internal error: "
		 << "Method chain elaborate lost base sub-expression." << endl;
	    des->errors += 1;
	    return 0;
      }

      if (sub_expr->expr_type() != IVL_VT_CLASS) {
	    cerr << get_fileline() << ": sorry: "
		 << "Method name nesting for this expression type is not supported yet "
		 << "(only class handle chains)." << endl;
	    cerr << get_fileline() << ":      : "
		 << "method path: " << search_results.path_tail << endl;
	    des->errors += 1;
	    return 0;
      }

      NetNet* cur_net = search_results.net;
      const netclass_t* cur_class = dynamic_cast<const netclass_t*>(search_results.type);
      if (cur_class == 0) {
	    cur_class = dynamic_cast<const netclass_t*>(cur_net->net_type());
	  }
      if (cur_class == 0) {
	    cerr << get_fileline() << ": internal error: "
		 << "IVL_VT_CLASS net without netclass_t type." << endl;
	    des->errors += 1;
	    return 0;
      }

      size_t chain_len = search_results.path_tail.size() - 1;
      size_t step_idx = 0;
      for (auto it = search_results.path_tail.begin()
		 ; step_idx < chain_len ; ++it, ++step_idx) {
	    perm_string method_name = it->name;

	    NetExpr* step = elaborate_class_method_net_(des, scope, cur_net, cur_class,
	                                               method_name, &no_parms);
	    if (step == 0) return 0;

	    const NetEUFunc*uf = dynamic_cast<NetEUFunc*> (step);
	    if (uf == 0) {
		  cerr << get_fileline() << ": internal error: "
		       << "expected class method call to be NetEUFunc." << endl;
		  des->errors += 1;
		  return 0;
	    }

	    const NetESignal*rs = uf->result_sig();
	    ivl_assert(*this, rs);
	    cur_net = const_cast<NetNet*>(rs->sig());
	    ivl_assert(*this, cur_net);
	    cur_class = dynamic_cast<const netclass_t*>(cur_net->net_type());
	    if (cur_class == 0) {
		  cerr << get_fileline() << ": sorry: "
		       << "Method chaining requires intermediate results to be class handles; "
		       << "after `" << method_name << "` the type is not a class." << endl;
		  des->errors += 1;
		  return 0;
	    }
      }

      symbol_search_results tail_sr;
      tail_sr.scope = search_results.scope;
      tail_sr.path_head = search_results.path_head;
      tail_sr.path_tail.clear();
      tail_sr.path_tail.push_back(search_results.path_tail.back());
      tail_sr.net = cur_net;
      tail_sr.type = cur_class;

      return elaborate_expr_method_(des, scope, tail_sr);
}

static void check_number_of_args(Design*des, perm_string name,
                                 const LineInfo &loc,
                                 unsigned expected, unsigned given)
{
      if (given != expected) {
	    cerr << loc.get_fileline() << ": error: string method '" << name
	         << "()' takes ";
	    switch (expected) {
		case 0: cerr << "no arguments"; break;
		case 1: cerr << "one argument"; break;
		case 2: cerr << "two arguments"; break;
		default: cerr << "unsupported" ; assert(0);
	    }
	    cerr << ", given " << given << "." << endl;
	    des->errors += 1;
      }
}

/* Check if the argument is a string or string compatiable type. */
static bool arg_is_string(const NetExpr*expr)
{
      if (! expr) return false;
	// A string type.
      if (expr->expr_type() == IVL_VT_STRING) return true;
      const NetEConst*tmp = dynamic_cast<const NetEConst*>(expr);
	// A string constant.
      if (tmp && tmp->value().is_string()) return true;
      return false;
}

/* Check if the argument is an int compatiable type. */
static bool arg_is_int(const NetExpr*expr)
{
      if (! expr) return false;
      if ((expr->expr_type() == IVL_VT_BOOL) ||
          (expr->expr_type() == IVL_VT_LOGIC)) return true;
      return false;
}

/*
 * The methods of an associative array (IEEE1800-2017 7.9). They all
 * return int. exists() takes a key; first(), last(), next() and prev()
 * take the key variable, which they read and write. The array locator
 * and reduction methods (7.12.1, 7.12.3) also apply to associative
 * arrays but are not supported yet. The ordering methods do not apply
 * to associative arrays (7.12.2).
 */
NetExpr* PECallFunction::elaborate_assoc_method_(Design*des, NetScope*scope,
						 const netassoc_t*assoc,
						 NetExpr*sub_expr,
						 perm_string method_name) const
{
      unsigned nparms = 0;
      const char*sys_name = nullptr;
      bool key_var = false;

      if (method_name == "num" || method_name == "size") {
	    sys_name = "$size";
      } else if (method_name == "exists") {
	    sys_name = "$ivl_assoc_method$exists";
	    nparms = 1;
      } else if (method_name == "first") {
	    sys_name = "$ivl_assoc_method$first";
	    nparms = 1;
	    key_var = true;
      } else if (method_name == "last") {
	    sys_name = "$ivl_assoc_method$last";
	    nparms = 1;
	    key_var = true;
      } else if (method_name == "next") {
	    sys_name = "$ivl_assoc_method$next";
	    nparms = 1;
	    key_var = true;
      } else if (method_name == "prev") {
	    sys_name = "$ivl_assoc_method$prev";
	    nparms = 1;
	    key_var = true;
      } else if (is_array_ordering_method(method_name)) {
	    cerr << get_fileline() << ": error: The " << method_name
		 << "() method is not allowed for an associative array "
		 << "(IEEE1800-2017 7.12.2)." << endl;
	    des->errors += 1;
	    return nullptr;
      } else if (is_array_locator_method(method_name) ||
		 is_array_reduction_method(method_name)) {
	    cerr << get_fileline() << ": sorry: The " << method_name
		 << "() method of an associative array is not yet supported."
		 << endl;
	    des->errors += 1;
	    return nullptr;
      } else if (method_name == "delete") {
	    cerr << get_fileline() << ": error: The delete() method of an "
		 << "associative array is a void function and cannot be used "
		 << "in an expression." << endl;
	    des->errors += 1;
	    return nullptr;
      } else {
	    cerr << get_fileline() << ": error: Method " << method_name
		 << " is not an associative array method." << endl;
	    des->errors += 1;
	    return nullptr;
      }

      if (key_var && assoc->wildcard()) {
	    cerr << get_fileline() << ": error: The " << method_name
		 << "() method is not allowed for an associative array "
		 << "with a wildcard index type." << endl;
	    des->errors += 1;
	    return nullptr;
      }

      if (parms_.size() != nparms ||
	  (nparms == 1 && parms_[0].parm == nullptr)) {
	    cerr << get_fileline() << ": error: " << method_name
		 << "() method of an associative array takes "
		 << (nparms ? "one argument." : "no arguments.") << endl;
	    des->errors += 1;
	    return nullptr;
      }

      NetESFunc*sys_expr = new NetESFunc(sys_name, &netvector_t::atom2s32,
					 1 + nparms);
      sys_expr->set_line(*this);
      sys_expr->parm(0, sub_expr);
      if (nparms == 0)
	    return sys_expr;

      PExpr*arg = parms_[0].parm;
      NetExpr*key;
      if (key_var) {
	      // The key argument is a ref argument: a variable of the
	      // index type that the method reads and writes.
	    key = arg->elaborate_expr(des, scope, (unsigned)0, NO_FLAGS);
	    const NetESignal*sig = dynamic_cast<NetESignal*>(key);
	    bool ok = sig && sig->word_index() == nullptr
		  && sig->sig()->unpacked_dimensions() == 0;
	    if (const auto*prop = dynamic_cast<const NetEProperty*>(key)) {
		    // Only a whole, writable property of a single object.
		  const NetNet*obj = prop->get_sig();
		  if (obj && obj->unpacked_dimensions() == 0 && !prop->get_index()
		      && !is_whole_unpacked_array_expr(prop)) {
			const auto*cls = dynamic_cast<const netclass_t*>(obj->net_type());
			ok = cls && !cls->get_prop_qual(prop->property_idx()).test_const();
		  }
	    }
	    if (ok) {
		  ivl_variable_type_t ktype = key->expr_type();
		  if (assoc->string_key())
			ok = ktype == IVL_VT_STRING;
		  else
			ok = ktype == IVL_VT_BOOL || ktype == IVL_VT_LOGIC;
	    }
	    if (key && !ok) {
		  cerr << arg->get_fileline() << ": sorry: The argument of "
		       << method_name << "() must be a variable of the "
		       << "associative array index type." << endl;
		  des->errors += 1;
		  delete key;
		  key = nullptr;
	    }
      } else {
	    key = elab_assoc_key(des, scope, assoc, arg);
      }
      if (key == nullptr) {
	    delete sys_expr;
	    return nullptr;
      }
      sys_expr->parm(1, key);
      return sys_expr;
}

/*
 * Look for a method of a given object. The search_results gives us the
 * information we need to look into this case: The net is the object that will
 * have its method applied, and the path_tail is the method we are looking
 * for. The method name is to be interpreted based on the type of the item. So
 * for example if the object is:
 *
 *     <scope>.x.len()
 *
 * Then net refers to object named x, and path_head is "<scope>.x". The method is
 * "len" in path_tail, and if x is a string object, we can handle the case.
 */
NetExpr* PECallFunction::elaborate_expr_method_(Design*des, NetScope*scope,
						symbol_search_results&search_results)
						const
{
      if (!gn_system_verilog()) {
	    cerr << get_fileline() << ": error: "
		 << "Enable SystemVerilog to support object methods." << endl;
	    des->errors += 1;
	    return 0;
      }

      if (NetNet*idx = fixed_array_index(search_results)) {
	    if (with_expr_ || parms_.size() > 1) return nullptr;
	    if (!parms_.empty() && parms_[0].parm) {
		  unique_ptr<NetExpr> dim(elab_and_eval(des, scope, parms_[0].parm, -1, true));
		  long value;
		  if (!dim || !eval_as_long(value, dim.get()) || value != 1)
			return nullptr;
	    }
	    NetESignal*res = new NetESignal(idx);
	    res->set_line(*this);
	    return res;
      }

	// For c.prop.method(), check access before dispatching on the property type.
      if (search_results.path_tail.size() == 2) {
	    const netclass_t*cls = dynamic_cast<const netclass_t*>(search_results.type);
	    if (!cls && search_results.net && search_results.net->net_type()) {
		  cls = dynamic_cast<const netclass_t*>(search_results.net->net_type());
	    }
	    if (cls && search_results.net) {
		  perm_string prop_name = search_results.path_tail.front().name;
		  int pidx = cls->property_idx_from_name(prop_name);
		  if (pidx >= 0) {
			property_qualifier_t qual = cls->get_prop_qual(pidx);
			if (qual.test_local() &&
			    !cls->get_prop_owner(pidx)->test_scope_is_method(scope)) {
			      cerr << get_fileline() << ": error: "
				   << "Local property " << cls->get_prop_name(pidx)
				   << " is not accessible in this context."
				   << " (scope=" << scope_path(scope) << ")" << endl;
			      des->errors += 1;
				// A null result would also report a missing method.
			      NetEConst*bad = make_const_x(1);
			      bad->set_line(*this);
			      return bad;
			}

			ivl_type_t ptype = cls->get_prop_type(pidx);
			if (ptype &&
			    (ptype->base_type() == IVL_VT_DARRAY ||
			     ptype->base_type() == IVL_VT_QUEUE)) {
			      NetNet*static_net = nullptr;
			      if (qual.test_static()) {
				    perm_string pname = lex_strings.make(cls->get_prop_name(pidx));
				    static_net = cls->find_static_property(pname);
				    ivl_assert(*this, static_net);
			      }
			      NetExpr*prop;
			      if (static_net) {
				    NetESignal*sig = new NetESignal(static_net);
				    sig->set_line(*this);
				    prop = sig;
			      } else {
				    NetEProperty*eprop = new NetEProperty(search_results.net, pidx, nullptr);
				    eprop->set_line(*this);
				    prop = eprop;
			      }
			      if (auto assoc = dynamic_cast<const netassoc_t*>(ptype)) {
				    perm_string mname = search_results.path_tail.back().name;
				    if (static_net)
					  return elaborate_assoc_method_(des, scope, assoc,
									 prop, mname);
				    cerr << get_fileline() << ": sorry: "
				         << "Calling methods of an associative array class "
				         << "property that is not static is not supported yet."
				         << endl;
				    des->errors += 1;
				    delete prop;
				    return nullptr;
			      }
			      perm_string method_name = search_results.path_tail.back().name;
			      ivl_type_t element_type = ivl_type_element(ptype);
			      const netqueue_t*queue = dynamic_cast<const netqueue_t*>(ptype);
			      const char* kind = queue ? "queue" : "dynamic array";
			      if (method_name == "size") {
				    if (parms_.size() != 0) {
					  cerr << get_fileline() << ": error: size() method "
					       << "takes no arguments" << endl;
					  des->errors += 1;
				    }
				    NetESFunc*sys_expr = new NetESFunc("$size", &netvector_t::atom2s32, 1);
				    sys_expr->set_line(*this);
				    sys_expr->parm(0, prop);
				    return sys_expr;
			      }
			      if (queue && method_name == "pop_back") {
				    if (parms_.size() != 0) {
					  cerr << get_fileline() << ": error: pop_back() method "
					       << "takes no arguments" << endl;
					  des->errors += 1;
				    }
				    NetESFunc*sys_expr = new NetESFunc("$ivl_queue_method$pop_back",
								      element_type, 1);
				    sys_expr->set_line(*this);
				    sys_expr->parm(0, prop);
				    return sys_expr;
			      }
			      if (queue && method_name == "pop_front") {
				    if (parms_.size() != 0) {
					  cerr << get_fileline() << ": error: pop_front() method "
					       << "takes no arguments" << endl;
					  des->errors += 1;
				    }
				    NetESFunc*sys_expr = new NetESFunc("$ivl_queue_method$pop_front",
								      element_type, 1);
				    sys_expr->set_line(*this);
				    sys_expr->parm(0, prop);
				    return sys_expr;
			      }
			      if (is_array_locator_method(method_name)) {
				    return elab_array_locator_method(des, scope, *this,
						method_name, prop, element_type,
						ptype, parms_, with_expr_, kind);
			      }
			      if (is_array_reduction_method(method_name)) {
				    return elab_array_reduction_method(des, scope, *this,
						method_name, prop, element_type,
						parms_, with_expr_, kind,
						queue_item_, queue_index_);
			      }
			}

			// c.p.m() where p is a string or enumeration property:
			// call the built-in method on the property value.
			const netenum_t*prop_enum = nullptr;
			if (search_results.path_tail.front().index.empty())
			      prop_enum = dynamic_cast<const netenum_t*>(ptype);
			if (prop_enum ||
			    (ptype && ptype->base_type() == IVL_VT_STRING)) {
			      NetExpr*prop;
			      if (qual.test_static()) {
				    perm_string pname = lex_strings.make(cls->get_prop_name(pidx));
				    NetNet*static_net = cls->find_static_property(pname);
				    ivl_assert(*this, static_net);
				    NetESignal*sig = new NetESignal(static_net);
				    sig->set_line(*this);
				    prop = sig;
			      } else {
				      // c.p[i].m() where p is an array of strings.
				    NetExpr*index = nullptr;
				    if (auto array = dynamic_cast<const netuarray_t*>(ptype)) {
					  const auto&src = search_results.path_tail.front().index;
					  size_t ndims = array->static_dimensions().size();
					  if (src.size() != ndims) {
						cerr << get_fileline() << ": error: "
						     << "Got " << src.size() << " indices, "
						     << "expecting " << ndims
						     << " to index the property "
						     << prop_name << "." << endl;
						des->errors += 1;
						return nullptr;
					  }
					  index = make_property_index(des, scope, this,
								      src, array);
				    }
				    NetEProperty*eprop = new NetEProperty(search_results.net, pidx, index);
				    eprop->set_line(*this);
				    prop = eprop;
			      }
			      perm_string method_name = search_results.path_tail.back().name;
			      if (prop_enum)
				    return check_for_enum_methods(this, des, scope,
								  prop_enum, path_,
								  method_name, prop,
								  parms_);
			      return elaborate_string_method_(des, scope, prop,
							      method_name);
			}

			// c.p.m() where p is a class-typed property: call m in the
			// property's class, using the property access as "this".
			if (const netclass_t*prop_cls = dynamic_cast<const netclass_t*>(ptype)) {
			      NetExpr*prop;
			      if (qual.test_static()) {
				    perm_string pname = lex_strings.make(cls->get_prop_name(pidx));
				    NetNet*static_net = cls->find_static_property(pname);
				    ivl_assert(*this, static_net);
				    NetESignal*sig = new NetESignal(static_net);
				    sig->set_line(*this);
				    prop = sig;
			      } else {
				    NetEProperty*eprop = new NetEProperty(search_results.net, pidx, nullptr);
				    eprop->set_line(*this);
				    prop = eprop;
			      }
			      perm_string method_name = search_results.path_tail.back().name;
			      return elaborate_class_method_net_this_(des, scope, prop, prop_cls,
							      method_name, nullptr);
			}
		  }
	    }
      }

      if (search_results.path_tail.size() > 1) {
	    return elaborate_expr_method_chained_(des, scope, search_results);
      }

      if (debug_elaborate) {
	    cerr << get_fileline() << ": PECallFunction::elaborate_expr_method_: "
		 << "search_results.scope: " << scope_path(search_results.scope) << endl;
	    cerr << get_fileline() << ": PECallFunction::elaborate_expr_method_: "
		 << "search_results.path_head: " << search_results.path_head << endl;
	    cerr << get_fileline() << ": PECallFunction::elaborate_expr_method_: "
		 << "search_results.path_tail: " << search_results.path_tail << endl;
	    if (search_results.net)
		  cerr << get_fileline() << ": PECallFunction::elaborate_expr_method_: "
		       << "search_results.net->data_type: " << search_results.net->data_type() << endl;
	    if (search_results.net && search_results.net->net_type())
		  cerr << get_fileline() << ": PECallFunction::elaborate_expr_method_: "
		       << "search_results.net->net_type: " << *search_results.net->net_type() << endl;
	    if (search_results.par_val)
		  cerr << get_fileline() << ": PECallFunction::elaborate_expr_method_: "
		       << "search_results.par_val: " << *search_results.par_val << endl;
	    if (search_results.type)
		  cerr << get_fileline() << ": PECallFunction::elaborate_expr_method_: "
		       << "search_results.type: " << *search_results.type << endl;
      }

      if (search_results.par_val && search_results.type) {
	    return elaborate_expr_method_par_(des, scope, search_results);
      }

      if (const netuarray_t*utype = fixed_array_method_receiver(search_results)) {
	    perm_string method = search_results.path_tail.front().name;
	    if (!parms_.empty()) {
		  cerr << get_fileline() << ": error: " << method
		       << "() method takes no arguments" << endl;
		  des->errors += 1;
		  return nullptr;
	    }
	    ivl_type_t element = utype->element_type();
	    if (with_expr_ && (method_supports_integral(element) ||
			       method_supports_real(element)))
		  prepare_fixed_iterator_(scope, element);
	    return elab_fixed_array_reduction(des, *this, method, search_results.net,
					      element, with_expr_, fixed_item_, fixed_index_);
      }

      NetExpr* sub_expr = 0;
      if (search_results.net) {
	    NetESignal*tmp = new NetESignal(search_results.net);
	    tmp->set_line(*this);
	    sub_expr = tmp;
      }

      // Queue variable with a select expression. The type of this expression
      // is the type of the object that will interpret the method. For
      // example:
      //    <scope>.x[e].len()
      // If x is a queue of strings, then x[e] is a string. Elaborate the x[e]
      // expression and pass that to the len() method.
      if (search_results.net && search_results.net->data_type()==IVL_VT_QUEUE &&
          search_results.path_head.back().index.size()==1) {

	    const NetNet*net = search_results.net;
	    const netdarray_t*darray = net->darray_type();
	    const index_component_t&use_index = search_results.path_head.back().index.back();
	    ivl_assert(*this, use_index.msb != 0);
	    ivl_assert(*this, use_index.lsb == 0);

	    NetExpr*mux = elab_and_eval(des, scope, use_index.msb, -1, false);
	    if (!mux) return 0;

	    NetESelect*tmp = new NetESelect(sub_expr, mux, darray->element_width(), darray->element_type());
	    tmp->set_line(*this);
	    sub_expr = tmp;
      }

      if (debug_elaborate && sub_expr) {
	    cerr << get_fileline() << ": PECallFunction::elaborate_expr_method_: "
		 << "sub_expr->expr_type: " << sub_expr->expr_type() << endl;
	    if (sub_expr->net_type())
		  cerr << get_fileline() << ": PECallFunction::elaborate_expr_method_: "
		       << "sub_expr->net_type: " << *sub_expr->net_type() << endl;
      }

      ivl_assert(*this, sub_expr);


      // Dynamic array or queue methods when there is no index.
      if (search_results.net &&
	  (search_results.net->data_type()==IVL_VT_DARRAY ||
	   search_results.net->data_type()==IVL_VT_QUEUE) &&
	  search_results.path_head.back().index.size()==0) {

	    perm_string method_name = search_results.path_tail.back().name;

	    if (const netassoc_t*assoc =
		dynamic_cast<const netassoc_t*>(search_results.net->darray_type()))
		  return elaborate_assoc_method_(des, scope, assoc, sub_expr,
						 method_name);

	    if (method_name == "size") {
		  if (parms_.size() != 0) {
			cerr << get_fileline() << ": error: size() method "
			     << "takes no arguments" << endl;
			des->errors += 1;
		  }
		  NetESFunc*sys_expr = new NetESFunc("$size", &netvector_t::atom2s32, 1);
		  sys_expr->set_line(*this);
		  sys_expr->parm(0, sub_expr);
		  return sys_expr;
	    }

	    const netdarray_t*dar = search_results.net->darray_type();
	    ivl_assert(*this, dar);
	    ivl_type_t element_type = dar->element_type();
	    const netqueue_t*queue = search_results.net->queue_type();
	    ivl_type_t value_rtype = queue ? static_cast<ivl_type_t>(queue)
					  : static_cast<ivl_type_t>(dar);
	    const char* kind = queue ? "queue" : "dynamic array";

	    if (queue && method_name == "pop_back") {
		  if (parms_.size() != 0) {
			cerr << get_fileline() << ": error: pop_back() method "
			     << "takes no arguments" << endl;
			des->errors += 1;
		  }
		  NetESFunc*sys_expr = new NetESFunc("$ivl_queue_method$pop_back",
						     element_type, 1);
		  sys_expr->set_line(*this);
		  sys_expr->parm(0, sub_expr);
		  return sys_expr;
	    }

	    if (queue && method_name == "pop_front") {
		  if (parms_.size() != 0) {
			cerr << get_fileline() << ": error: pop_front() method "
			     << "takes no arguments" << endl;
			des->errors += 1;
		  }
		  NetESFunc*sys_expr = new NetESFunc("$ivl_queue_method$pop_front",
						     element_type, 1);
		  sys_expr->set_line(*this);
		  sys_expr->parm(0, sub_expr);
		  return sys_expr;
	    }

	    if (is_array_locator_method(method_name)) {
		  return elab_array_locator_method(des, scope, *this, method_name,
						   sub_expr, element_type,
						   value_rtype, parms_, with_expr_,
						   kind);
	    }
	    if (is_array_reduction_method(method_name)) {
		  return elab_array_reduction_method(des, scope, *this, method_name,
						     sub_expr, element_type,
						     parms_, with_expr_, kind,
						     queue_item_, queue_index_);
	    }

	    cerr << get_fileline() << ": error: Method " << method_name
		 << " is not a " << kind << " method." << endl;
	    des->errors += 1;
	    return 0;
      }
      // FIXME: Need to check for unpacked array reduction calls.

      // Enumeration methods.
      if (search_results.net && search_results.net->enumeration()) {

	    const NetNet*net = search_results.net;
	    const netenum_t*netenum = net->enumeration();

	    // Get the method name that we are looking for.
	    perm_string method_name = search_results.path_tail.back().name;
	    return check_for_enum_methods(this, des, scope,
					  netenum, path_,
					  method_name, sub_expr,
					  parms_);
      }

      // Class methods. Generate function call to the class method.
      if (sub_expr->expr_type()==IVL_VT_CLASS) {

	    perm_string method_name = search_results.path_tail.back().name;

	    NetNet*net = search_results.net;
	    const netclass_t*class_type = dynamic_cast<const netclass_t*>(search_results.type);
	    ivl_assert(*this, class_type);
	    // A call through super is not virtual.
	    bool nonvirtual = !search_results.path_head.empty()
		  && search_results.path_head.back().name == "#";
	    return elaborate_class_method_net_(des, scope, net, class_type,
					       method_name, nullptr, nonvirtual);
      }

      // String methods.
      if (sub_expr->expr_type()==IVL_VT_STRING)
	    return elaborate_string_method_(des, scope, sub_expr,
					    search_results.path_tail.back().name);

      return 0;
}

/*
 * Elaborate a call of a built-in string method on the string
 * expression sub_expr.
 */
NetExpr* PECallFunction::elaborate_string_method_(Design*des, NetScope*scope,
						  NetExpr*sub_expr,
						  perm_string method_name) const
{
      if (method_name == "len") {
	    check_number_of_args(des, method_name, *this, 0, parms_.size());
	    NetESFunc*sys_expr = new NetESFunc("$ivl_string_method$len",
					       &netvector_t::atom2s32, 1);
	    sys_expr->set_line(*this);
	    sys_expr->parm(0, sub_expr);
	    return sys_expr;
      }

      if (method_name == "putc") {
	    check_number_of_args(des, method_name, *this, 2, parms_.size());
	    cerr << get_fileline() << ": sorry: String method 'putc()' "
		    "is not currently supported." << endl;
	    return nullptr;
      }

      if (method_name == "getc") {
	    check_number_of_args(des, method_name, *this, 1, parms_.size());

	    NetESFunc*sys_expr = new NetESFunc("$ivl_string_method$getc",
					       &netvector_t::atom2s8,
					       parms_.size() > 0 ? 2 : 1);
	    sys_expr->set_line(*this);
	    sys_expr->parm(0, sub_expr);
	    if (parms_.size() > 0) {
		  static const std::vector<perm_string> parm_names = {
			perm_string::literal("i"),
		  };
		  auto args = map_named_args(des, parm_names, parms_);
		  auto expr = elaborate_rval_expr(des, scope, &netvector_t::atom4s32,
						  args[0], false);
		  if (! arg_is_int(expr) ) {
			cerr << get_fileline() << ": error: string method '"
			     << method_name << "()' argument (" << *parms_[0].parm
			     << ") cannot be converted to an int." << endl;
			des->errors += 1;
		  }
		  sys_expr->parm(1, expr);
	    }
	    return sys_expr;
      }

      if (method_name == "toupper") {
	    check_number_of_args(des, method_name, *this, 0, parms_.size());
	    NetESFunc*sys_expr = new NetESFunc("$ivl_string_method$toupper",
					       &netstring_t::type_string, 1);
	    sys_expr->set_line(*this);
	    sys_expr->parm(0, sub_expr);
	    return sys_expr;
      }

      if (method_name == "tolower") {
	    check_number_of_args(des, method_name, *this, 0, parms_.size());
	    NetESFunc*sys_expr = new NetESFunc("$ivl_string_method$tolower",
					       &netstring_t::type_string, 1);
	    sys_expr->set_line(*this);
	    sys_expr->parm(0, sub_expr);
	    return sys_expr;
      }

      if ((method_name == "compare") ||
	  (method_name == "icompare")) {
	    check_number_of_args(des, method_name, *this, 1, parms_.size());
	    const char* name = (method_name ==
				"compare") ? "$ivl_string_method$compare" :
					     "$ivl_string_method$icompare";
	    NetESFunc*sys_expr = new NetESFunc(name, &netvector_t::atom2s32,
					       parms_.size() > 0 ? 2 : 1);
	    sys_expr->set_line(*this);
	    sys_expr->parm(0, sub_expr);
	    if (parms_.size() > 0) {
		  static const std::vector<perm_string> parm_names = {
			perm_string::literal("s"),
		  };
		  auto args = map_named_args(des, parm_names, parms_);
		  auto expr = elaborate_rval_expr(des, scope,
						  &netstring_t::type_string,
						  args[0], false);
		  if (! arg_is_string(expr)) {
			cerr << get_fileline() << ": error: string method '"
			     << method_name << "()' argument (" << *parms_[0].parm
			     << ") cannot be converted to a string." << endl;
			des->errors += 1;
		  }
		  sys_expr->parm(1, expr);
	    }
	    return sys_expr;
      }

      if (method_name == "substr") {
	    check_number_of_args(des, method_name, *this, 2, parms_.size());

	    static const std::vector<perm_string> parm_names = {
		  perm_string::literal("i"),
		  perm_string::literal("j")
	    };
	    auto args = map_named_args(des, parm_names, parms_);

	    NetESFunc*sys_expr = new NetESFunc("$ivl_string_method$substr",
					       &netstring_t::type_string, 3);
	    sys_expr->set_line(*this);
	    sys_expr->parm(0, sub_expr);

	    for (int i = 0; i < 2; i++) {
		  if (!args[i]) {
			NetEConst*expr = make_const_0(32);
			expr->set_line(*this);
			sys_expr->parm(i + 1, expr);
			continue;
		  }

		  auto expr = elaborate_rval_expr(des, scope,
						  &netvector_t::atom4s32,
						  args[i], false);
		  sys_expr->parm(i + 1, expr);
	    }

	    return sys_expr;
      }

      if (method_name == "atoi") {
	    check_number_of_args(des, method_name, *this, 0, parms_.size());
	    NetESFunc*sys_expr = new NetESFunc("$ivl_string_method$atoi",
					       netvector_t::integer_type(), 1);
	    sys_expr->parm(0, sub_expr);
	    return sys_expr;
      }

      if (method_name == "atohex") {
	    check_number_of_args(des, method_name, *this, 0, parms_.size());
	    NetESFunc*sys_expr = new NetESFunc("$ivl_string_method$atohex",
					       netvector_t::integer_type(), 1);
	    sys_expr->parm(0, sub_expr);
	    return sys_expr;
      }

      if (method_name == "atooct") {
	    check_number_of_args(des, method_name, *this, 0, parms_.size());
	    NetESFunc*sys_expr = new NetESFunc("$ivl_string_method$atooct",
					       netvector_t::integer_type(), 1);
	    sys_expr->parm(0, sub_expr);
	    return sys_expr;
      }

      if (method_name == "atobin") {
	    check_number_of_args(des, method_name, *this, 0, parms_.size());
	    NetESFunc*sys_expr = new NetESFunc("$ivl_string_method$atobin",
					       netvector_t::integer_type(), 1);
	    sys_expr->parm(0, sub_expr);
	    return sys_expr;
      }

      if (method_name == "atoreal") {
	    check_number_of_args(des, method_name, *this, 0, parms_.size());
	    NetESFunc*sys_expr = new NetESFunc("$ivl_string_method$atoreal",
					       &netreal_t::type_real, 1);
	    sys_expr->parm(0, sub_expr);
	    return sys_expr;
      }

      if ((method_name == "itoa")   ||
	  (method_name == "hextoa") ||
	  (method_name == "octtoa") ||
	  (method_name == "bintoa") ||
	  (method_name == "realtoa")) {
	    check_number_of_args(des, method_name, *this, 1, parms_.size());
	    cerr << get_fileline() << ": sorry: String method '"
		 << method_name << "()' is not currently supported." << endl;
	    return 0;
      }

      cerr << get_fileline() << ": error: Unknown string method '"
	   << method_name << "()'." << endl;
      des->errors += 1;
      return 0;
}

static string get_const_str_param(Design*des, NetScope*scope, PExpr*expr,
                                  const perm_string name, const LineInfo &loc)
{
      string ret;
      const NetExpr*tmp = elab_and_eval(des, scope, expr, -1, true);
      const NetEConst*cval = dynamic_cast<const NetEConst*>(tmp);
      if (cval && cval->value().is_string()) {
	    ret = cval->value().as_string();
      } else {
	    cerr << loc.get_fileline() << ": error: string method '"
	         << name << "()' argument (" << *expr
	         << ") cannot be converted to a constant string." << endl;
	    ret = string("");
	    des->errors += 1;
      }
      return ret;
}

static long get_const_int_param(Design*des, NetScope*scope, PExpr*expr,
                                const perm_string name, const LineInfo &loc)
{
      long ret;
      const NetExpr*tmp = elab_and_eval(des, scope, expr, -1, true);
      const NetEConst*cval = dynamic_cast<const NetEConst*>(tmp);
	// Map an index with undefined bit to be out of range.
      if (cval && ! cval->value().is_defined()) {
	    ret = -1;
      } else if (! eval_as_long(ret, tmp)) {
	    cerr << loc.get_fileline() << ": error: string method '" << name
	         << "()' argument (" << *expr
	         << ") cannot be converted to a constant int." << endl;
	    ret = -1;
	    des->errors += 1;
      }
      return ret;
}

static uint32_t get_dec_val(const char* str)
{
      uint32_t res = 0;
      while (str && *str) {
            if (std::isdigit((int)*str)) {
                  res = (res * 10) + (*str - '0');
                  str += 1;
            } else if (*str == '_') {
                  str += 1;
            } else {
                  str = 0;
            }
      }
      return res;
}

static uint32_t get_hex_val(const char* str)
{
      uint32_t res = 0;
      while (str && *str) {
            switch (*str) {
                case '0':
                case '1':
                case '2':
                case '3':
                case '4':
                case '5':
                case '6':
                case '7':
                case '8':
                case '9':
                  res = (res * 16) + (*str - '0');
                  str += 1;
                  break;
                case 'a': case 'A':
                case 'b': case 'B':
                case 'c': case 'C':
                case 'd': case 'D':
                case 'e': case 'E':
                case 'f': case 'F':
                  res = (res * 16) + (std::toupper((int)*str) - 'A' + 10);
                  str += 1;
                  break;
                case '_':
                  str += 1;
                  break;
                default:
                  str = 0;
                  break;
            }
      }

      return res;
}

static uint32_t get_oct_val(const char* str)
{
      uint32_t res = 0;

      while (str && *str) {
            switch (*str) {
                case '0':
                case '1':
                case '2':
                case '3':
                case '4':
                case '5':
                case '6':
                case '7':
                  res = (res * 8) + (*str - '0');
                  str += 1;
                  break;
                case '_':
                  str += 1;
                  break;
                default:
                  str = 0;
                  break;
            }
      }

      return res;
}

static uint32_t get_bin_val(const char* str)
{
      uint32_t res = 0;
      while (str && *str) {
            switch (*str) {
                case '0':
                case '1':
                  res = (res * 2) + (*str - '0');
                  str += 1;
                  break;
                case '_':
                  str += 1;
                  break;
                default:
                  str = 0;
                  break;
            }
      }

      return res;
}

/*
 * Handle parameters differently because some must constant elimination is
 * possible here. We know by definition that the par_val is a constant
 * expression of some sort (it's a parameter value) and most methods are
 * stable in the sense that they generate a constant value for a constant input.
 */
NetExpr* PECallFunction::elaborate_expr_method_par_(Design*des, NetScope*scope,
						    const symbol_search_results&search_results)
						    const
{
      ivl_assert(*this, search_results.par_val);
      ivl_assert(*this, search_results.type);

      const NetExpr*par_val = search_results.par_val;
      ivl_type_t par_type = search_results.type;
      perm_string method_name = search_results.path_tail.back().name;

      // If the parameter is of type string, then look for the standard string
      // methods. Return an error if not found. Since we are assured that the
      // expression is a constant string, it should be able to calculate the
      // result at compile time.
      if (dynamic_cast<const netstring_t*>(par_type)) {

	    const NetECString*par_string = dynamic_cast<const NetECString*>(par_val);
	    ivl_assert(*par_val, par_string);
	    string par_value = par_string->value().as_string(true);

	    if (method_name == "len") {
		  check_number_of_args(des, method_name, *this, 0, parms_.size());
		  NetEConst*use_val = make_const_val_s(par_value.size());
		  use_val->set_line(*this);
		  return use_val;
	    }

	    if (method_name == "putc") {
		  check_number_of_args(des, method_name, *this, 2, parms_.size());
		  cerr << get_fileline() << ": error: string method 'putc()' "
		       << "cannot modify a parameter." << endl;
		  des->errors += 1;
		  return 0;
	    }

	    if (method_name == "getc") {
		  check_number_of_args(des, method_name, *this, 1, parms_.size());
		  long idx = -1;
		  if (parms_.size() > 0) {
			idx = get_const_int_param(des, scope, parms_[0].parm,
			                          method_name, *this);
		  }
		  NetEConst*ret_val;
		  if ((idx < 0) || (static_cast<unsigned>(idx) > par_value.size())) {
			ret_val = make_const_val_s(0);
		  } else {
			ret_val = make_const_val_s(par_value[idx]);
		  }
		  ret_val->set_line(*this);
		  return ret_val;
	    }

	    if (method_name == "toupper") {
		  check_number_of_args(des, method_name, *this, 0, parms_.size());
		  string s_upper = par_value;
		  std::transform(s_upper.begin(), s_upper.end(), s_upper.begin(),
				 [](unsigned char c){ return std::toupper(c); });
		  NetEConst*use_val = new NetECString(s_upper);
		  use_val->set_line(*this);
		  return use_val;
	    }

	    if (method_name == "tolower") {
		  check_number_of_args(des, method_name, *this, 0, parms_.size());
		  string s_lower = par_value;
		  std::transform(s_lower.begin(), s_lower.end(), s_lower.begin(),
				 [](unsigned char c){ return std::tolower(c); });
		  NetEConst*use_val = new NetECString(s_lower);
		  use_val->set_line(*this);
		  return use_val;
	    }

	    if (method_name=="compare") {
		  check_number_of_args(des, method_name, *this, 1, parms_.size());
		  string str = par_value;
		  if (parms_.size() > 0) {
			str = get_const_str_param(des, scope, parms_[0].parm,
			                          method_name, *this);
		  }
		  NetEConst*ret_val = make_const_val_s(par_value.compare(str));
		  ret_val->set_line(*this);
		  return ret_val;
	    }

	    if (method_name=="icompare") {
		  check_number_of_args(des, method_name, *this, 1, parms_.size());
		  string s_lower = par_value;
		  std::transform(s_lower.begin(), s_lower.end(), s_lower.begin(),
				 [](unsigned char c){ return std::tolower(c); });
		  string str = s_lower;
		  if (parms_.size() > 0) {
			str = get_const_str_param(des, scope, parms_[0].parm,
			                          method_name, *this);
			std::transform(str.begin(), str.end(), str.begin(),
			               [](unsigned char c){ return std::tolower(c); });
		  }
		  NetEConst*ret_val = make_const_val_s(s_lower.compare(str));
		  ret_val->set_line(*this);
		  return ret_val;
	    }

	    if (method_name=="substr") {
		  check_number_of_args(des, method_name, *this, 2, parms_.size());
		  cerr << get_fileline() << ": sorry: string method: '"
		       << method_name << "()' is not currently supported."
		       << endl;
		  return 0;
	    }

	    if (method_name == "atoi") {
		  check_number_of_args(des, method_name, *this, 0, parms_.size());
		  NetEConst*use_val = make_const_val(get_dec_val(par_value.c_str()));
		  use_val->set_line(*this);
		  return use_val;
	    }

	    if (method_name == "atohex") {
		  check_number_of_args(des, method_name, *this, 0, parms_.size());
		  NetEConst*use_val = make_const_val(get_hex_val(par_value.c_str()));
		  use_val->set_line(*this);
		  return use_val;
	    }

	    if (method_name=="atooct") {
		  check_number_of_args(des, method_name, *this, 0, parms_.size());
		  NetEConst*use_val = make_const_val(get_oct_val(par_value.c_str()));
		  use_val->set_line(*this);
		  return use_val;
	    }

	    if (method_name=="atobin") {
		  check_number_of_args(des, method_name, *this, 0, parms_.size());
		  NetEConst*use_val = make_const_val(get_bin_val(par_value.c_str()));
		  use_val->set_line(*this);
		  return use_val;
	    }

	    if (method_name == "atoreal") {
		  check_number_of_args(des, method_name, *this, 0, parms_.size());
		  NetECReal*use_val = new NetECReal(verireal(par_value.c_str()));
		  use_val->set_line(*this);
		  return use_val;
	    }

	    if ((method_name=="itoa")   ||
	        (method_name=="hextoa") ||
	        (method_name=="octtoa") ||
	        (method_name=="bintoa") ||
	        (method_name=="realtoa")) {
		  check_number_of_args(des, method_name, *this, 1, parms_.size());
		  cerr << get_fileline() << ": error: string method '"
		       << method_name << "()' cannot modify a parameter."
		       << endl;
		  des->errors += 1;
		  return 0;
	    }

	      // Anything that is not handled above is an unknown string method.
	    cerr << get_fileline() << ": error: Unknown string method: '"
	         << method_name << "'()." << endl;
	    des->errors += 1;
	    return 0;
      }

      // The name() method of an enumeration parameter. The value is a
      // constant, so find the matching enumeration name at compile time. If
      // the value does not match any name, the result is the empty string,
      // which is what name() returns for a variable.
      if (dynamic_cast<const netenum_t*>(par_type) && method_name == "name") {
	    const NetEConst*par_const = dynamic_cast<const NetEConst*>(par_val);
	    if (par_const) {
		  check_number_of_args(des, method_name, *this, 0, parms_.size());
		  const netenum_t*netenum = dynamic_cast<const netenum_t*>(par_type);
		  perm_string item = netenum->find_value(par_const->value());
		  NetEConst*use_val = new NetECString(item.nil() ? "" : item.str());
		  use_val->set_line(*this);
		  return use_val;
	    }
      }

      // If we haven't figured out what to do with this method by now,
      // something went wrong.
      cerr << get_fileline() << ": sorry: Don't know how to handle method '"
           << method_name << "()' for parameter of type:" << endl;
      cerr << get_fileline() << ":      : " << *par_type << endl;
      cerr << get_fileline() << ":      : in scope " << scope_path(scope) << endl;
      des->errors += 1;
      return 0;
}

struct cast_type_info_t {
      ivl_variable_type_t expr_type;
      unsigned int width;
};

static cast_type_info_t cast_type_info(ivl_type_t type)
{
      if (auto darray = dynamic_cast<const netdarray_t *>(type)) {
	    return { darray->element_base_type(),
		     static_cast<unsigned int>(darray->element_width()) };
      }

      if (auto string_type = dynamic_cast<const netstring_t *>(type)) {
	    return { string_type->base_type(), 8 };
      }

      return { type->base_type(),
	       static_cast<unsigned int>(type->packed_width()) };
}

static unsigned int evaluate_cast_size(Design *des, NetScope *scope,
				       PExpr *target, const LineInfo &loc)
{
      unsigned int width = 0;
      auto size_expr = elab_and_eval(des, scope, target, -1, true);
      const auto size_const = dynamic_cast<NetEConst *>(size_expr);
      if (size_const && !size_const->value().is_negative())
	    width = size_const->value().as_ulong();
      delete size_expr;

      if (width == 0) {
	    cerr << loc.get_fileline() << ": error: Cast size expression "
		 << "must be constant and greater than zero." << endl;
	    des->errors += 1;
      }

      return width;
}

static bool test_size_cast_base(Design *des, NetScope *scope, PExpr *base,
				const LineInfo &loc)
{
      PExpr::width_mode_t mode = PExpr::SIZED;
      base->test_width(des, scope, mode);

      if (type_is_vectorable(base->expr_type()))
	    return true;

      cerr << loc.get_fileline() << ": error: Cast base expression "
	   << "must be a vector type." << endl;
      des->errors += 1;
      return false;
}

PECast::target_info_t PECast::resolve_target_(Design *des,
					     NetScope *scope) const
{
      target_info_t target_info;

      if (target_->test_type(des, scope)) {
	    auto type = target_->elaborate_type(
		  des, scope, PExpr::type_elaboration_context_t::CAST_TARGET);
	    if (!type)
		  return target_info;

	    target_info.kind = target_kind_t::TYPE;
	    target_info.type = type;
	    return target_info;
      }

      target_info.width = evaluate_cast_size(
	    des, scope, target_.get(), *this);
      if (target_info.width != 0)
	    target_info.kind = target_kind_t::SIZE;

      return target_info;
}

PECast::target_info_t PECast::target_for_scope_(Design *des,
						 NetScope *scope) const
{
      if (target_resolved_ && target_scope_ == scope)
	    return target_info_;

      return resolve_target_(des, scope);
}

unsigned int PECast::test_width(Design *des, NetScope *scope, width_mode_t &)
{
      ivl_assert(*this, target_);
      ivl_assert(*this, base_);

      if (!target_resolved_ || target_scope_ != scope) {
	    target_info_ = resolve_target_(des, scope);
	    target_scope_ = scope;
	    target_resolved_ = true;
      }

      const auto &target_info = target_info_;
      if (target_info.kind == target_kind_t::ERROR)
	    return 0;

      if (target_info.kind == target_kind_t::TYPE) {
	    width_mode_t mode = PExpr::SIZED;
	    base_->test_width(des, scope, mode);

	    auto type_info = cast_type_info(target_info.type);
	    expr_type_ = type_info.expr_type;
	    expr_width_ = type_info.width;
	    min_width_ = expr_width_;
	    signed_flag_ = target_info.type->get_signed();
	    return expr_width_;
      }

      ivl_assert(*this, target_info.kind == target_kind_t::SIZE);
      expr_width_ = target_info.width;
      if (!test_size_cast_base(des, scope, base_.get(), *this))
	    return 0;

      expr_type_ = base_->expr_type();
      min_width_ = expr_width_;
      signed_flag_ = base_->has_sign();
      return expr_width_;
}

NetExpr *PECast::elaborate_expr(Design *des, NetScope *scope, ivl_type_t,
				unsigned int flags) const
{
      ivl_assert(*this, target_);
      ivl_assert(*this, base_);

      auto target_info = target_for_scope_(des, scope);
      if (target_info.kind == target_kind_t::ERROR)
	    return nullptr;

      if (target_info.kind == target_kind_t::TYPE) {
	    width_mode_t mode = PExpr::SIZED;
	    base_->test_width(des, scope, mode);

	    auto type_info = cast_type_info(target_info.type);
	    return elaborate_type_cast_(des, scope, type_info.width,
					target_info.type, type_info.width,
					target_info.type->get_signed(),
					flags);
      }

      ivl_assert(*this, target_info.kind == target_kind_t::SIZE);
      return elaborate_size_cast_(des, scope, target_info.width,
				  target_info.width,
				  base_->has_sign(), flags);
}

NetExpr *PECast::elaborate_expr(Design *des, NetScope *scope,
				unsigned int expr_wid,
				unsigned int flags) const
{
      ivl_assert(*this, target_);
      ivl_assert(*this, base_);

      auto target_info = target_for_scope_(des, scope);
      if (target_info.kind == target_kind_t::ERROR)
	    return nullptr;

      if (target_info.kind == target_kind_t::TYPE) {
	    auto type_info = cast_type_info(target_info.type);
	    return elaborate_type_cast_(des, scope, expr_wid, target_info.type,
					type_info.width, signed_flag_,
					flags);
      }

      ivl_assert(*this, target_info.kind == target_kind_t::SIZE);
      return elaborate_size_cast_(des, scope, expr_wid, target_info.width,
				  signed_flag_, flags);
}

NetExpr *PECast::elaborate_size_cast_(Design *des, NetScope *scope,
				      unsigned int expr_wid,
				      unsigned int target_width,
				      bool signed_flag,
				      unsigned int flags) const
{
      flags &= ~SYS_TASK_ARG;

	// A cast behaves exactly like an assignment to a temporary variable,
	// so the temporary result size may affect the sub-expression width.
      unsigned int cast_width = base_->expr_width();
      if (cast_width < target_width)
	    cast_width = target_width;

      auto sub = base_->elaborate_expr(des, scope, cast_width, flags);
      if (!sub)
	    return nullptr;

	// Perform the cast. The extension method (zero/sign), if needed,
	// depends on the type of the base expression.
      auto tmp = cast_to_width(sub, target_width, base_->has_sign(), *this);

	// Pad up to the expression width. The extension method (zero/sign)
	// depends on the type of enclosing expression.
      return pad_to_width(tmp, expr_wid, signed_flag, *this);
}

NetExpr *PECast::elaborate_type_cast_(Design *des, NetScope *scope,
				      unsigned int expr_wid,
				      ivl_type_t target_type,
				      unsigned int target_width,
				      bool signed_flag,
				      unsigned int flags) const
{
      auto darray = dynamic_cast<const netdarray_t *>(target_type);
      auto vector = darray
	    ? dynamic_cast<const netvector_t *>(darray->element_type())
	    : nullptr;
      if (vector) {
	    unsigned int use_width = base_->expr_width();
	    auto base_expr = base_->elaborate_expr(des, scope, use_width,
					      NO_FLAGS);
	    if (!base_expr)
		  return nullptr;

	    ivl_assert(*this, vector->packed_width() > 0);
	    ivl_assert(*this, base_expr->expr_width() > 0);

	    // Find the number of elements needed to contain the source value.
	    int length = base_expr->expr_width() + vector->packed_width() - 1;
	    if (base_expr->expr_width() >
		static_cast<unsigned int>(vector->packed_width()))
		  length /= vector->packed_width();
	    else
		  length /= base_expr->expr_width();

	    auto length_expr = new NetEConst(verinum(length));
	    return new NetENew(target_type, length_expr, base_expr);
      }

      flags &= ~SYS_TASK_ARG;

	// A cast behaves exactly like an assignment to a temporary variable,
	// so the temporary result size may affect the sub-expression width.
      unsigned int cast_width = base_->expr_width();
      if (type_is_vectorable(base_->expr_type()) &&
	  cast_width < target_width)
	    cast_width = target_width;

	// A streaming concatenation is not elaborated like other expressions.
      auto stream = dynamic_cast<const PEStreamingConcat *>(base_.get());
      auto sub = stream
	    ? stream->elaborate_cast(des, scope, target_type, flags)
	    : base_->elaborate_expr(des, scope, cast_width, flags);
      if (!sub)
	    return nullptr;

      NetExpr *tmp = nullptr;
      if (dynamic_cast<const netreal_t *>(target_type)) {
	    switch (sub->expr_type()) {
		case IVL_VT_REAL:
		  return sub;
		case IVL_VT_LOGIC:
		case IVL_VT_BOOL:
		  return cast_to_real(sub);
		default:
		  break;
	    }
	    cerr << get_fileline() << " error: Expression of type `"
		 << sub->expr_type() << "` can not be cast to target type `real`."
		 << endl;
	    des->errors++;
	    return nullptr;
      }

      if (dynamic_cast<const netstring_t *>(target_type)) {
	    if (base_->expr_type() == IVL_VT_STRING)
		  return sub;
	    if (base_->expr_type() == IVL_VT_LOGIC ||
		base_->expr_type() == IVL_VT_BOOL)
		  return sub;
      } else if (target_type->packed()) {
	    switch (target_type->base_type()) {
		case IVL_VT_BOOL:
		  tmp = cast_to_int2(sub, target_width);
		  break;
		case IVL_VT_LOGIC:
		  tmp = cast_to_int4(sub, target_width);
		  break;
		default:
		  break;
	    }
      }

      if (tmp) {
	    if (tmp == sub) {
		    // We already had the correct base type, so we just need to
		    // fix the size. Note that even if the size is already correct,
		    // we still need to isolate the sub-expression from changes in
		    // the signedness pushed down from the main expression.
		  tmp = cast_to_width(sub, target_width, sub->has_sign(), *this);
	    }
	      // Keep the cast type only if width and signedness are unchanged.
	    if (expr_wid != target_width ||
		signed_flag != target_type->get_signed()) {
		  target_type = nullptr;
	    }
	    return pad_to_width(tmp, expr_wid, signed_flag, *this, target_type);
      }

      cerr << get_fileline()
	   << ": sorry: This cast operation is not yet supported." << endl;
      des->errors += 1;
      return nullptr;
}

unsigned PECastSign::test_width(Design *des, NetScope *scope, width_mode_t &mode)
{
      ivl_assert(*this, base_);

      expr_width_ = sign_cast_width(des, scope, *base_, mode);
      expr_type_  = base_->expr_type();
      min_width_  = base_->min_width();

      if (!type_is_vectorable(base_->expr_type())) {
	    cerr << get_fileline() << ": error: Cast base expression "
		    "must be a vector type." << endl;
	    des->errors += 1;
	    return 0;
      }

      return expr_width_;
}

NetExpr* PECastSign::elaborate_expr(Design *des, NetScope *scope,
				    unsigned expr_wid, unsigned flags) const
{
      ivl_assert(*this, base_);

      flags &= ~SYS_TASK_ARG; // don't propagate the SYS_TASK_ARG flag

      NetExpr *sub = base_->elaborate_expr(des, scope, expr_width_, flags);
      if (!sub)
	    return nullptr;

      return cast_to_width(sub, expr_wid, signed_flag_, *this);
}

unsigned PEConcat::test_width(Design*des, NetScope*scope, width_mode_t&)
{
      expr_width_ = 0;
      enum {NO, MAYBE, YES} expr_is_string = MAYBE;
      for (unsigned idx = 0 ; idx < parms_.size() ; idx += 1) {
	      // Add in the width of this sub-expression.
	    expr_width_ += parms_[idx]->test_width(des, scope, width_modes_[idx]);

	      // If we already know this is not a string, then move on.
	    if (expr_is_string == NO)
		  continue;

	      // If this expression is a string, then the
	      // concatenation is a string until we find a reason to
	      // deny it.
	    if (parms_[idx]->expr_type()==IVL_VT_STRING) {
		  expr_is_string = YES;
		  continue;
	    }

	      // If this is a string literal, then this may yet be a string.
	    if (dynamic_cast<PEString*> (parms_[idx]))
		  continue;

	      // Failed to allow a string result.
	    expr_is_string = NO;
      }

      expr_type_   = (expr_is_string==YES) ? IVL_VT_STRING : IVL_VT_LOGIC;
      signed_flag_ = false;

	// If there is a repeat expression, then evaluate the constant
	// value and set the repeat count.
      if (repeat_ && (scope != tested_scope_)) {
	    NetExpr*tmp = elab_and_eval(des, scope, repeat_, -1, true);
	    if (tmp == 0) return 0;

	    if (tmp->expr_type() == IVL_VT_REAL) {
		  cerr << tmp->get_fileline() << ": error: Concatenation "
		       << "repeat expression can not be REAL." << endl;
		  des->errors += 1;
		  return 0;
	    }

	    const NetEConst*rep = dynamic_cast<NetEConst*>(tmp);

	    if (rep == 0) {
		  cerr << get_fileline() << ": error: "
			"Concatenation repeat expression is not constant."
		       << endl;
		  cerr << get_fileline() << ":      : The expression is: "
		       << *tmp << endl;
		  des->errors += 1;
		  return 0;
	    }

	    if (!rep->value().is_defined()) {
		  cerr << get_fileline() << ": error: Concatenation repeat "
		       << "may not be undefined (" << rep->value()
		       << ")." << endl;
		  des->errors += 1;
		  return 0;
	    }

	    if (rep->value().is_negative()) {
		  cerr << get_fileline() << ": error: Concatenation repeat "
		       << "may not be negative (" << rep->value().as_long()
		       << ")." << endl;
		  des->errors += 1;
		  return 0;
	    }

            repeat_count_ = rep->value().as_ulong();

            tested_scope_ = scope;
      }
      expr_width_ *= repeat_count_;
      min_width_   = expr_width_;

      return expr_width_;
}

// Keep track of the concatenation/repeat depth.
static int concat_depth = 0;

/*
 * Return the type of an item of a queue or dynamic array concatenation
 * that is a whole queue or dynamic array variable, or a [a:b] slice of a
 * queue, or nil if the item is not such an array.
 */
static const netdarray_t* concat_array_item_type(Design*des, NetScope*scope,
						 const PExpr*item)
{
      const PEIdent*id = dynamic_cast<const PEIdent*>(item);
      if (id == 0 || id->path().size() == 0)
	    return 0;

      symbol_search_results sr;
      if (!lookup_ident(id, des, scope, sr) || sr.net == 0 ||
	  !sr.path_tail.empty() || sr.net->unpacked_dimensions() != 0)
	    return 0;

      const netdarray_t*type = sr.net->darray_type();
      if (type == 0 || dynamic_cast<const netassoc_t*>(type))
	    return 0;

      const auto&index = id->path().back().index;
      if (index.empty())
	    return type;
      if (index.size() == 1 && sr.net->queue_type() &&
	  index.back().sel == index_component_t::SEL_PART)
	    return type;
      return 0;
}

NetExpr* PEConcat::elaborate_expr(Design*des, NetScope*scope,
				  ivl_type_t ntype, unsigned flags) const
{
      switch (ntype->base_type()) {
	  case IVL_VT_QUEUE:
// FIXME: Does a DARRAY support a zero size?
	  case IVL_VT_DARRAY:
	    if (parms_.size() == 0) {
		  NetENull*tmp = new NetENull;
		  tmp->set_line(*this);
		  return tmp;
	    } else {
		  const netdarray_t*array_type = dynamic_cast<const netdarray_t*> (ntype);
		  ivl_assert(*this, array_type);

		    // IEEE 1800-2017 10.10: the target can not be an
		    // associative array.
		  if (dynamic_cast<const netassoc_t*>(ntype)) {
			cerr << get_fileline() << ": error: An unpacked array "
				"concatenation may not be assigned to an "
				"associative array." << endl;
			des->errors += 1;
			return 0;
		  }

		  ivl_type_t elem_type = array_type->element_type();

		    // IEEE 1800-2017 10.10: an item may itself be an
		    // unpacked array, whose elements are then inserted
		    // in order.
		  vector<bool> array_item (parms_.size(), false);
		  bool has_array_item = false;
		  for (size_t idx = 0 ; idx < parms_.size() ; idx += 1) {
			const netdarray_t*item_type =
			      concat_array_item_type(des, scope, parms_[idx]);
			if (item_type == 0)
			      continue;
			if (!array_type->type_compatible(item_type)) {
			      cerr << parms_[idx]->get_fileline() << ": error: "
				      "an unpacked array item in a queue or "
				      "dynamic array concatenation must have "
				      "the element type of the target." << endl;
			      des->errors += 1;
			      return 0;
			}
			array_item[idx] = true;
			has_array_item = true;
		  }

		  if (has_array_item) {
			switch (elem_type->base_type()) {
			    case IVL_VT_BOOL:
			    case IVL_VT_LOGIC:
			    case IVL_VT_REAL:
			    case IVL_VT_STRING:
			      break;
			    case IVL_VT_CLASS:
			    case IVL_VT_DARRAY:
			    case IVL_VT_QUEUE:
			    case IVL_VT_EVENT:
			      cerr << get_fileline() << ": sorry: an unpacked "
				      "array concatenation with class, nested "
				      "array, queue or event elements is not "
				      "supported yet."
				   << endl;
			      des->errors += 1;
			      return 0;
			    default:
			      cerr << get_fileline() << ": error: unsupported "
				      "element type " << elem_type->base_type()
				   << " in an unpacked array concatenation."
				   << endl;
			      des->errors += 1;
			      return 0;
			}

			NetESFunc*res = new NetESFunc("$ivl_unpacked_concat",
						      array_type, parms_.size());
			res->set_line(*this);
			bool errors = false;
			for (size_t idx = 0 ; idx < parms_.size() ; idx += 1) {
			      NetExpr*tmp;
			      if (array_item[idx]) {
				    tmp = parms_[idx]->elaborate_expr(des, scope,
								      ntype, flags);
			      } else {
				    tmp = elaborate_rval_expr(des, scope, elem_type,
							      parms_[idx],
							      flags & NEED_CONST);
				    if (tmp && is_whole_unpacked_array_expr(tmp)) {
					  cerr << parms_[idx]->get_fileline() << ": error: an "
						  "unpacked array item in a queue or "
						  "dynamic array concatenation is not "
						  "supported yet." << endl;
					  des->errors += 1;
					  delete tmp;
					  tmp = 0;
				    }
				    if (tmp && type_is_vectorable(elem_type->base_type()))
					  tmp = cast_to_width(tmp,
							      elem_type->packed_width(),
							      tmp->has_sign(), *this);
			      }
			      if (tmp == 0) {
				    errors = true;
				    continue;
			      }
			      res->parm(idx, tmp);
			}
			if (errors) {
			      delete res;
			      return 0;
			}
			return res;
		  }

		    // This is going to be an array pattern, so run through the
		    // elements of the expression and elaborate each as if they
		    // are element_type expressions.
		  vector<NetExpr*> elem_exprs (parms_.size());
		  bool elem_errors = false;
		  for (size_t idx = 0 ; idx < parms_.size() ; idx += 1) {
			NetExpr*tmp = parms_[idx]->elaborate_expr(des, scope, elem_type, flags);
			if (tmp && is_whole_unpacked_array_expr(tmp)) {
			      cerr << get_fileline() << ": sorry: an unpacked "
				      "array item in a queue or dynamic array "
				      "concatenation is not supported yet."
				   << endl;
			      des->errors += 1;
			      delete tmp;
			      tmp = 0;
			}
			if (tmp == 0)
			      elem_errors = true;
			elem_exprs[idx] = tmp;
		  }

		  if (elem_errors) {
			for (size_t idx = 0 ; idx < elem_exprs.size() ; idx += 1)
			      delete elem_exprs[idx];
			return 0;
		  }

		  NetEArrayPattern*res = new NetEArrayPattern(array_type, elem_exprs);
		  res->set_line(*this);
		  return res;
	    }
	  default:
	    cerr << get_fileline() << ": internal error: "
		 << "I don't know how to elaborate(ivl_type_t)"
		 << " this expression: " << *this << endl;
	    return 0;
      }
}

NetExpr* PEConcat::elaborate_expr(Design*des, NetScope*scope,
				  unsigned expr_wid, unsigned flags) const
{
      flags &= ~SYS_TASK_ARG; // don't propagate the SYS_TASK_ARG flag

      concat_depth += 1;

      if (debug_elaborate) {
	    cerr << get_fileline() << ": debug: Elaborate expr=" << *this
		 << ", expr_wid=" << expr_wid << endl;
      }

      if (repeat_count_ == 0 && concat_depth < 2) {
            cerr << get_fileline() << ": error: Concatenation repeat "
                 << "may not be zero in this context." << endl;
            des->errors += 1;
            concat_depth -= 1;
            return 0;
      }

      unsigned wid_sum = 0;
      unsigned parm_cnt = 0;
      unsigned parm_errors = 0;
      std::vector<NetExpr*> parms(parms_.size());

	/* Elaborate all the parameters and attach them to the concat node. */
      for (unsigned idx = 0 ;  idx < parms_.size() ;  idx += 1) {
	    if (parms_[idx] == 0) {
		  cerr << get_fileline() << ": error: Missing expression "
		       << (idx+1) << " of concatenation list." << endl;
		  des->errors += 1;
		  continue;
	    }

	    ivl_assert(*this, parms_[idx]);
            unsigned wid = parms_[idx]->expr_width();
	    NetExpr*ex = parms_[idx]->elaborate_expr(des, scope, wid, flags);
	    if (ex == 0) continue;

	    ex->set_line(*parms_[idx]);

	    if (is_whole_unpacked_array_expr(ex)) {
		  cerr << ex->get_fileline() << ": error: an unpacked array "
			  "cannot be used as a concatenation operand." << endl;
		  cerr << ex->get_fileline() << ":      : use an element, "
			  ".size(), or a reduction method to get a scalar value."
		       << endl;
		  des->errors += 1;
		  parm_errors += 1;
		  delete ex;
		  continue;
	    }

            eval_expr(ex, -1);

	    if (ex->expr_type() == IVL_VT_REAL) {
		  cerr << ex->get_fileline() << ": error: "
		       << "Concatenation operand can not be real: "
		       << *parms_[idx] << endl;
		  des->errors += 1;
                  parm_errors += 1;
		  continue;
	    }

	    if (width_modes_[idx] != SIZED) {
		  cerr << ex->get_fileline() << ": error: "
		       << "Concatenation operand \"" << *parms_[idx]
		       << "\" has indefinite width." << endl;
		  des->errors += 1;
                  parm_errors += 1;
		  continue;
	    }

	      /* We are going to ignore zero width constants. */
	    if ((ex->expr_width() == 0) && dynamic_cast<NetEConst*>(ex)) {
		  parms[idx] = 0;
	    } else {
		  parms[idx] = ex;
		  parm_cnt += 1;
	    }
	    wid_sum += ex->expr_width();
      }
      if (parm_errors) {
	    concat_depth -= 1;
	    return 0;
      }

	/* Make the empty concat expression. */
      NetEConcat*cncat = new NetEConcat(parm_cnt, repeat_count_, expr_type_);
      cncat->set_line(*this);

	/* Remove any zero width constants. */
      unsigned off = 0;
      for (unsigned idx = 0 ;  idx < parm_cnt ;  idx += 1) {
	    while (parms[off+idx] == 0) off += 1;
	    cncat->set(idx, parms[off+idx]);
      }

      if (wid_sum == 0 && expr_type_ != IVL_VT_STRING) {
	    cerr << get_fileline() << ": error: Concatenation/replication "
	         << "may not have zero width in this context." << endl;
	    des->errors += 1;
	    concat_depth -= 1;
	    delete cncat;
	    return 0;
      }

      NetExpr*tmp = pad_to_width(cncat, expr_wid, signed_flag_, *this);

      concat_depth -= 1;
      return tmp;
}

/*
 * Evaluate the constant parts of a select of a concatenation: the bounds
 * of a part-select or the width of an indexed part-select.
 */
bool PEConcatSelect::calculate_select_(Design*des, NetScope*scope)
{
      part_lsb_ = 0;
      select_wid_ = 1;

      auto eval_const = [&](PExpr*expr, long&value) -> bool {
	    NetExpr*tmp = elab_and_eval(des, scope, expr, -1, true);
	    bool rc = tmp && eval_as_long(value, tmp);
	    delete tmp;
	    if (!rc) {
		  cerr << get_fileline() << ": error: The "
		       << (sel_.sel == index_component_t::SEL_PART ?
			   "bounds of a part-select" :
			   "width of an indexed part-select")
		       << " of a concatenation must be constant: "
		       << *expr << endl;
		  des->errors += 1;
	    }
	    return rc;
      };

      switch (sel_.sel) {
	  case index_component_t::SEL_BIT:
	    return true;

	  case index_component_t::SEL_PART: {
		long msb, lsb;
		if (!eval_const(sel_.msb, msb) || !eval_const(sel_.lsb, lsb))
		      return false;
		if (msb < lsb) {
		      cerr << get_fileline() << ": error: Part-select ["
			   << msb << ":" << lsb << "] of a concatenation "
			   << "is reversed; a concatenation is indexed ["
			   << (long)concat_->expr_width() - 1 << ":0]." << endl;
		      des->errors += 1;
		      return false;
		}
		part_lsb_ = lsb;
		select_wid_ = msb - lsb + 1;
		return true;
	  }

	  case index_component_t::SEL_IDX_UP:
	  case index_component_t::SEL_IDX_DO: {
		long wid;
		if (!eval_const(sel_.lsb, wid))
		      return false;
		if (wid <= 0) {
		      cerr << get_fileline() << ": error: The width of an "
			   << "indexed part-select of a concatenation must be "
			   << "positive (" << wid << ")." << endl;
		      des->errors += 1;
		      return false;
		}
		select_wid_ = wid;
		return true;
	  }

	  default:
	    ivl_assert(*this, 0);
	    return false;
      }
}

unsigned PEConcatSelect::test_width(Design*des, NetScope*scope, width_mode_t&)
{
      width_mode_t concat_mode = SIZED;
      concat_->test_width(des, scope, concat_mode);

      if (scope != tested_scope_) {
	    select_ok_ = calculate_select_(des, scope);
	    tested_scope_ = scope;
      }

      expr_type_   = IVL_VT_LOGIC;
      expr_width_  = select_wid_;
      min_width_   = expr_width_;
      signed_flag_ = false;

      return expr_width_;
}

NetExpr* PEConcatSelect::elaborate_expr(Design*des, NetScope*scope,
					unsigned expr_wid, unsigned flags) const
{
      flags &= ~SYS_TASK_ARG; // don't propagate the SYS_TASK_ARG flag

      if (!select_ok_)
	    return nullptr;

      if (concat_->expr_type() == IVL_VT_STRING) {
	    cerr << get_fileline() << ": sorry: Selecting from a string "
		 << "concatenation is not supported." << endl;
	    des->errors += 1;
	    return nullptr;
      }

      unsigned concat_wid = concat_->expr_width();
      NetExpr*concat = concat_->elaborate_expr(des, scope, concat_wid, flags);
      if (!concat)
	    return nullptr;

	// Get the index of the lowest selected bit of the [W-1:0] concatenation.
      NetExpr*base;
      if (sel_.sel == index_component_t::SEL_PART) {
	    base = make_const_val_s(part_lsb_);
	    base->set_line(*this);
      } else {
	    bool need_const = NEED_CONST & flags;
	    base = elab_and_eval(des, scope, sel_.msb, -1, need_const);
	    if (!base) {
		  delete concat;
		  return nullptr;
	    }
	    if (base->expr_type() == IVL_VT_REAL) {
		  cerr << get_fileline() << ": error: A select index of a "
		       << "concatenation can not be real: " << *sel_.msb
		       << endl;
		  des->errors += 1;
		  delete base;
		  delete concat;
		  return nullptr;
	    }
	    bool is_up = sel_.sel != index_component_t::SEL_IDX_DO;
	    base = normalize_variable_base(base, concat_wid - 1, 0,
					   select_wid_, is_up);
	    eval_expr(base);
      }

      if (const NetEConst*base_c = dynamic_cast<const NetEConst*>(base)) {
	    bool defined = base_c->value().is_defined();
	    long lsb = defined ? base_c->value().as_long() : 0;
	    long msb = lsb + (long)select_wid_ - 1;
	    if (!defined || lsb < 0 || msb >= (long)concat_wid) {
		  if (defined)
			cerr << get_fileline() << ": warning: Select [" << msb
			     << ":" << lsb << "] of a concatenation is out of "
			     << "bounds [" << (long)concat_wid - 1 << ":0]."
			     << endl;
		  else
			cerr << get_fileline() << ": warning: Undefined index "
			     << "in a select of a concatenation." << endl;
	    }
	    if (!defined) {
		  delete base;
		  delete concat;
		  NetEConst*res = make_const_x(select_wid_);
		  res->set_line(*this);
		  return pad_to_width(res, expr_wid, false, *this);
	    }
      }

      NetESelect*sel = new NetESelect(concat, base, select_wid_);
      sel->set_line(*this);
      NetExpr*res = sel;
      eval_expr(res);
      return pad_to_width(res, expr_wid, false, *this);
}

/*
 * A streaming concatenation is as wide as its operands together and is
 * unsigned.
 */
unsigned PEStreamingConcat::test_width(Design*des, NetScope*scope,
				       width_mode_t&)
{
      expr_width_ = 0;
      for (PExpr*parm : parms_) {
	    width_mode_t mode = SIZED;
	    expr_width_ += parm->test_width(des, scope, mode);
      }

      expr_type_   = IVL_VT_LOGIC;
      min_width_   = expr_width_;
      signed_flag_ = false;

      return expr_width_;
}

/*
 * Elaborate the slice size. It is the width of a type, or a constant
 * expression that is greater than zero.
 */
bool PEStreamingConcat::elaborate_slice_size_(Design*des, NetScope*scope,
					      unsigned long&size) const
{
      if (slice_->test_type(des, scope)) {
	    ivl_type_t type = slice_->elaborate_type(des, scope);
	    if (!type)
		  return false;

	    if (!type->packed() || type->packed_width() <= 0) {
		  cerr << get_fileline() << ": sorry: The slice size of a "
		       << "streaming concatenation can only be given by a "
		       << "packed type." << endl;
		  des->errors += 1;
		  return false;
	    }

	    size = type->packed_width();
	    return true;
      }

      NetExpr*tmp = elab_and_eval(des, scope, slice_.get(), -1, true);
      const NetEConst*value = dynamic_cast<NetEConst*>(tmp);
      bool flag = value && value->value().is_defined() &&
		  !value->value().is_negative() && !value->value().is_zero();
      if (flag)
	    size = value->value().as_ulong();
      delete tmp;

      if (!flag) {
	    cerr << get_fileline() << ": error: The slice size of a "
		 << "streaming concatenation must be a constant that is "
		 << "greater than zero." << endl;
	    des->errors += 1;
      }

      return flag;
}

/*
 * Check for an operand that is a whole unpacked array. These have the
 * base type of their elements, so the expression type does not tell.
 */
static bool stream_operand_is_uarray(Design*des, NetScope*scope,
				     const PExpr*parm)
{
      const PEIdent*ident = dynamic_cast<const PEIdent*>(parm);
      if (!ident)
	    return false;

      symbol_search_results sr;
      if (!symbol_search(ident, des, scope, ident->path(),
			 ident->lexical_pos(), &sr))
	    return false;

      return sr.net && sr.path_tail.empty() &&
	     sr.net->unpacked_dimensions() > sr.path_head.back().index.size();
}

/*
 * Only data with a fixed number of bits can be streamed so far. Give the
 * name of the other kinds of data for the messages.
 */
static const char* stream_unsupported_kind(ivl_variable_type_t type)
{
      switch (type) {
	  case IVL_VT_STRING:
	    return "strings";
	  case IVL_VT_DARRAY:
	    return "dynamic arrays";
	  case IVL_VT_QUEUE:
	    return "queues";
	  case IVL_VT_CLASS:
	    return "class objects";
	  default:
	    return nullptr;
      }
}

NetExpr* PEStreamingConcat::elaborate_operand_(Design*des, NetScope*scope,
					       PExpr*parm,
					       unsigned flags) const
{
      if (auto stream = dynamic_cast<const PEStreamingConcat*>(parm))
	    return stream->elaborate_stream_(des, scope, flags);

      width_mode_t mode = SIZED;
      unsigned wid = parm->test_width(des, scope, mode);

      if (parm->expr_type() == IVL_VT_REAL) {
	    cerr << parm->get_fileline() << ": error: Streaming "
		 << "concatenation operand can not be real: " << *parm
		 << endl;
	    des->errors += 1;
	    return nullptr;
      }

      const char*kind = stream_unsupported_kind(parm->expr_type());
      if (!kind && stream_operand_is_uarray(des, scope, parm))
	    kind = "unpacked arrays";
      if (kind) {
	    cerr << parm->get_fileline() << ": sorry: Streaming "
		 << "concatenation of " << kind << " is not supported: "
		 << *parm << endl;
	    des->errors += 1;
	    return nullptr;
      }

      NetExpr*expr = parm->elaborate_expr(des, scope, wid, flags);
      if (!expr)
	    return nullptr;

      eval_expr(expr, -1);

      if (mode != SIZED) {
	    cerr << parm->get_fileline() << ": error: Streaming "
		 << "concatenation operand \"" << *parm
		 << "\" has indefinite width." << endl;
	    des->errors += 1;
	    delete expr;
	    return nullptr;
      }

      return expr;
}

/*
 * An item of a stream that is split between slices is copied for each of
 * its parts, so evaluating it again must give the same value and must
 * not do anything else.
 */
static bool stream_item_is_plain(const NetExpr*item)
{
      if (dynamic_cast<const NetEConst*>(item))
	    return true;
      if (auto sig = dynamic_cast<const NetESignal*>(item)) {
	    const NetExpr*word = sig->word_index();
	    return !word || stream_item_is_plain(word);
      }
      if (auto prop = dynamic_cast<const NetEProperty*>(item))
	    return !prop->get_index();

      return false;
}

/*
 * Add an operand to the list of items that make up a stream. A
 * concatenation gives its operands one by one, so that slicing the stream
 * gets down to the operands that it has to select from. A replication
 * copies its operands for each repeat, so it only does that if they are
 * plain. Otherwise it stays one item.
 */
static void stream_add_item(vector<NetExpr*>&items, NetExpr*expr)
{
      NetEConcat*cat = dynamic_cast<NetEConcat*>(expr);
      if (!cat) {
	    items.push_back(expr);
	    return;
      }

      bool split = cat->repeat() > 0;
      if (cat->repeat() > 1) {
	    for (unsigned idx = 0 ; idx < cat->nparms() ; idx += 1) {
		  if (!stream_item_is_plain(cat->parm(idx)))
			split = false;
	    }
      }

      if (!split) {
	    items.push_back(cat);
	    return;
      }

	// The copies all look the same, so the originals can go last.
      for (unsigned rep = 1 ; rep < cat->repeat() ; rep += 1) {
	    for (unsigned idx = 0 ; idx < cat->nparms() ; idx += 1)
		  items.push_back(cat->parm(idx)->dup_expr());
      }
      for (unsigned idx = 0 ; idx < cat->nparms() ; idx += 1)
	    stream_add_item(items, cat->take_parm(idx));
      delete cat;
}

/*
 * Make the part select [base +: wid] of an item of a stream. This is only
 * done for variables, nets, class properties and constants, and for
 * constant part selects of these. Return nullptr for anything else.
 */
static NetExpr* stream_select_item(const NetExpr*item, long base,
				   unsigned long wid)
{
      const NetExpr*sub = item;
      if (auto sel = dynamic_cast<const NetESelect*>(item)) {
	    auto sel_base = dynamic_cast<const NetEConst*>(sel->select());
	    if (!sel_base || !sel_base->value().is_defined() ||
		sel->select_type() != IVL_SEL_OTHER)
		  return nullptr;

	    base += sel_base->value().as_long();
	    sub = sel->sub_expr();
      }

      if (!type_is_vectorable(sub->expr_type()) || !stream_item_is_plain(sub))
	    return nullptr;

      NetExpr*res = new NetESelect(sub->dup_expr(),
				   new NetEConst(verinum(base)), wid);
      res->set_line(*item);
      eval_expr(res, -1);
      return res;
}

/*
 * Reverse the order of the slices of a stream. The items are the operands
 * of the stream, most significant first. The slices are cut starting at
 * the least significant bit of the stream, so if the slice size does not
 * divide the width of the stream then the last, most significant slice
 * is the short one. An item that crosses the border of a slice is split
 * into part selects, one for each slice that it is in. That makes as
 * many selects as there are bits when the bits of a vector are reversed.
 */
bool PEStreamingConcat::reverse_slices_(Design*des, vector<NetExpr*>&items,
					unsigned long width,
					unsigned long size) const
{
      enum state_t { UNUSED, MOVED, FAILED };
      vector<state_t> state (items.size(), UNUSED);
      vector<NetExpr*> res;
      bool flag = true;

      for (unsigned long lsb = 0 ; lsb < width ; lsb += size) {
	    unsigned long msb = min(lsb + size, width);

	      // Collect the bits [lsb, msb) of the stream.
	    unsigned long item_lsb = width;
	    for (size_t idx = 0 ; idx < items.size() ; idx += 1) {
		  unsigned long item_wid = items[idx]->expr_width();
		  item_lsb -= item_wid;

		  unsigned long part_lsb = max(lsb, item_lsb);
		  unsigned long part_msb = min(msb, item_lsb + item_wid);
		  if (part_lsb >= part_msb || state[idx] == FAILED)
			continue;

		  if (part_msb - part_lsb == item_wid) {
			res.push_back(items[idx]);
			state[idx] = MOVED;
			continue;
		  }

		  NetExpr*part = stream_select_item(items[idx],
						    part_lsb - item_lsb,
						    part_msb - part_lsb);
		  if (part) {
			res.push_back(part);
			continue;
		  }

		  cerr << get_fileline() << ": sorry: The operand "
		       << *items[idx] << " of this streaming concatenation "
		       << "is split between slices. That is only supported "
		       << "for variables, nets, class properties, constants "
		       << "and constant part selects of them." << endl;
		  des->errors += 1;
		  state[idx] = FAILED;
		  flag = false;
	    }
      }

      for (size_t idx = 0 ; idx < items.size() ; idx += 1) {
	    if (state[idx] != MOVED)
		  delete items[idx];
      }
      items.swap(res);

      return flag;
}

NetExpr* PEStreamingConcat::elaborate_stream_(Design*des, NetScope*scope,
					      unsigned flags) const
{
      flags &= ~SYS_TASK_ARG; // don't propagate the SYS_TASK_ARG flag

      bool flag = true;

	// The slice size is checked even if >> does not use it.
      unsigned long size = 1;
      if (slice_ && !elaborate_slice_size_(des, scope, size))
	    flag = false;

	// Pack the operands left to right into the stream.
      vector<NetExpr*> items;
      unsigned long width = 0;
      for (PExpr*parm : parms_) {
	    NetExpr*expr = elaborate_operand_(des, scope, parm, flags);
	    if (!expr) {
		  flag = false;
		  continue;
	    }

	    width += expr->expr_width();
	    if (reverse_)
		  stream_add_item(items, expr);
	    else
		  items.push_back(expr);
      }

      if (flag) {
	    unsigned long sum = 0;
	    for (const NetExpr*item : items)
		  sum += item->expr_width();
	    ivl_assert(*this, sum == width);
      }

      if (flag && reverse_ && size < width)
	    flag = reverse_slices_(des, items, width, size);

      if (!flag) {
	    for (NetExpr*item : items)
		  delete item;
	    return nullptr;
      }

      NetEConcat*res = new NetEConcat(items.size(), 1, IVL_VT_LOGIC);
      for (size_t idx = 0 ; idx < items.size() ; idx += 1)
	    res->set(idx, items[idx]);
      res->set_line(*this);
      ivl_assert(*this, res->expr_width() == width);

      return res;
}

/*
 * The target of an assignment can not be narrower than the stream. If it
 * is wider, then the stream is left aligned and zero filled on the right,
 * which is not what other expressions do.
 */
NetExpr* PEStreamingConcat::elaborate_rval(Design*des, NetScope*scope,
					   unsigned lv_width,
					   unsigned flags) const
{
      NetExpr*res = elaborate_stream_(des, scope, flags);
      if (!res)
	    return nullptr;

      unsigned width = res->expr_width();
      if (width > lv_width) {
	    cerr << get_fileline() << ": error: The streaming concatenation "
		 << "has " << width << " bits, which is more than the "
		 << lv_width << " bits of the target." << endl;
	    des->errors += 1;
	    delete res;
	    return nullptr;
      }

      if (width < lv_width) {
	    NetEConcat*pad = new NetEConcat(2, 1, IVL_VT_LOGIC);
	    pad->set(0, res);
	    pad->set(1, make_const_0(lv_width - width));
	    pad->set_line(*this);
	    res = pad;
      }

      return res;
}

/*
 * A cast keeps all the bits of the stream and adds none, so the type has
 * to be as wide as the stream.
 */
NetExpr* PEStreamingConcat::elaborate_cast(Design*des, NetScope*scope,
					   ivl_type_t type,
					   unsigned flags) const
{
      if (!type->packed())
	    return elaborate_expr(des, scope, type, flags);

      NetExpr*res = elaborate_stream_(des, scope, flags);
      if (!res)
	    return nullptr;

      if (res->expr_width() != (unsigned long)type->packed_width()) {
	    cerr << get_fileline() << ": error: The streaming concatenation "
		 << "has " << res->expr_width() << " bits and can not be "
		 << "cast to a type that has " << type->packed_width()
		 << " bits." << endl;
	    des->errors += 1;
	    delete res;
	    return nullptr;
      }

      return res;
}

/*
 * The stream is the source of an assignment to a target of the given type.
 */
NetExpr* PEStreamingConcat::elaborate_expr(Design*des, NetScope*scope,
					   ivl_type_t type,
					   unsigned flags) const
{
      if (type->packed() && type->packed_width() > 0)
	    return elaborate_rval(des, scope, type->packed_width(), flags);

      const char*kind = stream_unsupported_kind(type->base_type());
      if (dynamic_cast<const netuarray_t*>(type))
	    kind = "unpacked arrays";
      if (!kind)
	    return elaborate_expr(des, scope, 0U, flags);

      cerr << get_fileline() << ": sorry: Streaming concatenation to "
	   << kind << " is not supported." << endl;
      des->errors += 1;
      return nullptr;
}

/*
 * This is how other expressions elaborate their operands, and a streaming
 * concatenation can not be one of those. It also gets here if it is used
 * as a self-determined expression.
 */
NetExpr* PEStreamingConcat::elaborate_expr(Design*des, NetScope*,
					   unsigned, unsigned) const
{
      cerr << get_fileline() << ": sorry: A streaming concatenation is "
	   << "only supported as the source of an assignment to a packed "
	   << "type, as the operand of a cast to a packed type and inside "
	   << "another streaming concatenation." << endl;
      des->errors += 1;
      return nullptr;
}

/*
 * Floating point literals are not vectorable. It's not particularly
 * clear what to do about an actual width to return, but whatever the
 * width, it is unsigned.
 *
 * Absent any better idea, we call all real valued results a width of 1.
 */
unsigned PEFNumber::test_width(Design*, NetScope*, width_mode_t&)
{
      expr_type_   = IVL_VT_REAL;
      expr_width_  = 1;
      min_width_   = 1;
      signed_flag_ = true;

      return expr_width_;
}

NetExpr* PEFNumber::elaborate_expr(Design*, NetScope*, ivl_type_t, unsigned) const
{
      NetECReal*tmp = new NetECReal(*value_);
      tmp->set_line(*this);
      return tmp;
}

NetExpr* PEFNumber::elaborate_expr(Design*, NetScope*, unsigned, unsigned) const
{
      NetECReal*tmp = new NetECReal(*value_);
      tmp->set_line(*this);
      return tmp;
}

bool PEIdent::calculate_packed_indices_(Design*des, NetScope*scope, const NetNet*net,
					list<long>&prefix_indices) const
{
      unsigned dimensions = net->unpacked_dimensions() + net->packed_dimensions();
      switch (net->data_type()) {
	  case IVL_VT_STRING:
	  case IVL_VT_DARRAY:
	  case IVL_VT_QUEUE:
	    dimensions += 1;
	  default:
	    break;
      }
      if (path_.back().index.size() > dimensions) {
	    cerr << get_fileline() << ": error: the number of indices ("
		 << path_.back().index.size()
		 << ") is greater than the number of dimensions ("
		 << dimensions
		 << ")." << endl;
	    des->errors += 1;
	    return false;
      }

      list<index_component_t> index;
      index = path_.back().index;
      ivl_assert(*this, index.size() >= net->unpacked_dimensions());
      for (size_t idx = 0 ; idx < net->unpacked_dimensions() ; idx += 1)
	    index.pop_front();

      return evaluate_index_prefix(des, scope, prefix_indices, index);
}


bool PEIdent::calculate_bits_(Design*des, NetScope*scope,
			      long&msb, bool&defined) const
{
      defined = true;
      const name_component_t&name_tail = path_.back();
      ivl_assert(*this, !name_tail.index.empty());

      const index_component_t&index_tail = name_tail.index.back();
      ivl_assert(*this, index_tail.sel == index_component_t::SEL_BIT);
      ivl_assert(*this, index_tail.msb && !index_tail.lsb);

	/* This handles bit selects. In this case, there in one
	   bit select expressions which must be constant. */

      NetExpr*msb_ex = elab_and_eval(des, scope, index_tail.msb, -1, true);
      const NetEConst*msb_c = dynamic_cast<NetEConst*>(msb_ex);
      if (msb_c == 0) {
	    cerr << index_tail.msb->get_fileline() << ": error: "
	            "Bit select expressions must be a constant integral value."
	         << endl;
	    cerr << index_tail.msb->get_fileline() << ":      : "
	            "This expression violates that rule: "
	         << *index_tail.msb << endl;
	    des->errors += 1;
              /* Attempt to recover from error. */
            msb = 0;
      } else {
	    if (! msb_c->value().is_defined())
		  defined = false;
            msb = msb_c->value().as_long();
      }

      delete msb_ex;
      return true;
}

/*
 * Given that the msb_ and lsb_ are part select expressions, this
 * function calculates their values. Note that this method does *not*
 * convert the values to canonical form.
 */
void PEIdent::calculate_parts_(Design*des, NetScope*scope,
			       long&msb, long&lsb, bool&defined) const
{
      defined = true;
      const name_component_t&name_tail = path_.back();
      ivl_assert(*this, !name_tail.index.empty());

      const index_component_t&index_tail = name_tail.index.back();
      ivl_assert(*this, index_tail.sel == index_component_t::SEL_PART);
      ivl_assert(*this, index_tail.msb && index_tail.lsb);

	/* This handles part selects. In this case, there are
	   two bit select expressions, and both must be
	   constant. Evaluate them and pass the results back to
	   the caller. */
      NetExpr*lsb_ex = elab_and_eval(des, scope, index_tail.lsb, -1, true);
      const NetEConst*lsb_c = dynamic_cast<NetEConst*>(lsb_ex);
      if (lsb_c == 0) {
	    cerr << index_tail.lsb->get_fileline() << ": error: "
	            "Part select expressions must be constant integral values."
	         << endl;
	    cerr << index_tail.lsb->get_fileline() << ":      : "
	            "The lsb expression violates that rule: "
	         << *index_tail.lsb << endl;
	    des->errors += 1;
              /* Attempt to recover from error. */
            lsb = 0;
      } else {
	    if (! lsb_c->value().is_defined())
		  defined = false;
            lsb = lsb_c->value().as_long();
      }

      NetExpr*msb_ex = elab_and_eval(des, scope, index_tail.msb, -1, true);
      const NetEConst*msb_c = dynamic_cast<NetEConst*>(msb_ex);
      if (msb_c == 0) {
	    cerr << index_tail.msb->get_fileline() << ": error: "
	            "Part select expressions must be constant integral values."
	         << endl;
	    cerr << index_tail.msb->get_fileline() << ":      : "
	            "The msb expression violates that rule: "
	         << *index_tail.msb << endl;
	    des->errors += 1;
              /* Attempt to recover from error. */
            msb = lsb;
      } else {
	    if (! msb_c->value().is_defined())
		  defined = false;
            msb = msb_c->value().as_long();
      }

      delete msb_ex;
      delete lsb_ex;
}

bool PEIdent::calculate_up_do_width_(Design*des, NetScope*scope,
				     unsigned long&wid) const
{
      const name_component_t&name_tail = path_.back();
      ivl_assert(*this, !name_tail.index.empty());

      const index_component_t&index_tail = name_tail.index.back();
      ivl_assert(*this, index_tail.lsb && index_tail.msb);

      bool flag = true;

	/* Calculate the width expression (in the lsb_ position)
	   first. If the expression is not constant, error but guess 1
	   so we can keep going and find more errors. */
      NetExpr*wid_ex = elab_and_eval(des, scope, index_tail.lsb, -1, true);
      const NetEConst*wid_c = dynamic_cast<NetEConst*>(wid_ex);

      wid = wid_c ? wid_c->value().as_ulong() : 0;
      if (wid == 0) {
	    cerr << index_tail.lsb->get_fileline() << ": error: "
		  "Indexed part select width must be an integral constants greater than zero."
		 << endl;
	    cerr << index_tail.lsb->get_fileline() << ":      : "
		  "This width expression violates that rule: "
		 << *index_tail.lsb << endl;
	    des->errors += 1;
	    flag = false;
	    wid = 1;
      }
      delete wid_ex;

      return flag;
}

/*
 * When we know that this is an indexed part select (up or down) this
 * method calculates the up/down base, as far at it can be calculated.
 */
NetExpr* PEIdent::calculate_up_do_base_(Design*des, NetScope*scope,
                                        bool need_const) const
{
      const name_component_t&name_tail = path_.back();
      ivl_assert(*this, !name_tail.index.empty());

      const index_component_t&index_tail = name_tail.index.back();
      ivl_assert(*this, index_tail.lsb != 0);
      ivl_assert(*this, index_tail.msb != 0);

      NetExpr*tmp = elab_and_eval(des, scope, index_tail.msb, -1, need_const);
      return tmp;
}

unsigned PEIdent::test_width_parameter_(const NetExpr *par, width_mode_t&mode)
{
      expr_type_   = par->expr_type();
      expr_width_  = par->expr_width();
      min_width_   = expr_width_;
      signed_flag_ = par->has_sign();

      if (!par->has_width() && (mode < LOSSLESS))
	    mode = LOSSLESS;

      return expr_width_;
}

ivl_type_t PEIdent::resolve_type_(Design *des, const symbol_search_results &sr,
				  unsigned int &index_depth) const
{
      ivl_type_t type;
      if (sr.net && sr.net->unpacked_dimensions())
	    type = sr.net->array_type();
      else
	    type = sr.type;

      auto cpath = sr.path_tail.cbegin();

      ivl_assert(*this, !sr.path_head.empty());

      // Start with processing the indices of the path head
      auto indices = &sr.path_head.back().index;

      while (type) {
	    auto index = indices->cbegin();
	    index_depth = indices->size();

	    // First process all indices
	    while (index_depth) {
		  if (type == &netstring_t::type_string) {
			index++;
			index_depth--;
			type = &netvector_t::atom2u8;
		  } else if (auto array = dynamic_cast<const netsarray_t*>(type)) {
			auto array_size = array->static_dimensions().size();

			// Not enough indices to consume the array
			if (index_depth < array_size)
			      return type;

			// A part select of a packed array selects bits, not
			// an element
			auto last = std::next(index, array_size - 1);
			if (dynamic_cast<const netparray_t*>(array)
			    && last->sel != index_component_t::SEL_BIT)
			      return type;

			index_depth -= array_size;
			while (array_size--)
			      index++;

			type = array->element_type();
		  } else if (auto darray = dynamic_cast<const netdarray_t*>(type)) {
			index++;
			index_depth--;
			type = darray->element_type();
		  } else {
			return type;
		  }
	    }

	    if (cpath == sr.path_tail.cend())
		  return type;

	    // Next look up the next path element based on name

	    const auto &name = cpath->name;

	    if (const netuarray_t*utype = fixed_array_method_receiver(sr)) {
		  type = utype->element_type();
	    } else if (auto class_type = dynamic_cast<const netclass_t*>(type)) {
		  // If the type is an object, the next path member may be a
		  // class property.
		  ivl_type_t par_type;
		  if (class_type->get_parameter(des, name, par_type)) {
			type = par_type;
		  } else {
			int pidx = class_type->property_idx_from_name(name);
			if (pidx < 0)
			      return nullptr;

			type = class_type->get_prop_type(pidx);
		  }
	    } else if (auto struct_type = dynamic_cast<const netstruct_t*>(type)) {
		  // If this net is a struct, the next path element may be a
		  // struct member. If it is, then we know the type of this
		  // identifier by knowing the type of the member.
		  if (debug_elaborate) {
			cerr << get_fileline() << ": debug: PEIdent::test_width: "
			     << "Element is a struct, "
			     << "checking width of member " << name << endl;
		  }

		  unsigned long unused;
		  auto mem = struct_type->packed_member(name, unused);
		  if (!mem)
			return nullptr;

		  type = mem->net_type;
	    } else if (auto queue = dynamic_cast<const netqueue_t*>(type)) {
		  if (name == "size")
			type = &netvector_t::atom2s32;
		  else if (name == "pop_back" || name == "pop_front")
			type = queue->element_type();
		  else
			return nullptr;
	    } else if (dynamic_cast<const netdarray_t*>(type)) {
		  if (name == "size" ||
		      (dynamic_cast<const netassoc_t*>(type) && name == "num"))
			type = &netvector_t::atom2s32;
		  else
			return nullptr;
	    } else if (auto vif = dynamic_cast<const netvirtual_interface_t*>(type)) {
		  // The next path member is a member of the interface.
		  const NetNet*member = vif->instance()
			? vif->instance()->find_signal(name) : nullptr;
		  if (!member)
			return nullptr;

		  type = member->net_type();
	    } else if (auto netenum = dynamic_cast<const netenum_t*>(type)) {
		  if (name == "num")
			type = &netvector_t::atom2s32;
		  else if ((name == "first") || (name == "last") ||
			   (name == "next") || (name == "prev"))
			type = netenum;
		  else
			return nullptr;
	    } else {
		  // Type has no members, properties or functions. Path is
		  // invalid.
		  return nullptr;
	    }

	    indices = &cpath->index;
	    cpath++;
      }

      return type;
}

bool PEIdent::find_type_(Design *des, NetScope *scope,
			 struct symbol_search_results &search_results,
			 bool strict_declaration_order) const
{
      unsigned int flags = SYMBOL_SEARCH_NO_SIGNAL_ELABORATION;
      if (strict_declaration_order) {
	    flags |= SYMBOL_SEARCH_STRICT_DECLARATION_ORDER;
      }

      return symbol_search(this, des, scope, path_, lexical_pos(),
			   &search_results, flags)
	    && search_results.type_def;
}

bool PEIdent::names_class_declaration(Design *des, NetScope *scope) const
{
      symbol_search_results search_results;
      if (!find_type_(des, scope, search_results, true))
	    return false;
      return dynamic_cast<const class_type_t*>(
		  search_results.type_def->get_data_type()) != nullptr;
}

bool PEIdent::test_type(Design *des, NetScope *scope)
{
      if (type_lookup_.valid && type_lookup_.lookup_scope == scope)
	    return type_lookup_.type_def != nullptr;

      symbol_search_results search_results;
      find_type_(des, scope, search_results, false);

      type_lookup_.lookup_scope = scope;
      type_lookup_.declaration_scope = search_results.scope;
      type_lookup_.type_def = search_results.type_def;
      type_lookup_.valid = true;

      return type_lookup_.type_def != nullptr;
}

static bool elaborate_type_dimensions(Design *des, NetScope *scope,
		const std::list<index_component_t> &indices,
		netranges_t &dimensions)
{
      dimensions.reserve(indices.size());
      bool dimensions_ok = true;

      for (const auto &index : indices) {
	    PExpr *range_msb = index.msb;
	    PExpr *range_lsb = nullptr;

	    switch (index.sel) {
		case index_component_t::SEL_BIT:
		  break;
		case index_component_t::SEL_PART:
		  range_lsb = index.lsb;
		  break;
		case index_component_t::SEL_NONE:
		  cerr << index.get_fileline() << ": error: "
		       << "An unsized dimension is not allowed here." << endl;
		  des->errors++;
		  dimensions_ok = false;
		  continue;
		case index_component_t::SEL_BIT_LAST:
		case index_component_t::SEL_QUEUE_BOUND:
		  cerr << index.get_fileline() << ": error: "
		       << "A queue dimension is not allowed here." << endl;
		  des->errors++;
		  dimensions_ok = false;
		  continue;
		case index_component_t::SEL_IDX_UP:
		case index_component_t::SEL_IDX_DO:
		  cerr << index.get_fileline() << ": error: "
		       << "An indexed part select is not allowed in a dimension."
		       << endl;
		  des->errors++;
		  dimensions_ok = false;
		  continue;
	    }

	    long range_msb_value = 0;
	    long range_lsb_value = 0;
	    pform_range_t range(range_msb, range_lsb);
	    dimensions_ok &= evaluate_range(des, scope, &index, range,
				    range_msb_value, range_lsb_value);
	    dimensions.emplace_back(range_msb_value, range_lsb_value);
      }

      return dimensions_ok;
}

ivl_type_t PEIdent::elaborate_type(
		Design *des, NetScope *scope,
		type_elaboration_context_t context) const
{
      symbol_search_results search_results;
      NetScope *declaration_scope;
      typedef_t *type_def;
      const bool strict_declaration_order =
	    context == type_elaboration_context_t::REQUIRED_TYPE;

      if (!strict_declaration_order && type_lookup_.valid &&
	  type_lookup_.lookup_scope == scope) {
	    declaration_scope = type_lookup_.declaration_scope;
	    type_def = type_lookup_.type_def;
      } else {
	    if (!find_type_(des, scope, search_results,
			    strict_declaration_order)) {
		  if (strict_declaration_order) {
			cerr << get_fileline() << ": error: `" << *this
			     << "` is not a type." << endl;
			des->errors += 1;
		  }
		  return nullptr;
	    }
	    declaration_scope = search_results.scope;
	    type_def = search_results.type_def;
      }

      if (!type_def)
	    return nullptr;

      // Recognize types at the end of hierarchical paths during lookup so
      // they are not mistaken for values, but reject the hierarchical type
      // reference during elaboration.
      if (path_.name.size() != 1) {
	    cerr << get_fileline() << ": error: Type name `" << path_
		 << "' cannot be referenced through a hierarchical path."
		 << endl;
	    cerr << type_def->get_fileline()
		 << ":      : The type was declared here." << endl;
	    des->errors++;
	    return nullptr;
      }

      const auto &name = path_.name.front();
      if (context == type_elaboration_context_t::CAST_TARGET &&
	  !name.index.empty()) {
	    cerr << get_fileline() << ": error: Dimensions after a type "
		 << "identifier are not allowed in a cast target." << endl;
	    cerr << type_def->get_fileline()
		 << ":      : The type was declared here." << endl;
	    des->errors++;
	    return nullptr;
      }

	// Within a class, the name of the class refers to the class
	// itself. For a specialization of a parameterized class, that
	// is the specialization and not the class as declared.
      ivl_type_t base_type = nullptr;
      auto class_type = dynamic_cast<const class_type_t*>(type_def->get_data_type());
      if (class_type) {
	    for (NetScope*cur = scope ; cur && !base_type ; cur = cur->parent()) {
		  const netclass_t*cur_class = cur->class_def();
		  if (cur_class && cur_class->pclass()
		      && cur_class->pclass()->type == class_type)
			base_type = cur_class;
	    }
      }
      if (!base_type)
	    base_type = type_def->elaborate_type(des, declaration_scope);
      if (!base_type)
	    return nullptr;

      netranges_t packed_dimensions;
      if (!elaborate_type_dimensions(des, scope, name.index,
				     packed_dimensions))
	    return nullptr;

      if (packed_dimensions.empty())
	    return base_type;

      if (!base_type->packed()) {
	    cerr << get_fileline() << ": error: Packed array base-type `"
		 << name.name << "` is not packed." << endl;
	    des->errors++;
	    return nullptr;
      }

      return new netparray_t(packed_dimensions, base_type);
}

unsigned PEIdent::test_width(Design*des, NetScope*scope, width_mode_t&mode)
{
      symbol_search_results sr;
      bool found_symbol = lookup_ident(this, des, scope, sr);

	// If there is a part/bit select expression, then process it
	// here. This constrains the results no matter what kind the
	// name is.

      const name_component_t&name_tail = path_.back();
      index_component_t::ctype_t use_sel = index_component_t::SEL_NONE;
      if (!name_tail.index.empty()) {
	    const index_component_t&index_tail = name_tail.index.back();
	    use_sel = index_tail.sel;
      }

      unsigned use_width = UINT_MAX;
      switch (use_sel) {
	  case index_component_t::SEL_NONE:
	    break;
	  case index_component_t::SEL_PART:
	      { long msb, lsb;
		bool parts_defined;
		calculate_parts_(des, scope, msb, lsb, parts_defined);
		if (parts_defined)
		      use_width = 1 + ((msb>lsb) ? (msb-lsb) : (lsb-msb));
		else
		      use_width = UINT_MAX;
		break;
	      }
	  case index_component_t::SEL_IDX_UP:
	  case index_component_t::SEL_IDX_DO:
	      { unsigned long tmp = 0;
		calculate_up_do_width_(des, scope, tmp);
		use_width = tmp;
		break;
	      }
	  case index_component_t::SEL_BIT:
	      { ivl_assert(*this, !name_tail.index.empty());
		const index_component_t&index_tail = name_tail.index.back();
		ivl_assert(*this, index_tail.msb);
	      }
	      use_width = 1;
	      break;
	  case index_component_t::SEL_BIT_LAST:
	    if (debug_elaborate) {
		  cerr << get_fileline() << ": PEIdent::test_width: "
		       << "Queue/Darray last index ($)" << endl;
	    }
	    break;
	  default:
	    ivl_assert(*this, 0);
      }

      unsigned int use_depth = path_.back().index.size();
      ivl_type_t type = nullptr;

      if (found_symbol)
	    type = resolve_type_(des, sr, use_depth);

      if (use_width != UINT_MAX && (!type || (use_depth != 0 && type->packed()))) {
	      // We have a bit/part select. Account for any remaining dimensions
	      // beyond the indexed dimension.
	    if (type) {
		  const auto &slice_dims = type->slice_dimensions();
		  for ( ; use_depth < slice_dims.size(); use_depth++)
			use_width *= slice_dims[use_depth].width();
	    }

	    expr_type_   = IVL_VT_LOGIC; // Assume bit/parts selects are logic
	    expr_width_  = use_width;
	    min_width_   = use_width;
            signed_flag_ = false;

	    return expr_width_;
      }

      // The width of a parameter is the width of the parameter value
      // (as evaluated earlier). The exception is an element select of an
      // unpacked array parameter or of a packed array of a typedef: its
      // stored value is the whole (flattened) array, but an element select
      // has the width and signedness of a single element, which are computed
      // from the resolved element type below. A bit select of a string
      // parameter is the same: it selects a character (a byte). So is a
      // member select of a struct parameter, using the type of the member.
      if (sr.par_val != 0 && sr.path_tail.empty()) {
	    bool unpacked_elem_sel = use_sel != index_component_t::SEL_NONE
		  && dynamic_cast<const netsarray_t*>(sr.type)
		  && !dynamic_cast<const netparray_t*>(sr.type);
	    bool packed_elem_sel = use_sel == index_component_t::SEL_BIT
		  && dynamic_cast<const netparray_t*>(sr.type);
	    bool string_char_sel = use_sel == index_component_t::SEL_BIT
		  && sr.par_val->expr_type() == IVL_VT_STRING;
	    if (!unpacked_elem_sel && !packed_elem_sel && !string_char_sel)
		  return test_width_parameter_(sr.par_val, mode);
      }

      // If the identifier has a type take the information from the type
      if (type) {
	      // Unindexed indentifier
	    if (use_width == UINT_MAX)
		  use_width = 1;

	    // In this case, we have an unpacked array or a slice of an
	    // unpacked array. These expressions strictly speaking do
	    // not have a width. But we use the value calculated here
	    // for things $bits(), so return the full number of bits of
	    // the expression.
	    while (auto uarray = dynamic_cast<const netuarray_t *>(type)) {
		  const auto &dims = uarray->static_dimensions();
		  for ( ; use_depth < dims.size(); use_depth++)
			use_width *= dims[use_depth].width();

		  type = uarray->element_type();
		  use_depth = 0;
	    }

	    const auto &slice_dims = type->slice_dimensions();
	    for ( ; use_depth < slice_dims.size(); use_depth++)
		  use_width *= slice_dims[use_depth].width();

	    expr_type_   = type->base_type();
	    expr_width_  = use_width;
	    min_width_   = expr_width_;
	    signed_flag_ = type->get_signed();

	    if (debug_elaborate) {
		  cerr << get_fileline() << ": PEIdent::test_width: "
		       << path_
		       << ", type=" << expr_type_
		       << ", width=" << expr_width_
		       << ", signed_=" << (signed_flag_ ? "true" : "false")
		       << ", use_depth=" << use_depth
		       << endl;
	    }
	    return expr_width_;
      }

      if (path_.size() == 1
	  && scope->genvar_tmp.str()
	  && strcmp(peek_tail_name(path_), scope->genvar_tmp) == 0) {
	    verinum val (scope->genvar_tmp_val);
            expr_type_   = IVL_VT_BOOL;
            expr_width_  = val.len();
            min_width_   = expr_width_;
            signed_flag_ = true;

            if (gn_strict_expr_width_flag) {
                  expr_width_ = integer_width;
                  mode = UNSIZED;
            } else if (mode < LOSSLESS) {
                  mode = LOSSLESS;
            }

            return expr_width_;
      }

	// Not a net, and not a parameter? Give up on the type, but
	// set the width to 0.
      expr_type_   = IVL_VT_NO_TYPE;
      expr_width_  = 0;
      min_width_   = 0;
      signed_flag_ = false;

      return expr_width_;
}

unique_ptr<NetExpr> PEIdent::elaborate_variable(Design*des, NetScope*scope)
{
      width_mode_t mode = SIZED;
      test_width(des, scope, mode);

      return unique_ptr<NetExpr>(
	    elaborate_expr_(des, scope, expr_width_, WHOLE_VARIABLE));
}


static NetExpr* build_unpacked_reduction(Design *des,
                                         const LineInfo &loc,
                                         symbol_search_results&sr,
                                         const char* nm,
					 bool support_real)
{
      const netdarray_t* dar_sum = sr.net->darray_type();
      ivl_assert(loc, dar_sum);
      ivl_type_t element_type = dar_sum->element_type();
      bool allow_real = support_real && method_supports_real(element_type);
      if (!method_supports_integral(element_type) && !allow_real) {
	    cerr << loc.get_fileline() << ": error: " << nm << "() reduction "
	         << "does not support a " << *element_type
	         << " element type." << endl;
	    des->errors += 1;
	    return 0;
      }
      const char*suf;
      if (allow_real) {
	    suf = "_real";
      } else {
	    suf = "";
      }
      char buf[64];
      int res = snprintf(buf, sizeof buf, "$ivl_uparr_method$%s%s", nm, suf);
      ivl_assert(loc, res < static_cast<int>(sizeof buf));
      NetESFunc*fun = new NetESFunc(buf, element_type, 1);
      fun->set_line(loc);
      NetESignal*arg = new NetESignal(sr.net);
      arg->set_line(*sr.net);
      fun->parm(0, arg);
      return fun;
}

static NetExpr* elaborate_last_index_(Design*des, const LineInfo*loc)
{
      if (dollar_queue_scope::current_property() == dollar_queue_scope::NESTED) {
	    cerr << loc->get_fileline() << ": sorry: "
		 << "The $ index of a nested class property "
		 << "is not supported." << endl;
	    des->errors += 1;
	    NetEConst*bad = new NetEConst(verinum(verinum::Vx, 32, true));
	    bad->set_line(*loc);
	    return bad;
      }
      if (!dollar_queue_scope::current()) {
	    cerr << loc->get_fileline() << ": error: "
		 << "'$' is only allowed in a queue index." << endl;
	    des->errors += 1;
	      // Keep the callers going with a placeholder value.
	    NetEConst*bad = new NetEConst(verinum(verinum::Vx, 32, true));
	    bad->set_line(*loc);
	    return bad;
      }
      NetNet*queue = const_cast<NetNet*>(dollar_queue_scope::current());
      if (dollar_queue_scope::current_property() >= 0)
	    return make_property_last_index(loc, queue,
				dollar_queue_scope::current_property());
      NetELast*tmp = new NetELast(queue);
      tmp->set_line(*loc);
      return tmp;
}

/*
 * Q[a:b] is a new queue holding elements a through b of Q. The bounds
 * are clamped to the queue at run time ($ in a bound is Q.size()-1).
 */
static NetExpr* elaborate_queue_slice(Design*des, NetScope*scope,
				      const PEIdent*pe, NetNet*net,
				      const index_component_t&index,
				      ivl_type_t ntype, bool need_const)
{
      if (!dynamic_cast<const netdarray_t*>(ntype)) {
	    cerr << pe->get_fileline() << ": sorry: "
		 << "a slice of queue " << net->name()
		 << " is only supported where a queue is expected." << endl;
	    des->errors += 1;
	    return 0;
      }

      NetExpr*bound[2] = { 0, 0 };
      PExpr*bound_pe[2] = { index.msb, index.lsb };
      for (int idx = 0 ; idx < 2 ; idx += 1) {
	    bound[idx] = elab_and_eval(des, scope, bound_pe[idx], -1, need_const);
	    if (!bound[idx]) {
		  delete bound[0];
		  return 0;
	    }
	    if (bound[idx]->expr_type() == IVL_VT_REAL ||
		bound[idx]->expr_type() == IVL_VT_STRING) {
		  cerr << pe->get_fileline() << ": error: A queue slice "
		       << "bound cannot be a "
		       << (bound[idx]->expr_type() == IVL_VT_REAL ? "real"
								  : "string")
		       << " value." << endl;
		  des->errors += 1;
		  delete bound[0];
		  delete bound[1];
		  return 0;
	    }
	      // The runtime reads each bound as a signed value, and
	      // saturates it to 64 bits if it is wider.
	    bound[idx] = pad_to_width(bound[idx],
				      std::max(66u, bound[idx]->expr_width() + 1),
				      bound[idx]->has_sign(), *pe);
      }

      NetESFunc*fun = new NetESFunc("$ivl_queue_method$slice",
				    net->queue_type(), 3);
      fun->set_line(*pe);
      NetESignal*arg = new NetESignal(net);
      arg->set_line(*net);
      fun->parm(0, arg);
      fun->parm(1, bound[0]);
      fun->parm(2, bound[1]);
      return fun;
}

static NetExpr* build_queue_method(const LineInfo &loc,
                                   symbol_search_results&sr,
                                   ivl_type_t element_type,
                                   const char* nm)
{
      char buf[64];
      int res = snprintf(buf, sizeof buf, "$ivl_queue_method$%s", nm);
      ivl_assert(loc, res < static_cast<int>(sizeof buf));
      NetESFunc*fun = new NetESFunc(buf, element_type, 1);
      fun->set_line(loc);
      NetESignal*arg = new NetESignal(sr.net);
      arg->set_line(*sr.net);
      fun->parm(0, arg);
      return fun;
}

static NetExpr* build_queue_locator_method(Design *des,
                                           const LineInfo &loc,
                                           symbol_search_results&sr,
                                           const char* nm,
                                           bool use_idx)
{
      ivl_type_t element_type = sr.net->queue_type()->element_type();
      if (!method_supports_integral(element_type)) {
	    cerr << loc.get_fileline() << ": sorry: queue " << nm << "() for '"
	         << element_type << "is not supported yet." << endl;
	    des->errors += 1;
	    return 0;
      }
      char buf[64];
      int res = snprintf(buf, sizeof buf, "$ivl_queue_method$%s", nm);
      ivl_assert(loc, res < static_cast<int>(sizeof buf));
      const netqueue_t*queue = use_idx ? &ivl_queue_unique_index_ret :
                                         sr.net->queue_type();
      NetESFunc*fun = new NetESFunc(buf, static_cast<ivl_type_t>(queue), 1);
      fun->set_line(loc);
      NetESignal*arg = new NetESignal(sr.net);
      arg->set_line(*sr.net);
      fun->parm(0, arg);
      return fun;
}

/*
 * Test if the interface instances have the same parameter values, so
 * that they have the same virtual interface type.
 */
static bool same_parameter_values(const NetScope*a, const NetScope*b)
{
      for (const auto&cur : a->parameters) {
	    if (cur.second.local_flag)
		  continue;
	    auto that = b->parameters.find(cur.first);
	    if (that == b->parameters.end())
		  return false;
	    if (cur.second.type_flag) {
		  if (!cur.second.ivl_type || !that->second.ivl_type
		      || !cur.second.ivl_type->type_equivalent(that->second.ivl_type))
			return false;
		  continue;
	    }
	    const NetEConst*ca = dynamic_cast<const NetEConst*>(cur.second.val);
	    const NetEConst*cb = dynamic_cast<const NetEConst*>(that->second.val);
	    const NetECReal*ra = dynamic_cast<const NetECReal*>(cur.second.val);
	    const NetECReal*rb = dynamic_cast<const NetECReal*>(that->second.val);
	    if (ca && cb) {
		  if ((ca->value() == cb->value()) != verinum::V1)
			return false;
	    } else if (ra && rb) {
		  if (ra->value().as_double() != rb->value().as_double())
			return false;
	    } else if (cur.second.val || that->second.val) {
		  return false;
	    }
      }
      return true;
}

NetExpr* PEIdent::elaborate_expr(Design*des, NetScope*scope,
				 ivl_type_t ntype, unsigned flags) const
{
      bool need_const = NEED_CONST & flags;

      symbol_search_results sr;
      lookup_ident(this, des, scope, sr);

      if (!sr.require_non_type(this, des, "in an expression"))
	    return nullptr;

	// An interface instance can be assigned to a virtual interface.
      const netvirtual_interface_t*vif = dynamic_cast<const netvirtual_interface_t*>(ntype);
      NetScope*inst = vif ? instance_of_name(this, sr) : nullptr;
      if (vif && inst) {
	    if (!inst->is_interface() || inst->module_name() != vif->name()) {
		  cerr << get_fileline() << ": error: `" << path_
		       << "' is not an instance of interface "
		       << vif->name() << "." << endl;
		  des->errors += 1;
		  return nullptr;
	    }
	      // The parameters of the interface are part of the type.
	    if (!vif->instance()) {
		  cerr << get_fileline() << ": sorry: Interface " << vif->name()
		       << " has no instance with the default parameter values,"
		       << " so it cannot be used as a virtual interface." << endl;
		  des->errors += 1;
		  return nullptr;
	    }
	    if (!same_parameter_values(inst, vif->instance())) {
		  cerr << get_fileline() << ": error: The parameter values of"
		       << " interface instance `" << path_ << "' are not the"
		       << " parameter values of virtual interface type "
		       << vif->name() << "." << endl;
		  des->errors += 1;
		  return nullptr;
	    }
	    NetEScope*tmp = new NetEScope(inst, ntype);
	    tmp->set_line(*this);
	    return tmp;
      }

      bool vif_flag = false;
      NetExpr*vif_expr = elaborate_expr_vif_member_(des, scope, expr_width_,
							       flags, vif_flag);
      if (vif_flag)
	    return vif_expr;

      if (!sr.net) {
            cerr << get_fileline() << ": error: Unable to bind variable `"
	         << path_ << "' in `" << scope_path(scope) << "'" << endl;
	    if (sr.decl_after_use) {
		  cerr << sr.decl_after_use->get_fileline() << ":      : "
			  "A symbol with that name was declared here. "
			  "Check for declaration after use." << endl;
	    }
	    des->errors++;
	    return nullptr;
      }

      NetNet *net = sr.net;
      dollar_queue_scope queue_scope(net);

      if (!sr.path_tail.empty()) {
	    if (net->struct_type()) {
		  return check_for_struct_members(this, des, scope, net,
						  sr.path_head.back().index,
						  sr.path_tail);
	    } else if (dynamic_cast<const netclass_t*>(sr.type)) {
		  return elaborate_expr_class_field_(des, scope, sr, 0, flags);
	    }
      }

      if (debug_elaborate) {
	    cerr << get_fileline() << ": PEIdent::elaborate_expr: "
		 << "Found net " << net->name() << " for expr " << *this << endl;
      }

	// Queue methods (e.g. q.unique) need NetESFunc. The width-based
	// elaborate_expr_() path can still fall through to NetESignal(net)
	// for typed queue-to-queue assignments, so resolve methods here.
	// Use path_.back(): symbol_search may leave path_tail empty while
	// the method name is still the last component of path_.
      if (sr.net->queue_type() && path_.size() > 1) {
	    const name_component_t member_comp = path_.back();
	    const netqueue_t*queue = sr.net->queue_type();
	    if (member_comp.name == "size") {
		  NetESFunc*fun = new NetESFunc("$size",
						&netvector_t::atom2s32,
						1);
		  fun->set_line(*this);
		  NetESignal*arg = new NetESignal(sr.net);
		  arg->set_line(*sr.net);
		  fun->parm(0, arg);
		  return fun;
	    }
	    if ((member_comp.name == "pop_back") ||
	        (member_comp.name == "pop_front")) {
		  ivl_type_t element_type = queue->element_type();
		  return build_queue_method(*this, sr, element_type, member_comp.name);
	    }

	    if ((member_comp.name == "max") ||
	        (member_comp.name == "min") ||
	        (member_comp.name == "unique")) {
		  return build_queue_locator_method(des, *this, sr,
		                                    member_comp.name, false);
	    }

	    if (member_comp.name == "unique_index") {
		  return build_queue_locator_method(des, *this, sr,
		                                    member_comp.name, true);
	    }

	      // FIXME: is this actually used? Are the and()/or()/xor() needed?
	    if ((member_comp.name == "product") ||
	        (member_comp.name == "sum")) {
		  return build_unpacked_reduction(des, *this, sr,
                                         member_comp.name, true);
	    }

	    cerr << get_fileline() << ": error: Unknown or unsupported queue "
		 << "member `" << member_comp.name << "'." << endl;
	    des->errors += 1;
	    return 0;
      }

      const name_component_t&use_comp = path_.back();

	// A word of an associative array of class handles or virtual
	// interfaces: the context type is the element type.
      if (const netassoc_t*assoc = dynamic_cast<const netassoc_t*>(net->darray_type())) {
	    if (use_comp.index.size() == 1 && sr.path_tail.empty() &&
		use_comp.index.back().sel == index_component_t::SEL_BIT &&
		ntype->type_compatible(assoc->element_type())) {
		  NetExpr*key = elab_assoc_key(des, scope, assoc,
					       use_comp.index.back().msb);
		  if (!key)
			return 0;
		  NetESignal*sig = new NetESignal(net);
		  sig->set_line(*this);
		  NetESelect*res = new NetESelect(sig, key,
						  assoc->element_width(),
						  assoc->element_type());
		  res->set_line(*this);
		  return res;
	    }
      }

      if (net->darray_type() && !use_comp.index.empty() &&
	  (use_comp.index.back().sel == index_component_t::SEL_PART ||
	   use_comp.index.back().sel == index_component_t::SEL_IDX_UP ||
	   use_comp.index.back().sel == index_component_t::SEL_IDX_DO)) {
	    if (use_comp.index.back().sel == index_component_t::SEL_PART &&
		net->queue_type() && net->unpacked_dimensions() == 0 &&
		use_comp.index.size() == 1)
		  return elaborate_queue_slice(des, scope, this, net,
					       use_comp.index.back(), ntype,
					       need_const);
	    cerr << get_fileline() << ": sorry: "
		 << "this part select of " << net->name()
		 << " is not supported (only a [a:b] slice of a queue is)."
		 << endl;
	    des->errors += 1;
	    return 0;
      }

	// When the whole net is referenced (no unpacked index), the type to
	// compare against the context is the net's type as seen by the caller.
	// For an unpacked array that is the array type, not the element
	// (net_type()) type. This lets a whole unpacked array be used where an
	// unpacked-array type is expected, e.g. `return r;` in a function that
	// returns an unpacked-array typedef.
      ivl_type_t net_ctype = net->net_type();
      if (net->unpacked_dimensions() > 0 && use_comp.index.empty()) {
	    if (const netarray_t*at = net->array_type())
		  net_ctype = at;
      }

	// A word of a dynamic array or queue of class handles.
      if (const netdarray_t*darray = net->darray_type()) {
	    if (dynamic_cast<const netclass_t*>(darray->element_type()) &&
		net->unpacked_dimensions() == 0 && use_comp.index.size() == 1 &&
		use_comp.index.back().sel == index_component_t::SEL_BIT &&
		sr.path_tail.empty()) {
		  if (!ntype->type_compatible(darray->element_type())) {
			cerr << get_fileline() << ": error: the type of the "
			     << "element '" << path_ << "' doesn't match the "
			     << "context type." << endl;
			des->errors += 1;
			return 0;
		  }
		  NetExpr*mux = elab_and_eval(des, scope,
					      use_comp.index.back().msb, -1,
					      need_const);
		  if (mux == 0)
			return 0;
		  NetESignal*sig = new NetESignal(net);
		  sig->set_line(*this);
		  NetESelect*res = new NetESelect(sig, mux, 0,
						  darray->element_type());
		  res->set_line(*this);
		  return res;
	    }
      }

      ivl_type_t check_type = ntype;
      if (const netdarray_t*array_type = dynamic_cast<const netdarray_t*> (ntype)) {
            if (array_type->type_compatible(net_ctype) &&
		sr.path_tail.empty()) {
                  NetESignal*tmp = new NetESignal(net);
                  tmp->set_line(*this);
                  return tmp;
            }

              // Icarus allows a dynamic array to be initialised with a
              // single elementary value, so try that next.
	    check_type = array_type->element_type();
      }

      if (! check_type->type_compatible(net_ctype)) {
	    cerr << get_fileline() << ": error: the type of the variable '"
		 << path_ << "' doesn't match the context type." << endl;

	    cerr << get_fileline() << ":      : " << "variable type=";
	    if (net_ctype)
		  net_ctype->debug_dump(cerr);
	    else
		  cerr << "<nil>";
	    cerr << endl;

	    cerr << get_fileline() << ":      : " << "context type=";
	    ivl_assert(*this, ntype);
	    ntype->debug_dump(cerr);
	    cerr << endl;
	    des->errors += 1;
	    return 0;
      }
      ivl_assert(*this, ntype->type_compatible(net_ctype));

      if (debug_elaborate) {
	    cerr << get_fileline() << ": PEIdent::elaborate_expr: "
		 << "Typed ident " << net->name()
		 << " with " << use_comp.index.size() << " indices"
		 << " and " << net->unpacked_dimensions() << " expected."
		 << endl;
      }

	// A reference to the whole net (no index) elaborates to the signal
	// itself. This covers scalars, packed vectors and whole unpacked
	// arrays (e.g. returning an unpacked array by value).
      if (use_comp.index.empty()) {
	    NetESignal*tmp = new NetESignal(net);
	    tmp->set_line(*this);
	    return tmp;
      }

// FIXME: The real array to queue is failing here.
      if (net->unpacked_dimensions() != use_comp.index.size()) {
	    cerr << get_fileline() << ": sorry: "
		 << "Net " << net->name()
		 << " expects " << net->unpacked_dimensions()
		 << ", but got " << use_comp.index.size() << "."
		 << endl;
	    des->errors += 1;

	    NetESignal*tmp = new NetESignal(net);
	    tmp->set_line(*this);
	    return tmp;
      }

	// Convert a set of index expressions to a single expression
	// that addresses the canonical element.
      list<NetExpr*>unpacked_indices;
      list<long> unpacked_indices_const;
      indices_flags idx_flags;
      indices_to_expressions(des, scope, this,
			     use_comp.index, net->unpacked_dimensions(),
			     need_const,
			     idx_flags,
			     unpacked_indices,
			     unpacked_indices_const);

      NetExpr*canon_index = 0;

      if (idx_flags.invalid) {
	      // Nothing to do

      } else if (idx_flags.undefined) {
	    cerr << get_fileline() << ": warning: "
		 << "returning 'bx for undefined array access "
		 << net->name() << as_indices(unpacked_indices)
		 << "." << endl;

      } else if (idx_flags.variable) {
	    ivl_assert(*this, unpacked_indices.size() == net->unpacked_dimensions());
	    canon_index = normalize_variable_unpacked(net, unpacked_indices);

      } else {
	    ivl_assert(*this, unpacked_indices_const.size() == net->unpacked_dimensions());
	    canon_index = normalize_variable_unpacked(net, unpacked_indices_const);
      }

      ivl_assert(*this, canon_index);
      NetESignal*tmp = new NetESignal(net, canon_index);
      tmp->set_line(*this);

      return tmp;
}

/*
 * Elaborate an identifier in an expression. The identifier can be a
 * parameter name, a signal name or a memory name. It can also be a
 * scope name (Return a NetEScope) but only certain callers can use
 * scope names. However, we still support it here.
 *
 * Function names are not handled here, they are detected by the
 * parser and are elaborated by PECallFunction.
 *
 * The signal name may be escaped, but that affects nothing here.
 */
NetExpr* PEIdent::elaborate_expr(Design*des, NetScope*scope,
				 unsigned expr_wid, unsigned flags) const
{
      NetExpr *result;

      result = elaborate_expr_(des, scope, expr_wid, flags);
      if (!result || !type_is_vectorable(expr_type_))
	    return result;

      auto net_type = result->net_type();
      if (net_type && !net_type->packed())
	    return result;

      return pad_to_width(result, expr_wid, signed_flag_, *this);
}

static NetExpr* scale_expr_by_const(NetExpr*expr, unsigned long val);

NetExpr* PEIdent::elaborate_expr_(Design*des, NetScope*scope,
				 unsigned expr_wid, unsigned flags) const
{
      ivl_assert(*this, scope);

      if (debug_elaborate) {
	    cerr << get_fileline() << ": PEIdent::elaborate_expr: "
		 << "path_=" << path_
		 << endl;
      }

	// Find the net/parameter/event object that this name refers
	// to. The path_ may be a scoped path, and may include method
	// or member name parts. For example, main.a.b.c may refer to
	// a net called "b" in the scope "main.a" and with a member
	// named "c". symbol_search() handles this for us.
      symbol_search_results sr;
      lookup_ident(this, des, scope, sr);

	// A member select of a parameter, such as P.c, is a constant.
      bool param_member = sr.par_val && sr.path_head.size() == 1;
      if (path_.size() > 1 && !param_member) {
            if (NEED_CONST & flags) {
                  cerr << get_fileline() << ": error: A hierarchical reference"
                          " (`" << path_ << "') is not allowed in a constant"
                          " expression." << endl;
                  des->errors += 1;
                  return 0;
            }
            if (scope->need_const_func()) {
                  cerr << get_fileline() << ": error: A hierarchical reference"
                          " (`" << path_ << "') is not allowed in a constant"
                          " function." << endl;
                  des->errors += 1;
                  return 0;
            }
            scope->is_const_func(false);
      }

      if (!sr.require_non_type(this, des, "in an expression"))
	    return 0;

	// If the identifier name is a parameter name, then return
	// the parameter value.
      if (sr.par_val != 0) {

	    if (!sr.path_tail.empty())
		  return elaborate_expr_param_member_(des, scope, sr,
						      NEED_CONST & flags);

	    return elaborate_expr_param_or_specparam_(des, scope, sr.par_val,
						      sr.scope, sr.type,
						      expr_wid, flags);
      }

	// If the identifier names a signal (a variable or a net)
	// then create a NetESignal node to handle it.
      if (sr.net != 0) {
	    if (!check_interface_modport_access(this, des, sr, false))
		  return 0;

            if (NEED_CONST & flags) {
                  cerr << get_fileline() << ": error: A reference to a net "
                          "or variable (`" << path_ << "') is not allowed in "
                          "a constant expression." << endl;
	          des->errors += 1;
                  return 0;
            }
            if (sr.net->scope()->type() == NetScope::MODULE) {
                  if (scope->need_const_func()) {
                        cerr << get_fileline() << ": error: A reference to a "
                                "non-local net or variable (`" << path_ << "') is "
                                "not allowed in a constant function." << endl;
                        des->errors += 1;
                        return 0;
                  }
                  scope->is_const_func(false);
            }

	    bool vif_flag = false;
	    NetExpr*vif_expr = elaborate_expr_vif_member_(des, scope, expr_wid,
								     flags, vif_flag);
	    if (vif_flag)
		  return vif_expr;

	    if (const netuarray_t*utype = fixed_array_method_receiver(sr)) {
		  const auto&method = sr.path_tail.front();
		  unique_ptr<NetExpr> result(elab_fixed_array_reduction(
			  des, *this, method.name, sr.net, utype->element_type()));
		  if (!result || method.index.empty())
			return result.release();

		    // Select from the packed result, using the element's ranges.
		  NetExpr*base;
		  unsigned long wid;
		  if (!calculate_packed_select_(des, scope, utype->element_type(),
						path_.back().index, base, wid))
			return nullptr;
		  if (!base) {
			NetEConst*tmp = make_const_x(min_width_);
			tmp->set_line(*this);
			return tmp;
		  }
		  NetESelect*sel = new NetESelect(result.release(), base, wid);
		  sel->set_line(*this);
		  return sel;
	    }

	      // If this is a struct, and there are members in the
	      // member_path, then generate an expression that
	      // reflects the member selection.
	    if (sr.net->struct_type() && !sr.path_tail.empty()) {
		  if (debug_elaborate) {
			cerr << get_fileline() << ": PEIdent::elaborate_expr: "
			        "Ident " << sr.path_head
			     << " look for struct member " << sr.path_tail
			     << endl;
		  }

		  return check_for_struct_members(this, des, scope, sr.net,
						  sr.path_head.back().index,
						  sr.path_tail);
	    }

	      // If this is a queue object, handle queue methods before the
	      // dynamic-array branch: netqueue_t inherits netdarray_t, so
	      // darray_type() is also true for queues.
	      // For q.unique, path_ is {q,unique} but symbol_search may leave
	      // path_tail empty; the method is then path_.back().
	    if (sr.net->queue_type() &&
		(path_.size() > 1 || !sr.path_tail.empty())) {
                  if (debug_elaborate) {
                        cerr << get_fileline() << ": PEIdent::elaborate_expr: "
                             << "Ident " << sr.path_head
                             << " looking for queue property " << sr.path_tail
                             << endl;
                  }

		  const name_component_t member_comp = path_.size() > 1
			? path_.back()
			: sr.path_tail.front();
		  const netqueue_t*queue = sr.net->queue_type();
		  if (member_comp.name == "size") {
			NetESFunc*fun = new NetESFunc("$size",
						      &netvector_t::atom2s32,
						      1);
			fun->set_line(*this);

			NetESignal*arg = new NetESignal(sr.net);
			arg->set_line(*sr.net);

			fun->parm(0, arg);
			return fun;
		  }

		  if ((member_comp.name == "pop_back") ||
		      (member_comp.name == "pop_front")) {
			ivl_type_t element_type = queue->element_type();
			return build_queue_method(*this, sr, element_type, member_comp.name);
		  }

		  if ((member_comp.name == "max") ||
		      (member_comp.name == "min") ||
		      (member_comp.name == "unique")) {
			return build_queue_locator_method(des, *this, sr,
			                                  member_comp.name, false);
		  }

		  if (member_comp.name == "unique_index") {
			return build_queue_locator_method(des, *this, sr,
			                                  member_comp.name, true);
		  }

		  if ((member_comp.name == "product") ||
		      (member_comp.name == "sum")) {
			return build_unpacked_reduction(des, *this, sr,
			                                member_comp.name,
			                                true);
		  }
		  if ((member_comp.name == "and") ||
		      (member_comp.name == "or")  ||
		      (member_comp.name == "xor")) {
			return build_unpacked_reduction(des, *this, sr,
			                                member_comp.name,
			                                false);
		  }
	    }

	      // Dynamic array (not queue) — array location / reduction methods.
	    if (sr.net->darray_type() && !sr.net->queue_type() &&
		!sr.path_tail.empty()) {
                  if (debug_elaborate) {
			cerr << get_fileline() << ": PEIdent::elaborate_expr: "
			        "Ident " << sr.path_head
			     << " looking for array property " << sr.path_tail
			     << endl;
                  }

		  ivl_assert(*this, sr.path_tail.size() == 1);
		  const name_component_t member_comp = sr.path_tail.front();
		  if (member_comp.name == "size" ||
		      (dynamic_cast<const netassoc_t*>(sr.net->darray_type()) &&
		       member_comp.name == "num")) {
			NetESFunc*fun = new NetESFunc("$size",
						      &netvector_t::atom2s32,
						      1);
			fun->set_line(*this);

			NetESignal*arg = new NetESignal(sr.net);
			arg->set_line(*sr.net);

			fun->parm(0, arg);
			return fun;
		  } else if (member_comp.name == "find" ||
			     member_comp.name == "find_index" ||
			     member_comp.name == "find_first" ||
			     member_comp.name == "find_first_index" ||
			     member_comp.name == "find_last" ||
			     member_comp.name == "find_last_index") {
			cerr << get_fileline() << ": error: Array locator method `"
			     << member_comp.name << "' must be called with one "
			     << "argument, e.g. " << member_comp.name << "(value)."
			     << endl;
			des->errors += 1;
			return 0;
		  } else if (member_comp.name == "min") {
			cerr << get_fileline() << ": sorry: 'min()' "
			        "array location method is not currently "
			        "implemented." << endl;
			des->errors += 1;
			return 0;
		  } else if (member_comp.name == "max") {
			cerr << get_fileline() << ": sorry: 'max()' "
			        "array location method is not currently "
			        "implemented." << endl;
			des->errors += 1;
			return 0;
		  } else if (member_comp.name == "unique") {
			cerr << get_fileline() << ": sorry: 'unique()' "
			        "array location method is not currently "
			        "implemented." << endl;
			des->errors += 1;
			return 0;
		  } else if (member_comp.name == "unique_index") {
			cerr << get_fileline() << ": sorry: 'unique_index()' "
			        "array location method is not currently "
			        "implemented." << endl;
			des->errors += 1;
			return 0;

		  } else if ((member_comp.name == "product") ||
		             (member_comp.name == "sum")) {
			return build_unpacked_reduction(des, *this, sr,
			                                member_comp.name, true);

		  } else if ((member_comp.name == "and") ||
		             (member_comp.name == "or") ||
		             (member_comp.name == "xor")) {
			return build_unpacked_reduction(des, *this, sr,
			                                member_comp.name, false);
		  }
	    }

	    if ((sr.net->data_type() == IVL_VT_STRING) && !sr.path_tail.empty()) {
		  if (debug_elaborate) {
			cerr << get_fileline() << ": PEIdent::elaborate_expr: "
			        "Ident " << sr.path_head
			     << " looking for string property " << sr.path_tail
			     << endl;
		  }

		  ivl_assert(*this, sr.path_tail.size() == 1);
		  const name_component_t member_comp = sr.path_tail.front();
		  cerr << get_fileline() << ": sorry: String method '"
		       << member_comp.name << "' currently requires ()."
		       << endl;
		  des->errors += 1;
		  return 0;
	    }

	    if (dynamic_cast<const netclass_t*>(sr.type) && !sr.path_tail.empty()) {
		  return elaborate_expr_class_field_(des, scope, sr,
						     expr_wid, flags);
	    }

	    if (sr.net->enumeration() && !sr.path_tail.empty()) {
		  const netenum_t*netenum = sr.net->enumeration();
		  if (debug_elaborate) {
			cerr << get_fileline() << ": PEIdent::elaborate_expr: "
			        "Ident " << sr.path_head
			     << " look for enumeration method " << sr.path_tail
			     << endl;
		  }

		  NetESignal*expr = new NetESignal(sr.net);
		  expr->set_line(*this);
		  ivl_assert(*this, sr.path_tail.size() == 1);
		  const name_component_t member_comp = sr.path_tail.front();
		  ivl_assert(*this, member_comp.index.empty());
		  return check_for_enum_methods(this, des, scope,
						netenum,
						pform_scoped_name_t(sr.path_head),
						member_comp.name,
						expr, {});
	    }
	    if (! sr.path_tail.empty() && sr.net->darray_type() &&
		dynamic_cast<const netclass_t*>(sr.net->darray_type()->element_type())) {
		  cerr << get_fileline() << ": sorry: Member access through a dynamic array or queue element "
		       "of class handles is not supported yet. Assign the element to "
		       "a class variable first." << endl;
		  des->errors += 1;
		  return 0;
	    }

	    if (! sr.path_tail.empty()) {
		  cerr << get_fileline() << ": error: Variable "
		       << sr.path_head
		       << " does not have a field named: "
		       << sr.path_tail << "." << endl;
	          des->errors += 1;
		  return 0;
	    }

	    NetExpr*tmp = elaborate_expr_net(des, scope, sr.net, sr.scope,
                                             expr_wid, flags);

            if (!tmp) return 0;

	    if (debug_elaborate) {
		  cerr << get_fileline() << ": PEIdent::elaborate_expr: "
		          "Expression as net. expr_wid=" << expr_wid
		       << ", tmp->expr_width()=" << tmp->expr_width()
		       << ", tmp=" << *tmp << endl;
	    }

            return tmp;
      }

	// If the identifier is a named event
        // then create a NetEEvent node to handle it.
      if (sr.eve != 0) {
            if (NEED_CONST & flags) {
                  cerr << get_fileline() << ": error: A reference to a named "
                          "event (`" << path_ << "') is not allowed in a "
                          "constant expression." << endl;
	          des->errors += 1;
                  return 0;
            }
            if (sr.eve->scope() != scope) {
                  if (scope->need_const_func()) {
                        cerr << get_fileline() << ": error: A reference to a "
                                "non-local named event (`" << path_ << "') is "
                                "not allowed in a constant function." << endl;
                        des->errors += 1;
                        return 0;
                  }
                  scope->is_const_func(false);
            }

	    if (!sr.path_tail.empty()) {
		  cerr << get_fileline() << ": error: Event name "
		       << sr.path_head << " can't have member names ("
		       << sr.path_tail << ")" << endl;
		  des->errors += 1;
	    }

	    NetEEvent*tmp = new NetEEvent(sr.eve);
	    tmp->set_line(*this);
	    return tmp;
      }

	// Hmm... maybe this is a genvar? This is only possible while
	// processing generate blocks, but then the genvar_tmp will be
	// set in the scope.
      if (path_.size() == 1
	  && scope->genvar_tmp.str()
	  && strcmp(peek_tail_name(path_), scope->genvar_tmp) == 0) {
	    if (debug_elaborate)
		  cerr << get_fileline() << ": debug: " << path_
		       << " is genvar with value " << scope->genvar_tmp_val
		       << "." << endl;
	    verinum val (scope->genvar_tmp_val, expr_wid);
	    val.has_sign(true);
	    NetEConst*tmp = new NetEConst(val);
	    tmp->set_line(*this);
	    return tmp;
      }


	// At this point we've exhausted all the possibilities that
	// are not scopes. If this is not a system task argument, then
	// it cannot be a scope name, so give up.

      if ( !(SYS_TASK_ARG & flags) ) {
	      // I cannot interpret this identifier. Error message.
            cerr << get_fileline() << ": error: Unable to bind "
                 << ((NEED_CONST & flags) ? "parameter" : "wire/reg/memory")
                 << " `" << path_ << "' in `" << scope_path(scope) << "'"
                 << endl;
            if (scope->need_const_func()) {
                  cerr << get_fileline() << ":      : `" << scope->basename()
                       << "' is being used as a constant function, so may "
                          "only reference local variables." << endl;
            }
	    if (sr.decl_after_use) {
		  cerr << sr.decl_after_use->get_fileline() << ":      : "
			  "A symbol with that name was declared here. "
			  "Check for declaration after use." << endl;
	    }
	    des->errors += 1;
	    return 0;
      }

	// Finally, if this is a scope name, then return that. Look
	// first to see if this is a name of a local scope. Failing
	// that, search globally for a hierarchical name.
      if ((path_.size() == 1)) {
	    hname_t use_name ( peek_tail_name(path_) );
	    if (NetScope*nsc = scope->child(use_name)) {
		  NetEScope*tmp = new NetEScope(nsc);
		  tmp->set_line(*this);

		  if (debug_elaborate)
			cerr << get_fileline() << ": debug: Found scope "
			     << use_name << " in scope " << scope->basename()
			     << endl;

		  return tmp;
	    }
      }

      list<hname_t> spath = eval_scope_path(des, scope, path_.name);

      ivl_assert(*this, spath.size() == path_.size());

	// Try full hierarchical scope name.
      if (NetScope*nsc = des->find_scope(spath)) {
	    NetEScope*tmp = new NetEScope(nsc);
	    tmp->set_line(*this);

	    if (debug_elaborate)
		  cerr << get_fileline() << ": debug: Found scope "
		       << nsc->basename()
		       << " path=" << path_ << endl;

	    if ( !(SYS_TASK_ARG & flags) ) {
		  cerr << get_fileline() << ": error: Scope name "
		       << nsc->basename() << " not allowed here." << endl;
		  des->errors += 1;
	    }

	    return tmp;
      }

	// Try relative scope name.
      if (NetScope*nsc = des->find_scope(scope, spath)) {
	    NetEScope*tmp = new NetEScope(nsc);
	    tmp->set_line(*this);

	    if (debug_elaborate)
		  cerr << get_fileline() << ": debug: Found scope "
		       << nsc->basename() << " in " << scope_path(scope) << endl;

	    return tmp;
      }

	// I cannot interpret this identifier. Error message.
      cerr << get_fileline() << ": error: Unable to bind wire/reg/memory "
              "`" << path_ << "' in `" << scope_path(scope) << "'" << endl;
      des->errors += 1;
      return 0;
}

static verinum param_part_select_bits(const verinum&par_val, long wid,
				     long lsv)
{
      verinum result (verinum::Vx, wid, true);

      for (long idx = 0 ; idx < wid ; idx += 1) {
	    long off = idx + lsv;
	    if (off < 0)
		  continue;
	    else if (off < (long)par_val.len())
		  result.set(idx, par_val.get(off));
	    else if (par_val.is_string()) // Pad strings with nulls.
		  result.set(idx, verinum::V0);
	    else if (par_val.has_len()) // Pad sized parameters with X
		  continue;
	    else // Unsized parameters are "infinite" width.
		  result.set(idx, sign_bit(par_val));
      }

	// If the input is a string, and the part select is working on
	// byte boundaries, then make the result into a string.
      if (par_val.is_string() && (labs(lsv)%8 == 0) && (wid%8 == 0))
	    return verinum(result.as_string());

      return result;
}

/*
 * Multiply a base expression by an unsigned constant, widening losslessly so
 * the product cannot overflow. This mirrors the (file-static) make_mult_expr()
 * in netmisc.cc, which is not exported.
 */
static NetExpr* scale_expr_by_const(NetExpr*expr, unsigned long val)
{
      unsigned val_wid = 0;
      for (unsigned long tmp = val ; tmp > 1 ; tmp >>= 1)
	    val_wid += 1;
      unsigned use_wid = expr->expr_width() + val_wid + 1;

      verinum val_v (val, use_wid);
      val_v.has_sign(expr->has_sign());
      NetEConst*val_c = new NetEConst(val_v);
      val_c->set_line(*expr);

      expr = pad_to_width(expr, use_wid, *expr);

      NetEBMult*res = new NetEBMult('*', expr, val_c, use_wid, expr->has_sign());
      res->set_line(*expr);
      return res;
}

/*
 * Calculate the select that the indices of a component of path_ make from a
 * value of the given packed type. This is for a value that is not a net, such
 * as a class property. Only the last component can have a part select. The
 * base is the offset of the least significant bit of the select, and wid is
 * the width of the select. If the index is a constant that is undefined or
 * selects no bits of the value, then the base is nil. Return false if there
 * are errors.
 */
bool PEIdent::calculate_packed_select_(Design*des, NetScope*scope,
				       ivl_type_t type,
				       const list<index_component_t>&indices,
				       NetExpr*&base, unsigned long&wid) const
{
      ivl_assert(*this, !indices.empty());
      const index_component_t&idx = indices.back();

      base = nullptr;
      wid = 1;

      if (type->base_type() == IVL_VT_STRING) {
	    cerr << get_fileline() << ": sorry: A character select is not "
		 << "supported here (" << path_ << ")." << endl;
	    des->errors += 1;
	    return false;
      }
      if (!type->packed()) {
	    cerr << get_fileline() << ": error: Index expressions don't apply "
		 << "to the type of " << path_ << "." << endl;
	    des->errors += 1;
	    return false;
      }

      const netranges_t dims = type->slice_dimensions();
      if (type->get_scalar() || indices.size() > dims.size() || !idx.msb) {
	    cerr << get_fileline() << ": error: Invalid select " << path_
		 << "." << endl;
	    des->errors += 1;
	    return false;
      }

      list<long> prefix;
      if (!evaluate_index_prefix(des, scope, prefix, indices))
	    return false;

	// The last index selects elements of this dimension. The stride is
	// the width of an element, and slice_off the offset of the elements
	// that the prefix indices select.
      const netrange_t&dim = dims[prefix.size()];
      long slice_off = 0;
      unsigned long stride;
      bool defined = prefix_to_slice(dims, prefix, dim.get_lsb(), slice_off,
				     stride);
      auto cur_dim = dims.begin();
      for (long val : prefix) {
	    if (val < min(cur_dim->get_msb(), cur_dim->get_lsb())
		|| val > max(cur_dim->get_msb(), cur_dim->get_lsb()))
		  defined = false;
	    ++cur_dim;
      }

      unsigned long count = 1;
      bool up = idx.sel != index_component_t::SEL_IDX_DO;
      NetExpr*expr;
      if (idx.sel == index_component_t::SEL_PART) {
	    long msb, lsb;
	    bool parts_defined;
	    calculate_parts_(des, scope, msb, lsb, parts_defined);
	    if (!parts_defined)
		  defined = false;
	    up = dim.get_msb() >= dim.get_lsb();
	    if (parts_defined && msb != lsb && (msb > lsb) != up) {
		  cerr << get_fileline() << ": error: part select " << path_
		       << " is out of order." << endl;
		  des->errors += 1;
		  return false;
	    }
	    count = parts_defined ? 1 + labs(msb - lsb) : 1;
	    expr = make_const_val_s(lsb);
	    expr->set_line(*this);
      } else {
	    if (idx.sel != index_component_t::SEL_BIT
		&& !calculate_up_do_width_(des, scope, count))
		  return false;
	    expr = elab_and_eval(des, scope, idx.msb, -1, false);
	    if (!expr)
		  return false;
	    if (!type_is_vectorable(expr->expr_type())
		|| is_whole_unpacked_array_expr(expr)) {
		  cerr << get_fileline() << ": error: Invalid index " << *expr
		       << " for " << path_ << "." << endl;
		  des->errors += 1;
		  delete expr;
		  return false;
	    }
      }
      wid = count * stride;

      expr = normalize_variable_base(expr, dim.get_msb(), dim.get_lsb(), count,
				     up, slice_off / (long)stride);
      if (stride > 1)
	    expr = scale_expr_by_const(expr, stride);
      eval_expr(expr);

	// Check the range of a constant select.
      bool in_range = defined;
      if (dynamic_cast<const NetEConst*>(expr)) {
	    long off;
	    if (!eval_as_long(off, expr))
		  defined = false;
	    long last = off + (long)wid - 1;
	    long end = slice_off + (long)(dim.width() * stride);
	    if (off >= end || last < slice_off)
		  defined = false;
	    in_range = defined && off >= slice_off && last < end;
      }
      if (warn_ob_select && !in_range) {
	    cerr << get_fileline() << ": warning: The select " << path_
		 << " is undefined or out of range." << endl;
      }

      if (defined)
	    base = expr;
      else
	    delete expr;
      return true;
}

/*
 * Return the type of the element that the indices select from a value of a
 * packed type, or nil if they do not select a whole element of an array.
 */
static ivl_type_t packed_element_type(ivl_type_t type,
				      const list<index_component_t>&indices)
{
      size_t count = indices.size();
      if (count > 0 && indices.back().sel != index_component_t::SEL_BIT)
	    return nullptr;

      while (count > 0) {
	    const netparray_t*array = dynamic_cast<const netparray_t*>(type);
	    if (!array || array->static_dimensions().size() > count)
		  return nullptr;
	    count -= array->static_dimensions().size();
	    type = array->element_type();
      }
      return type;
}

/*
 * Calculate the part that a path such as "prop[i].member.vect[3:0]" selects
 * from a value of the given packed type. The first component of the path
 * names the value. Each other component is a member of the packed struct that
 * the components before it select. This is for a value that is not a net, such
 * as a class property. Return false if there are errors.
 */
bool PEIdent::calculate_packed_member_(Design*des, NetScope*scope,
				       ivl_type_t type,
				       const pform_name_t&path,
				       packed_part_t&part) const
{
	// The offset is off, plus base if there is a variable index.
      NetExpr*base = nullptr;
      long off = 0;
      bool defined = true;

      part.type = type;
      part.wid = type->packed_width();
      part.whole = true;

      for (auto comp = path.begin() ; comp != path.end() ; ++comp) {
	    if (comp != path.begin()) {
		    // Step to the member of the selected struct.
		  const netstruct_t*struct_type = part.whole
			? dynamic_cast<const netstruct_t*>(part.type) : nullptr;
		  if (!struct_type) {
			cerr << get_fileline() << ": error: "
			     << *std::prev(comp) << " in " << path_
			     << " is not a struct, so it has no member "
			     << comp->name << "." << endl;
			des->errors += 1;
			delete base;
			return false;
		  }

		  unsigned long member_off;
		  const netstruct_t::member_t*member =
			struct_type->packed_member(comp->name, member_off);
		  if (!member) {
			cerr << get_fileline() << ": error: Member "
			     << comp->name << " is not a member of the struct "
			     << *std::prev(comp) << " in " << path_ << "."
			     << endl;
			des->errors += 1;
			delete base;
			return false;
		  }
		  off += member_off;
		  part.type = member->net_type;
		  part.wid = part.type->packed_width();
	    }

	    if (comp->index.empty())
		  continue;

	      // Only the last component can have a part select. A part
	      // select of a component before that is not a struct.
	    if (std::next(comp) != path.end()
		&& comp->index.back().sel != index_component_t::SEL_BIT) {
		  part.whole = false;
		  continue;
	    }

	    NetExpr*sel_base;
	    unsigned long value_wid = part.wid;
	    if (!calculate_packed_select_(des, scope, part.type, comp->index,
					  sel_base, part.wid)) {
		  delete base;
		  return false;
	    }

	    if (ivl_type_t type_tmp = packed_element_type(part.type, comp->index))
		  part.type = type_tmp;
	    else
		  part.whole = false;

	    long sel_off;
	    if (!sel_base) {
		  defined = false;

	    } else if (eval_as_long(sel_off, sel_base)) {
		    // Do not select bits of the other members.
		  if (comp != path.begin() && (sel_off < 0
			|| sel_off + part.wid > value_wid)) {
			cerr << get_fileline() << ": sorry: The select of "
			     << "struct member " << *comp << " in " << path_
			     << " is partly out of range. This is not "
			     << "supported." << endl;
			des->errors += 1;
			delete sel_base;
			delete base;
			return false;
		  }
		  off += sel_off;
		  delete sel_base;

	    } else if (comp == path.begin()) {
		  base = sel_base;

	    } else {
		    // An index that is out of range at run time would
		    // select bits of the other members.
		  cerr << get_fileline() << ": sorry: The index of struct "
		       << "member " << *comp << " in " << path_
		       << " must be constant." << endl;
		  des->errors += 1;
		  delete sel_base;
		  delete base;
		  return false;
	    }
      }

      if (!defined) {
	    delete base;
	    part.base = nullptr;
	    return true;
      }

      NetExpr*off_expr = make_const_val_s(off);
      off_expr->set_line(*this);
      if (base && off != 0) {
	      // Make room for the sum, so that it cannot overflow.
	    unsigned use_wid = max(base->expr_width(), off_expr->expr_width()) + 1;
	    bool sign_flag = base->has_sign();
	    base = pad_to_width(base, use_wid, *this);
	    off_expr = pad_to_width(off_expr, use_wid, *this);
	    base = new NetEBAdd('+', base, off_expr, use_wid, sign_flag);
	    base->set_line(*this);
      } else if (base) {
	    delete off_expr;
      } else {
	    base = off_expr;
      }

      part.base = base;
      return true;
}

/*
 * The last index of a select of a multi-dimension packed array parameter
 * applies to the dimension after the prefix indices, as it does for a
 * variable. Return the range of that dimension, the width of each of its
 * elements, and the bit offset of the slice that the prefix indices select.
 * Any other parameter has only the range that calculate_param_range() finds.
 */
static bool calculate_param_slice(const LineInfo&line, Design*des,
				  NetScope*scope, ivl_type_t par_type,
				  long length,
				  const list<index_component_t>&indices,
				  long&par_msv, long&par_lsv,
				  long&slice_off, unsigned long&slice_wid)
{
      slice_off = 0;
      slice_wid = 1;
      if (!par_type || !par_type->packed()
	  || par_type->slice_dimensions().size() < 2)
	    return calculate_param_range(line, par_type, par_msv, par_lsv,
					 length);

	// Every index but the last is a constant prefix that picks one slice,
	// exactly as for a variable.
      list<long> prefix_indices;
      if (!evaluate_index_prefix(des, scope, prefix_indices, indices))
	    return false;

      const netranges_t dims = par_type->slice_dimensions();
      if (prefix_indices.size() >= dims.size()) {
	    cerr << line.get_fileline() << ": error: the number of indices ("
		 << indices.size()
		 << ") is greater than the number of dimensions ("
		 << dims.size()
		 << ")." << endl;
	    des->errors += 1;
	    return false;
      }
	// The last index selects within the dimension after the prefix.
      const netrange_t&last_dim = dims[prefix_indices.size()];
      par_msv = last_dim.get_msb();
      par_lsv = last_dim.get_lsb();
      return prefix_to_slice(dims, prefix_indices, par_lsv, slice_off,
			     slice_wid);
}

/*
 * Handle an index select of a multi-dimension packed array parameter, e.g.
 *
 *    localparam logic [0:63][3:0] MEM = '{ ... };
 *    assign o = MEM[idx];
 *
 * Unlike an ordinary packed vector, MEM[idx] selects a whole element (here a
 * 4-bit slice), not a single bit. The parameter value is a flat packed
 * constant, so this becomes a fixed-width part select of the flat value: for a
 * constant index we fold it directly, otherwise we build an indexed part
 * select over a NetEConstParam. For a packed array, slice_off is the bit
 * offset of the slice that any prefix indices select; the selected element
 * keeps the remaining dimensions as its width.
 *
 * The flat bit layout differs between packed and unpacked array parameters:
 *   - packed (packed_layout true): the value comes from a concatenation, so
 *     the element at index sel_v sits at bit (sel_v - lsb)*elem_w for an
 *     ascending-LSB range, mirroring an ordinary packed part select.
 *   - unpacked (packed_layout false): the value was flattened lowest-array-
 *     index first, so the element at index sel_v sits at bit
 *     (sel_v - min_index)*elem_w regardless of the declared range direction.
 */
NetExpr* PEIdent::elaborate_expr_param_slice_(const NetEConst*par_ex,
					      const NetScope*found_in,
					      long msb0, long lsb0,
					      unsigned long elem_w,
					      bool packed_layout,
					      NetExpr*sel,
					      perm_string name,
					      long slice_off) const
{
      long min_idx = (msb0 <= lsb0) ? msb0 : lsb0;
      long max_idx = (msb0 <= lsb0) ? lsb0 : msb0;

      if (debug_elaborate)
	    cerr << get_fileline() << ": debug: Calculate element select "
		 << name << "[" << *sel << "] element width " << elem_w
		 << " from " << (packed_layout ? "packed" : "unpacked")
		 << " range [" << msb0 << ":" << lsb0 << "]." << endl;

	// Constant index: fold to the selected element bits directly.
      if (const NetEConst*sel_c = dynamic_cast<NetEConst*>(sel)) {
	    long sel_v = sel_c->value().as_long();
	      // Canonical element index counting from the LSB end of the flat
	      // value.
	    long cidx = packed_layout
		  ? ((msb0 >= lsb0) ? (sel_v - lsb0) : (lsb0 - sel_v))
		  : (sel_v - min_idx);
	    bool index_in_range = cidx >= 0 && cidx <= max_idx - min_idx;
	    if (! sel_c->value().is_defined() || ! index_in_range) {
		  NetEConst*res = new NetEConst(verinum(verinum::Vx, elem_w, true));
		  res->set_line(*this);
		  return res;
	    }
	    long lsv = slice_off + cidx * (long)elem_w;
	    verinum result = param_part_select_bits(par_ex->value(), elem_w, lsv);
	    NetEConst*res = new NetEConst(result);
	    res->set_line(*this);
	    return res;
      }

	// Variable index: build an indexed part select over the flat value.
	// Normalize the outer index to a canonical element index, then scale
	// it up to a bit offset by the element width. The prefix indices
	// already moved the start of the slice by slice_off bits.
      long slice_off_elems = slice_off / (long)elem_w;
      NetExpr*base = packed_layout
	    ? normalize_variable_base(sel, msb0, lsb0, elem_w, msb0 > lsb0,
				      slice_off_elems)
	    : normalize_variable_base(sel, max_idx, min_idx, elem_w, true);
      base = scale_expr_by_const(base, elem_w);

      NetEConstParam*ptmp = new NetEConstParam(found_in, name, par_ex->value());
      ptmp->set_line(found_in->get_parameter_line_info(name));

      NetExpr*tmp = new NetESelect(ptmp, base, elem_w, IVL_SEL_IDX_UP);
      tmp->set_line(*this);
      return tmp;
}

/*
 * Add two non-negative bit-offset expressions, widening so the sum cannot
 * overflow. (make_add_expr() in netmisc.cc is file-static and not exported.)
 */
static NetExpr* add_offset_exprs(NetExpr*a, NetExpr*b)
{
      unsigned w = a->expr_width();
      if (b->expr_width() > w) w = b->expr_width();
      w += 1;
      a = pad_to_width(a, w, *a);
      b = pad_to_width(b, w, *b);
      NetEBAdd*res = new NetEBAdd('+', a, b, w, false);
      res->set_line(*a);
      return res;
}

/*
 * Handle an index select of a multi-dimension unpacked array parameter, e.g.
 *
 *    localparam logic [3:0] TBL [0:3][0:15] = '{ '{...}, ... };
 *    assign o = TBL[row][col];
 *
 * The value has been flattened row-major into a single packed constant (see
 * flatten_const_array_pattern() in net_design.cc). The path applies nsel index
 * expressions (1..ndim of them); index k selects along unpacked dimension k.
 * With canon_k = (i_k - min_k) and P_k the product of the sizes of the inner
 * dimensions (k+1..ndim-1), the flat bit offset of the selected element is
 * (sum_k canon_k*P_k)*base_w; writing stride_k = base_w*P_k that is
 * sum_k canon_k*stride_k. A partial select (nsel < ndim) keeps the remaining
 * dimensions, so its width is base_w * prod(size d for d>=nsel). All-constant
 * indices fold directly; a variable index builds a part select over the flat
 * NetEConstParam.
 */
NetExpr* PEIdent::elaborate_expr_param_uarray_(Design*des, NetScope*scope,
					       const NetEConst*par_ex,
					       const NetScope*found_in,
					       const netsarray_t*par_arr,
					       const name_component_t&name_tail,
					       bool need_const) const
{
      const netranges_t&udims = par_arr->static_dimensions();
      size_t ndim = udims.size();
      unsigned long base_w = par_arr->element_type()->packed_width();

      perm_string name = name_tail.name;
      size_t nsel = name_tail.index.size();
      if (nsel > ndim) {
	    cerr << get_fileline() << ": error: " << nsel
		 << " index expressions for array parameter " << name
		 << ", which has only " << ndim << " dimensions." << endl;
	    des->errors += 1;
	    return 0;
      }

	// stride[k] (in bits) = base_w * product of the inner-dimension sizes.
      std::vector<unsigned long> stride(ndim);
      unsigned long acc = base_w;
      for (size_t k = ndim ; k-- > 0 ; ) {
	    stride[k] = acc;
	    acc *= udims[k].width();
      }
	// Width of the slice left after consuming nsel dimensions.
      unsigned long result_w = base_w;
      for (size_t k = nsel ; k < ndim ; k += 1)
	    result_w *= udims[k].width();

      if (debug_elaborate)
	    cerr << get_fileline() << ": debug: Calculate " << nsel
		 << "-index element select of " << ndim << "-D unpacked array "
		 << name << ", element width " << result_w << "." << endl;

      NetExpr*off_expr = 0;         // runtime bit-offset accumulator
      long const_off = 0;           // constant bit-offset accumulator
      bool all_const = true;
      bool out_of_bounds = false;

      size_t k = 0;
      for (std::list<index_component_t>::const_iterator icur = name_tail.index.begin()
		 ; icur != name_tail.index.end() ; ++icur, ++k) {
	    ivl_assert(*this, icur->msb && !icur->lsb);
	    NetExpr*idx = elab_and_eval(des, scope, icur->msb, -1, need_const);
	    if (idx == 0) return 0;

	    long lo = udims[k].get_lsb();
	    long hi = udims[k].get_msb();
	    long mink = (lo <= hi) ? lo : hi;
	    long maxk = (lo <= hi) ? hi : lo;

	    if (const NetEConst*idx_c = dynamic_cast<NetEConst*>(idx)) {
		  if (!idx_c->value().is_defined()) {
			out_of_bounds = true;
		  } else {
			long v = idx_c->value().as_long();
			if (v < mink || v > maxk)
			      out_of_bounds = true;
			else
			      const_off += (v - mink) * (long)stride[k];
		  }
		  delete idx;
	    } else {
		  all_const = false;
		    // canonical (idx - mink), then scaled up by the stride.
		  NetExpr*canon = normalize_variable_base(idx, maxk, mink,
							  stride[k], true);
		  canon = scale_expr_by_const(canon, stride[k]);
		  off_expr = off_expr ? add_offset_exprs(off_expr, canon) : canon;
	    }
      }

	// All-constant index: fold to the selected element bits directly.
      if (all_const) {
	    if (out_of_bounds) {
		  if (warn_ob_select)
			cerr << get_fileline() << ": warning: Constant index "
			     << "out of bounds for array parameter " << name
			     << "; replacing with a constant 'bx." << endl;
		  NetEConst*res = new NetEConst(verinum(verinum::Vx,
							(unsigned)result_w, true));
		  res->set_line(*this);
		  return res;
	    }
	    verinum result = param_part_select_bits(par_ex->value(),
						    (long)result_w, const_off);
	    NetEConst*res = new NetEConst(result);
	    res->set_line(*this);
	    return res;
      }

	// Variable index: fold the constant part of the offset in, then build
	// an indexed part select of the fixed element width over the flat value.
      if (const_off != 0) {
	    unsigned cw = 1;
	    for (long t = const_off ; t > 0 ; t >>= 1) cw += 1;
	    NetEConst*c = new NetEConst(verinum((uint64_t)const_off, cw));
	    c->set_line(*this);
	    off_expr = off_expr ? add_offset_exprs(off_expr, c) : c;
      }

      NetEConstParam*ptmp = new NetEConstParam(found_in, name, par_ex->value());
      ptmp->set_line(found_in->get_parameter_line_info(name));

      NetExpr*tmp = new NetESelect(ptmp, off_expr, (unsigned)result_w,
				   IVL_SEL_IDX_UP);
      tmp->set_line(*this);
      return tmp;
}

NetExpr* PEIdent::elaborate_expr_param_bit_(Design*des, NetScope*scope,
					    const NetExpr*par,
					    const NetScope*found_in,
					    ivl_type_t par_type,
					    const name_component_t&name_tail,
                                            bool need_const) const
{
      const NetEConst*par_ex = dynamic_cast<const NetEConst*> (par);
      ivl_assert(*this, par_ex);

      ivl_assert(*this, !name_tail.index.empty());

      perm_string name = name_tail.name;

	// In TBL[row][col][bit], only the first ndim indices address the
	// array; bit arr [2][3] has no trailing element select.
      NetExpr::Ptr element;
      if (const auto*par_arr = dynamic_cast<const netuarray_t*>(par_type)) {
	    size_t ndim = par_arr->static_dimensions().size();
	    if (name_tail.index.size() == ndim + 1) {
		  name_component_t prefix = name_tail;
		  prefix.index.pop_back();
		  element.reset(elaborate_expr_param_uarray_(des, scope, par_ex,
							     found_in, par_arr,
							     prefix, need_const));
		  if (!element) return nullptr;
		  par_type = par_arr->element_type();
	    } else if (ndim > 1) {
		  return elaborate_expr_param_uarray_(des, scope, par_ex,
						      found_in, par_arr,
						      name_tail, need_const);
	    }
      }

      const index_component_t&index_tail = name_tail.index.back();
      ivl_assert(*this, index_tail.msb);
      ivl_assert(*this, !index_tail.lsb);

      NetExpr*sel = elab_and_eval(des, scope, index_tail.msb, -1, need_const);
      if (sel == 0) return 0;

      if ((sel->expr_type() == IVL_VT_REAL) ||
          (sel->expr_type() == IVL_VT_STRING)) {
	    cerr << get_fileline() << ": error: Index expression for "
	         << name << "[" << *sel
	         << "] cannot be a ";
	    if (sel->expr_type() == IVL_VT_REAL) cerr << "real";
	    else cerr << "string";
	    cerr << " value." << endl;
	    des->errors += 1;
	    return 0;
      }

	// Select within the element so an out-of-range variable bit index
	// cannot reach the adjacent element of the flattened parameter.
      if (element) {
	    long msb, lsb;
	    if (!calculate_param_range(*this, par_type, msb, lsb,
				       element->expr_width())) {
		  delete sel;
		  return nullptr;
	    }
	    bool two_state = par_type->base_type() == IVL_VT_BOOL;
	    if (const auto*idx = dynamic_cast<const NetEConst*>(sel)) {
		  long bit;
		  if (!idx->value().try_long(bit) || bit < min(msb, lsb)
		      || bit > max(msb, lsb)) {
			delete sel;
			NetEConst*res = two_state ? make_const_0(1) : make_const_x(1);
			res->set_line(*this);
			return res;
		  }
	    }
	      // A fully defined constant has type BOOL even for a logic
	      // element. The bit select can still produce X at run time.
	    sel = normalize_variable_base(sel, msb, lsb, 1, true);
	    NetExpr*res = new NetESelect(element.release(), sel, 1,
					 &netvector_t::scalar_logic);
	    res->set_line(*this);
	    if (two_state) res = cast_to_int2(res, 1);
	    eval_expr(res);
	    return res;
      }

	// A bit select of a string parameter selects a character, as for a
	// string variable: index 0 is the leftmost character, and an index
	// out of range gives 8'h00.
      if (par_ex->expr_type() == IVL_VT_STRING) {
	    const verinum&par_v = par_ex->value();
	    if (const NetEConst*sel_c = dynamic_cast<NetEConst*>(sel)) {
		  long nchar = par_v.len() / 8;
		  long idx = sel_c->value().is_defined() ?
			sel_c->value().as_long() : -1;
		  verinum ch (verinum::V0, 8);
		  if (idx >= 0 && idx < nchar) {
			unsigned base = (nchar - 1 - idx) * 8;
			for (unsigned bit = 0 ; bit < 8 ; bit += 1)
			      ch.set(bit, par_v[base + bit]);
		  }
		  delete sel;
		  NetEConst*res = new NetEConst(ch);
		  res->set_line(*this);
		  return res;
	    }
	    NetECString*ptmp = new NetECString(par_v.as_string(true));
	    ptmp->set_line(found_in->get_parameter_line_info(name));
	    NetESelect*res = new NetESelect(ptmp, sel, 8);
	    res->set_line(*this);
	    return res;
      }

	// An index select of an array parameter selects a whole element, not
	// a single bit. This applies to a multi-dimension packed array,
	// e.g. localparam logic [0:63][3:0] MEM = '{...}, and to an
	// unpacked array, e.g. localparam logic [3:0] MEM [0:63] = '{...}
	// (whose value has been flattened to the packed-equivalent constant).
	// The selected element keeps the remaining dimensions as its width.
      if (par_type && par_type->packed()
	  && par_type->slice_dimensions().size() > 1) {
	    long msb0, lsb0, slice_off;
	    unsigned long elem_w;
	    if (!calculate_param_slice(*this, des, scope, par_type,
				       par_ex->value().len(), name_tail.index,
				       msb0, lsb0, slice_off, elem_w))
		  return 0;
	    return elaborate_expr_param_slice_(par_ex, found_in, msb0, lsb0,
					       elem_w, true, sel, name,
					       slice_off);
      }
      if (const netsarray_t*par_arr = dynamic_cast<const netsarray_t*>(par_type)) {
	    if (!dynamic_cast<const netparray_t*>(par_arr)) {
		  const netranges_t&udims = par_arr->static_dimensions();
		  long msb0 = udims[0].get_msb();
		  long lsb0 = udims[0].get_lsb();
		  unsigned long elem_w = par_arr->element_type()->packed_width();
		  return elaborate_expr_param_slice_(par_ex, found_in,
						     msb0, lsb0, elem_w,
						     false, sel, name);
	    }
      }

      long par_msv, par_lsv;
      if(! calculate_param_range(*this, par_type, par_msv, par_lsv,
				 par_ex->value().len())) return 0;

      if (debug_elaborate)
	    cerr << get_fileline() << ": debug: Calculate bit select "
		 << name << "[" << *sel << "] from range ["
		 << par_msv << ":" << par_lsv << "]." << endl;

	// Handle the special case that the selection is constant. In this
	// case, just precalculate the entire constant result.
      if (const NetEConst*sel_c = dynamic_cast<NetEConst*> (sel)) {
	      // Special case: If the bit select is constant and not fully
	      // defined, then we know that the result must be 1'bx.
	    if (! sel_c->value().is_defined()) {
		  if (warn_ob_select) {
			cerr << get_fileline() << ": warning: "
			        "Constant undefined bit select ["
			     << sel_c->value() << "] for parameter '"
			     << name << "'." << endl;
			cerr << get_fileline() << ":        : "
			        "Replacing select with a constant 1'bx."
			     << endl;
		  }
		  NetEConst*res = make_const_x(1);
		  res->set_line(*this);
		  return res;
	    }
	      // Calculate the canonical index value.
	    long sel_v = sel_c->value().as_long();
	    if (par_msv >= par_lsv) sel_v -= par_lsv;
	    else sel_v = par_lsv - sel_v;

	      // Select a bit from the parameter.
	    verinum par_v = par_ex->value();
	    verinum::V rtn = verinum::Vx;

	      // A constant in range select.
	    if ((sel_v >= 0) && ((unsigned long) sel_v < par_v.len())) {
		  rtn = par_v[sel_v];
	      // An unsized after select.
	    } else if ((sel_v >= 0) && (! par_v.has_len())) {
		  if (par_v.has_sign()) rtn = par_v[par_v.len()-1];
		  else rtn = verinum::V0;
	    } else if (warn_ob_select) {
		  cerr << get_fileline() << ": warning: "
		          "Constant bit select [" << sel_c->value().as_long()
		       << "] is ";
		  if (sel_v < 0) cerr << "before ";
		  else cerr << "after ";
		  cerr << name << "[";
		  if (par_v.has_len()) cerr << par_msv;
		  else cerr << "<inf>";
		  cerr << ":" << par_lsv << "]." << endl;
		  cerr << get_fileline() << ":        : "
		          "Replacing select with a constant 1'bx." << endl;
	    }
	    NetEConst*res = new NetEConst(verinum(rtn, 1));
	    res->set_line(*this);
	    return res;
      }

      sel = normalize_variable_base(sel, par_msv, par_lsv, 1, true);

	/* Create a parameter reference for the variable select. */
      NetEConstParam*ptmp = new NetEConstParam(found_in, name, par_ex->value());
      ptmp->set_line(found_in->get_parameter_line_info(name));

      NetExpr*tmp = new NetESelect(ptmp, sel, 1);
      tmp->set_line(*this);
      return tmp;
}

NetExpr* PEIdent::elaborate_expr_param_part_(Design*des, NetScope*scope,
					     const NetExpr*par,
					     const NetScope*,
					     ivl_type_t par_type,
                                             unsigned expr_wid) const
{
      long msv, lsv;
      bool parts_defined_flag;
      calculate_parts_(des, scope, msv, lsv, parts_defined_flag);

      const NetEConst*par_ex = dynamic_cast<const NetEConst*> (par);
      ivl_assert(*this, par_ex);


      long par_msv, par_lsv, slice_off;
      unsigned long slice_wid;
      if (! calculate_param_slice(*this, des, scope, par_type,
				  par_ex->value().len(), path_.back().index,
				  par_msv, par_lsv, slice_off, slice_wid))
	    return 0;

      if (! parts_defined_flag) {
	    if (warn_ob_select) {
		  const index_component_t&psel = path_.back().index.back();
		  perm_string name = peek_tail_name(path_);
		  cerr << get_fileline() << ": warning: "
		          "Undefined part select [" << *(psel.msb) << ":"
		       << *(psel.lsb) << "] for parameter '" << name
		       << "'." << endl;
		  cerr << get_fileline() << ":        : "
		          "Replacing select with a constant 'bx." << endl;
	    }

	    verinum val(verinum::Vx, expr_wid, true);
	    NetEConst*tmp = new NetEConst(val);
	    tmp->set_line(*this);
	    return tmp;
      }

	// Notice that the par_msv is not used in this function other
	// than for this test. It is used to tell the direction that
	// the bits are numbers, so that we can make sure the
	// direction matches the part select direction. After that,
	// we only need the par_lsv.
      if ((msv>lsv && par_msv<par_lsv) || (msv<lsv && par_msv>=par_lsv)) {
	    perm_string name = peek_tail_name(path_);
	    cerr << get_fileline() << ": error: Part select " << name
		 << "[" << msv << ":" << lsv << "] is out of order." << endl;
	    des->errors += 1;
	    return 0;
      }

	// The range counts elements of the last dimension, each slice_wid
	// bits wide.
      long elem_count = 1 + labs(msv-lsv);
      long wid = elem_count * slice_wid;

	// Watch out for reversed bit numbering. We're making
	// the part select from LSB to MSB.
      long base;
      if (par_msv < par_lsv) {
	    base = par_lsv - lsv;
      } else {
	    base = lsv - par_lsv;
      }
	// Convert the element offset into a bit offset within the slice.
      base = slice_off + base * slice_wid;

      if (warn_ob_select) {
	    if (base < 0) {
		  perm_string name = peek_tail_name(path_);
		  cerr << get_fileline() << ": warning: Part select "
		       << "[" << msv << ":" << lsv << "] is selecting "
		          "before the parameter " << name << "[";
		  if (par_ex->value().has_len()) cerr << par_msv;
		  else cerr << "<inf>";
		  cerr << ":" << par_lsv << "]." << endl;
		  cerr << get_fileline() << ":        : Replacing "
		          "the out of bound bits with 'bx." << endl;
	    }
	    if (par_ex->value().has_len() &&
                (base+wid > (long)par->expr_width())) {
		  perm_string name = peek_tail_name(path_);
		  cerr << get_fileline() << ": warning: Part select "
		       << name << "[" << msv << ":" << lsv << "] is selecting "
		          "after the parameter " << name << "[" << par_msv
		       << ":" << par_lsv << "]." << endl;
		  cerr << get_fileline() << ":        : Replacing "
		          "the out of bound bits with 'bx." << endl;
	    }
      }

      verinum result = param_part_select_bits(par_ex->value(), wid, base);
      NetEConst*result_ex = new NetEConst(result);
      result_ex->set_line(*this);

      return result_ex;
}

static void warn_param_ob(long par_msv, long par_lsv, bool defined,
                          long par_base, unsigned long wid, long pwid,
                          const LineInfo *info, perm_string name, bool up)
{
      long par_max;

      if (defined) {
	    if (par_msv < par_lsv) par_max = par_lsv-par_msv;
	     else par_max = par_msv-par_lsv;
      } else {
	    if (pwid < 0) par_max = integer_width;
	    else par_max = pwid;
      }

	/* Is this a select before the start of the parameter? */
      if (par_base < 0) {
	    cerr << info->get_fileline() << ": warning: " << name << "["
	         << par_base;
	    if (up) cerr << "+:";
	    else cerr << "-:";
	    cerr << wid << "] is selecting before vector." << endl;
      }

	/* Is this a select after the end of the parameter? */
      if (par_base + (long)wid - 1 > par_max) {
	    cerr << info->get_fileline() << ": warning: " << name << "["
	         << par_base;
	    if (up) cerr << "+:";
	    else cerr << "-:";
	    cerr << wid << "] is selecting after vector." << endl;
      }
}

NetExpr* PEIdent::elaborate_expr_param_idx_up_do_(Design*des, NetScope*scope,
					       const NetExpr*par,
					       const NetScope*found_in,
					       ivl_type_t par_type,
					       bool up, bool need_const) const
{
      const NetEConst*par_ex = dynamic_cast<const NetEConst*> (par);
      ivl_assert(*this, par_ex);

      long par_msv, par_lsv, slice_off;
      unsigned long slice_wid;
      if (! calculate_param_slice(*this, des, scope, par_type,
				  par_ex->value().len(), path_.back().index,
				  par_msv, par_lsv, slice_off, slice_wid))
	    return 0;

      NetExpr*base = calculate_up_do_base_(des, scope, need_const);
      if (base == 0) return 0;

	// Use the part select width already calculated by test_width().
	// The width in the select counts elements of the last dimension,
	// each slice_wid bits wide.
      unsigned long wid = min_width_;
      unsigned long elem_count = wid / slice_wid;

      perm_string name = peek_tail_name(path_);

      if (debug_elaborate)
	    cerr << get_fileline() << ": debug: Calculate part select "
		 << name << "[" << *base << (up ? "+:" : "-:") << wid
		 << "] from range "
		 << "[" << par_msv << ":" << par_lsv << "]." << endl;

      if ((base->expr_type() == IVL_VT_REAL) ||
          (base->expr_type() == IVL_VT_STRING)) {
	    cerr << get_fileline() << ": error: Indexed part select base "
	            "expression for " << name << "[" << *base
	         << (up ? "+:" : "-:") << wid
	         << "] cannot be a ";
	    if (base->expr_type() == IVL_VT_REAL) cerr << "real";
	    else cerr << "string";
	    cerr << " value." << endl;
	    des->errors += 1;
	    return 0;
      }

	// Handle the special case that the base is constant. In this
	// case, just precalculate the entire constant result.
      if (const NetEConst*base_c = dynamic_cast<NetEConst*> (base)) {
	    if (! base_c->value().is_defined()) {
		  NetEConst *ex;
		  ex = new NetEConst(verinum(verinum::Vx, wid, true));
		  ex->set_line(*this);
		  if (warn_ob_select) {
			cerr << get_fileline() << ": warning: " << name
			     << "['bx" << (up ? "+" : "-") << ":" << wid
			     << "] is always outside vector." << endl;
		  }
		  return ex;
	    }
	    long lsv = base_c->value().as_long();
	    long par_base = par_lsv;
	    if (!up)
		  par_base += elem_count - 1;

	      // Watch out for reversed bit numbering. We're making
	      // the part select from LSB to MSB.
	    if (par_msv < par_lsv) {
		  par_base = lsv;
		  lsv = par_lsv;
		  if (up)
			lsv -= elem_count - 1;
	    }

	    if (warn_ob_select) {
                  bool defined = true;
		    // Check to see if the parameter has a defined range.
                  if (par_type == 0) {
			defined = false;
                  }
		    // Get the parameter values width.
                  long pwid = -1;
                  if (par_ex->has_width()) pwid = par_ex->expr_width()-1;
                  warn_param_ob(par_msv, par_lsv, defined, lsv-par_base,
                                elem_count, pwid, this, name, up);
	    }

	      // Convert the element offset into a bit offset within the slice.
	    long base_bit = slice_off + (lsv-par_base) * slice_wid;
	    verinum result = param_part_select_bits(par_ex->value(), wid,
						    base_bit);
	    NetEConst*result_ex = new NetEConst(result);
	    result_ex->set_line(*this);
	    return result_ex;
      }

	// Normalize the variable base to an element offset, then scale it to
	// a bit offset. The prefix indices already moved the start of the
	// slice by slice_off bits.
      long slice_off_elems = slice_off / (long)slice_wid;
      base = normalize_variable_base(base, par_msv, par_lsv, elem_count, up,
				     slice_off_elems);
      if (slice_wid > 1)
	    base = scale_expr_by_const(base, slice_wid);

	/* Create a parameter reference for the variable select. */
      NetEConstParam*ptmp = new NetEConstParam(found_in, name, par_ex->value());
      ptmp->set_line(found_in->get_parameter_line_info(name));

      NetExpr*tmp = new NetESelect(ptmp, base, wid, up ? IVL_SEL_IDX_UP : IVL_SEL_IDX_DOWN);
      tmp->set_line(*this);
      return tmp;
}

NetExpr* PEIdent::elaborate_expr_param_or_specparam_(Design*des,
						     NetScope*scope,
						     const NetExpr*par,
						     NetScope*found_in,
						     ivl_type_t par_type,
						     unsigned expr_wid,
						     unsigned flags) const
{
      bool need_const = NEED_CONST & flags;

      if (need_const && !(ANNOTATABLE & flags)) {
            perm_string name = peek_tail_name(path_);
            if (found_in->make_parameter_unannotatable(name)) {
		  cerr << get_fileline() << ": error: specparam '" << name
		       << "' cannot be used in a constant expression." << endl;
		  des->errors += 1;
		    // Allow the assignment to happen to check more code.
            }
      }

      return elaborate_expr_param_(des, scope, par, found_in, par_type,
			           expr_wid, flags);
}


/*
 * Handle the case that the identifier is a parameter reference. The
 * parameter expression has already been located for us (as the par
 * argument) so we just need to process the sub-expression.
 */
NetExpr* PEIdent::elaborate_expr_param_(Design*des,
					NetScope*scope,
					const NetExpr*par,
					const NetScope*found_in,
					ivl_type_t par_type,
					unsigned expr_wid, unsigned flags) const
{
      bool need_const = NEED_CONST & flags;

      if (debug_elaborate) {
	    cerr << get_fileline() << ": " << __func__ << ": "
		 << "Parameter: " << path_ << endl;
	    if (par_type)
		  cerr << get_fileline() << ": " << __func__ << ": "
		       << "par_type: " << *par_type << endl;
	    else
		  cerr << get_fileline() << ": " << __func__ << ": "
		       << "par_type: <nil>" << endl;
      }

      const name_component_t&name_tail = path_.back();
      index_component_t::ctype_t use_sel = index_component_t::SEL_NONE;
      if (!name_tail.index.empty())
	    use_sel = name_tail.index.back().sel;

      if (par->expr_type() == IVL_VT_REAL &&
          use_sel != index_component_t::SEL_NONE) {
	    perm_string name = peek_tail_name(path_);
	    cerr << get_fileline() << ": error: "
	         << "can not select part of real parameter: " << name << endl;
	    des->errors += 1;
	    return 0;
      }

      ivl_assert(*this, use_sel != index_component_t::SEL_BIT_LAST);

      if (use_sel == index_component_t::SEL_BIT)
	    return elaborate_expr_param_bit_(des, scope, par, found_in,
					     par_type, name_tail, need_const);

      if (use_sel == index_component_t::SEL_PART)
	    return elaborate_expr_param_part_(des, scope, par, found_in,
					      par_type, expr_wid);

      if (use_sel == index_component_t::SEL_IDX_UP)
	    return elaborate_expr_param_idx_up_do_(des, scope, par, found_in,
						par_type, true, need_const);

      if (use_sel == index_component_t::SEL_IDX_DO)
	    return elaborate_expr_param_idx_up_do_(des, scope, par, found_in,
						par_type, false, need_const);

      NetExpr*tmp = 0;

      const NetEConstEnum*etmp = dynamic_cast<const NetEConstEnum*>(par);
      if (etmp) {
	    if (debug_elaborate)
		  cerr << get_fileline() << ": debug: "
		       << "Elaborate parameter <" << path_
		       << "> as enumeration constant." << *etmp << endl;
	    tmp = etmp->dup_expr();
      } else {
	    perm_string name = peek_tail_name(path_);

	      /* No bit or part select. Make the constant into a
		 NetEConstParam or NetECRealParam as appropriate. */
	    const NetEConst*ctmp = dynamic_cast<const NetEConst*>(par);
	    if (ctmp) {
                  verinum cvalue = ctmp->value();
                  if (cvalue.has_len())
			cvalue.has_sign(signed_flag_);
                  cvalue = cast_to_width(cvalue, expr_wid);
		  tmp = new NetEConstParam(found_in, name, cvalue);
		  tmp->cast_signed(signed_flag_);
		  tmp->set_line(*par);

		  if (debug_elaborate)
			cerr << get_fileline() << ": debug: "
			     << "Elaborate parameter <" << name
			     << "> as constant " << *tmp << endl;
	    }

	    const NetECReal*rtmp = dynamic_cast<const NetECReal*>(par);
	    if (rtmp) {
		  tmp = new NetECRealParam(found_in, name, rtmp->value());
		  tmp->set_line(*par);

		  if (debug_elaborate)
			cerr << get_fileline() << ": debug: "
			     << "Elaborate parameter <" << name
			     << "> as constant " << *tmp << endl;
	    }
	      /* The numeric parameter value needs to have the file and line
	       * information for the actual parameter not the expression. */
	    ivl_assert(*this, tmp);
	    tmp->set_line(found_in->get_parameter_line_info(name));
      }

      return tmp;
}

/*
 * Handle a member select of a parameter of a packed struct type, or of
 * an element of an array of such structs, e.g. P.hdr or TBL[idx].hdr.
 * The member is selected from the parameter value (or from the selected
 * element) in the same way as from a variable.
 */
NetExpr* PEIdent::elaborate_expr_param_member_(Design*des, NetScope*scope,
					       const symbol_search_results&sr,
					       bool need_const) const
{
      const name_component_t&head = sr.path_head.back();

	// The indices of the parameter, if any, must select a single
	// struct element.
      symbol_search_results head_sr = sr;
      head_sr.path_tail.clear();
      unsigned int head_depth = 0;
      ivl_type_t head_type = resolve_type_(des, head_sr, head_depth);
      const netstruct_t*struct_type = nullptr;
      if (head_depth == 0)
	    struct_type = dynamic_cast<const netstruct_t*>(head_type);
      for (const index_component_t&idx : head.index) {
	    if (idx.sel != index_component_t::SEL_BIT)
		  struct_type = nullptr;
      }

      const NetEConst*par_ex = dynamic_cast<const NetEConst*>(sr.par_val);
      if (!struct_type || !par_ex) {
	    cerr << get_fileline() << ": error: Parameter name "
		 << sr.path_head << " can't have member names ("
		 << sr.path_tail << ")." << endl;
	    des->errors += 1;
	    return 0;
      }

      if (! struct_type->packed()) {
	    cerr << get_fileline() << ": sorry: "
		 << "Unpacked structures not supported here." << endl;
	    des->errors += 1;
	    return 0;
      }

      unsigned long off;
      unsigned long use_width;
      ivl_type_t member_type;
      bool out_of_range;
      if (!calculate_struct_member_part(this, des, scope, struct_type,
					head.name, sr.path_tail, off,
					use_width, member_type, out_of_range))
	    return 0;

      if (out_of_range) {
	    NetEConst*tmp = make_const_x(use_width);
	    tmp->set_line(*this);
	    return tmp;
      }

	// Select the element, if there are indices.
      NetExpr*elem = 0;
      const NetEConst*elem_c = par_ex;
      if (!head.index.empty()) {
	    elem = elaborate_expr_param_bit_(des, scope, par_ex, sr.scope,
					     sr.type, head, need_const);
	    if (!elem) return 0;
	    elem_c = dynamic_cast<NetEConst*>(elem);
      }

	// If the element is a constant, select the member bits now. A
	// whole enum member keeps its enum type.
      if (elem_c) {
	    verinum val = param_part_select_bits(elem_c->value(), use_width,
						 off);
	    const netenum_t*enum_type = dynamic_cast<const netenum_t*>(member_type);
	    NetEConst*tmp;
	    if (enum_type
		&& use_width == (unsigned long)enum_type->packed_width())
		  tmp = new NetEConstEnum(perm_string(), enum_type, val);
	    else
		  tmp = new NetEConst(val);
	    tmp->set_line(*this);
	    delete elem;
	    return tmp;
      }

	// Otherwise the element is a part select of the parameter value with
	// a variable base. Select the member with that base plus the offset
	// of the member instead.
      const NetESelect*elem_sel = dynamic_cast<NetESelect*>(elem);
      ivl_assert(*this, elem_sel);
      NetExpr*base = elem_sel->select()->dup_expr();
      if (off != 0)
	    base = add_offset_exprs(base, make_const_val(off));
      NetESelect*tmp = new NetESelect(elem_sel->sub_expr()->dup_expr(), base,
				      use_width, member_type);
      tmp->set_line(*this);
      delete elem;
      return tmp;
}

/*
 * Handle word selects of vector arrays.
 */
NetExpr* PEIdent::elaborate_expr_net_word_(Design*des, NetScope*scope,
					   NetNet*net, NetScope*found_in,
                                           unsigned expr_wid,
					   unsigned flags) const
{
      bool need_const = NEED_CONST & flags;

      const name_component_t&name_tail = path_.back();

      if (debug_elaborate) {
	    cerr << get_fileline() << ": PEIdent::elaborate_net_word_: "
		 << "expr_wid=" << expr_wid
		 << ", net->get_scalar()==" << (net->get_scalar()?"true":"false")
		 << endl;
      }

	// Special case: This is the entire array, and the elaboration context
	// permits references to complete unpacked arrays.
      if (name_tail.index.empty()
	  && ((SYS_TASK_ARG | WHOLE_VARIABLE) & flags)) {
	    auto result = new NetESignal(net, 0);
	    result->set_line(*this);
	    return result;
      }

      if (name_tail.index.empty()) {
	    cerr << get_fileline() << ": error: Array " << path()
		 << " needs an array index here." << endl;
	    des->errors += 1;
	    return 0;
      }

	// Make sure there are enough indices to address an array element.
      if (name_tail.index.size() < net->unpacked_dimensions()) {
	    cerr << get_fileline() << ": error: Array " << path()
		 << " needs " << net->unpacked_dimensions() << " indices,"
		 << " but got only " << name_tail.index.size() << "." << endl;
	    des->errors += 1;
	    return 0;
      }

	// Evaluate all the index expressions into an
	// "unpacked_indices" array.
      list<NetExpr*>unpacked_indices;
      list<long> unpacked_indices_const;
      indices_flags idx_flags;
      indices_to_expressions(des, scope, this,
			     name_tail.index, net->unpacked_dimensions(),
			     need_const,
			     idx_flags,
			     unpacked_indices,
			     unpacked_indices_const);

      NetExpr*canon_index = 0;
      if (idx_flags.invalid) {
	    // Nothing to do.

      } else if (idx_flags.undefined) {
	    cerr << get_fileline() << ": warning: "
		 << "returning " << default_word_name(net)
		 << " for undefined array access "
		 << net->name() << as_indices(unpacked_indices)
		 << "." << endl;

      } else if (idx_flags.variable) {
	    ivl_assert(*this, unpacked_indices.size() == net->unpacked_dimensions());
	    canon_index = normalize_variable_unpacked(net, unpacked_indices);

      } else {
	    ivl_assert(*this, unpacked_indices_const.size() == net->unpacked_dimensions());
	    canon_index = normalize_variable_unpacked(net, unpacked_indices_const);

	    if (canon_index == 0) {
		  cerr << get_fileline() << ": warning: "
		       << "returning " << default_word_name(net)
		       << " for out of bounds array access "
		       << net->name() << as_indices(unpacked_indices_const)
		       << "." << endl;
	    }
      }

      if (canon_index == 0) {
	    NetEConst*xxx = make_default_word(net, net->vector_width());
	    xxx->set_line(*this);
	    return xxx;
      }
      canon_index->set_line(*this);

      NetESignal*res = new NetESignal(net, canon_index);
      res->set_line(*this);

	// Detect that the word has a bit/part select as well.

      index_component_t::ctype_t word_sel = index_component_t::SEL_NONE;
      if (name_tail.index.size() > net->unpacked_dimensions())
	    word_sel = name_tail.index.back().sel;

      if (net->get_scalar() &&
          word_sel != index_component_t::SEL_NONE) {
	    cerr << get_fileline() << ": error: can not select part of ";
	    if (res->expr_type() == IVL_VT_REAL) cerr << "real";
	    else cerr << "scalar";
	    cerr << " array word: " << net->name()
		 << as_indices(unpacked_indices) << endl;
	    des->errors += 1;
	    delete res;
	    return 0;
      }

      if (word_sel == index_component_t::SEL_PART)
	    return elaborate_expr_net_part_(des, scope, res, found_in,
                                            expr_wid);

      if (word_sel == index_component_t::SEL_IDX_UP)
	    return elaborate_expr_net_idx_up_do_(des, scope, res, found_in,
                                              true, need_const);

      if (word_sel == index_component_t::SEL_IDX_DO)
	    return elaborate_expr_net_idx_up_do_(des, scope, res, found_in,
                                              false, need_const);

      if (word_sel == index_component_t::SEL_BIT)
	    return elaborate_expr_net_bit_(des, scope, res, found_in,
                                           need_const);

      ivl_assert(*this, word_sel == index_component_t::SEL_NONE);

      return res;
}

/*
 * Handle part selects of NetNet identifiers.
 */
NetExpr* PEIdent::elaborate_expr_net_part_(Design*des, NetScope*scope,
				           NetESignal*net, NetScope*,
                                           unsigned expr_wid) const
{
      if (net->sig()->data_type() == IVL_VT_STRING) {
	    cerr << get_fileline() << ": error: Cannot take the part select of a string ('"
	         << net->name() << "')." << endl;
	    des->errors += 1;
	    return 0;
      }

      if (net->sig()->darray_type()) {
	    cerr << get_fileline() << ": sorry: "
		 << "a slice of " << net->name()
		 << " is only supported where a queue is expected." << endl;
	    des->errors += 1;
	    return 0;
      }

      list<long> prefix_indices;
      bool rc = calculate_packed_indices_(des, scope, net->sig(), prefix_indices);
      if (!rc)
	    return 0;

      long msv, lsv;
      bool parts_defined_flag;
      calculate_parts_(des, scope, msv, lsv, parts_defined_flag);

	/* But wait... if the part select expressions are not fully
	   defined, then fall back on the tested width. */
      if (!parts_defined_flag) {
	    if (warn_ob_select) {
		  const index_component_t&psel = path_.back().index.back();
		  cerr << get_fileline() << ": warning: "
		          "Undefined part select [" << *(psel.msb) << ":"
		       << *(psel.lsb) << "] for ";
		  if (net->word_index()) cerr << "array word";
		  else cerr << "vector";
		  cerr << " '" << net->name();
		  if (net->word_index()) cerr << "[]";
		  cerr << "'." << endl;
		  cerr << get_fileline() << ":        : "
		          "Replacing select with a constant 'bx." << endl;
	    }

	    NetEConst*tmp = new NetEConst(verinum(verinum::Vx, expr_wid, true));
	    tmp->set_line(*this);
	    return tmp;
      }
      long sb_lsb, sb_msb;
      if (prefix_indices.size()+1 < net->sig()->packed_dims().size()) {
	      // Here we have a slice that doesn't have enough indices
	      // to get to a single slice. For example:
	      //    wire [9:0][5:1] foo
	      //      ... foo[4:3] ...
	      // Make this work by finding the indexed slices and
	      // creating a generated slice that spans the whole
	      // range.
	    unsigned long lwid, mwid;
	    bool lrc, mrc;
	    lrc = net->sig()->sb_to_slice(prefix_indices, lsv, sb_lsb, lwid);
	    mrc = net->sig()->sb_to_slice(prefix_indices, msv, sb_msb, mwid);
	    if (!mrc || !lrc) {
		  cerr << get_fileline() << ": error: ";
		  cerr << "Part-select [" << msv << ":" << lsv;
		  cerr << "] exceeds the declared bounds for ";
		  cerr << net->sig()->name();
		  if (net->sig()->unpacked_dimensions() > 0) cerr << "[]";
		  cerr << "." << endl;
		  des->errors += 1;
		  return 0;
	    }
	    ivl_assert(*this, lwid == mwid);
	    sb_msb += mwid - 1;
      } else {
	      // This case, the prefix indices are enough to index
	      // down to a single bit/slice.
	    ivl_assert(*this, prefix_indices.size()+1 == net->sig()->packed_dims().size());
	    sb_lsb = net->sig()->sb_to_idx(prefix_indices, lsv);
	    sb_msb = net->sig()->sb_to_idx(prefix_indices, msv);
      }

      if (sb_msb < sb_lsb) {
	    cerr << get_fileline() << ": error: part select " << net->name();
	    if (net->word_index()) cerr << "[]";
	    cerr << "[" << msv << ":" << lsv << "] is out of order." << endl;
	    des->errors += 1;
	      //delete lsn;
	      //delete msn;
	    return net;
      }

      if (warn_ob_select) {
	    if ((sb_lsb >= (signed) net->vector_width()) ||
	        (sb_msb >= (signed) net->vector_width())) {
		  cerr << get_fileline() << ": warning: "
		          "Part select " << "[" << msv << ":" << lsv
		       << "] is selecting after the ";
		  if (net->word_index()) cerr << "array word ";
		  else cerr << "vector ";
		  cerr << net->name();
		  if (net->word_index()) cerr << "[]";
		  cerr << "[" << net->msi() << ":" << net->lsi() << "]."
		       << endl;
		  cerr << get_fileline() << ":        : "
		       << "Replacing the out of bound bits with 'bx." << endl;
	    }
	    if ((sb_msb < 0) || (sb_lsb < 0)) {
		  cerr << get_fileline() << ": warning: "
		          "Part select " << "[" << msv << ":" << lsv
		       << "] is selecting before the ";
		  if (net->word_index()) cerr << "array word ";
		  else cerr << "vector ";
		  cerr << net->name();
		  if (net->word_index()) cerr << "[]";
		  cerr << "[" << net->msi() << ":" << net->lsi() << "]."
		       << endl;
		  cerr << get_fileline() << ":        : "
		          "Replacing the out of bound bits with 'bx." << endl;
	    }
      }

      unsigned long wid = sb_msb - sb_lsb + 1;

	// If the part select covers exactly the entire
	// vector, then do not bother with it. Return the
	// signal itself, casting to unsigned if necessary.
      if (sb_lsb == 0 && wid == net->vector_width()) {
	    net->cast_signed(false);
	    return net;
      }

	// If the part select covers NONE of the vector, then return a
	// constant X.

      if ((sb_lsb >= (signed) net->vector_width()) || (sb_msb < 0)) {
	    NetEConst*tmp = make_const_x(wid);
	    tmp->set_line(*this);
	    return tmp;
      }

      NetExpr*ex = new NetEConst(verinum(sb_lsb));
      NetESelect*ss = new NetESelect(net, ex, wid);
      ss->set_line(*this);
      return ss;
}

/*
 * Part select indexed up or down, i.e. net[<m> +: <l>]
 */
NetExpr* PEIdent::elaborate_expr_net_idx_up_do_(Design*des, NetScope*scope,
				             NetESignal*net, NetScope*,
					     bool up,
                                             bool need_const) const
{
      if (net->sig()->darray_type()) {
	    cerr << get_fileline() << ": sorry: "
		 << "an indexed part select of " << net->name()
		 << " is not supported." << endl;
	    des->errors += 1;
	    return 0;
      }

      if (net->sig()->data_type() == IVL_VT_STRING) {
	    cerr << get_fileline() << ": error: Cannot take the index part "
	            "select of a string ('" << net->name() << "')." << endl;
	    des->errors += 1;
	    return 0;
      }

      list<long>prefix_indices;
      bool rc = calculate_packed_indices_(des, scope, net->sig(), prefix_indices);
      if (!rc)
	    return 0;

      NetExpr*base = calculate_up_do_base_(des, scope, need_const);
      if (!base)
	    return nullptr;


	// Use the part select width already calculated by test_width().
      unsigned long wid = min_width_;
      const char *op = up ? "+" : "-";

      if ((base->expr_type() == IVL_VT_REAL) ||
          (base->expr_type() == IVL_VT_STRING)) {
	    cerr << get_fileline() << ": error: Indexed part select base "
	            "expression for " << net->sig()->name() << "[" << *base
	         << op << ":" << wid << "] cannot be a ";
	    if (base->expr_type() == IVL_VT_REAL) cerr << "real";
	    else cerr << "string";
	    cerr << " value." << endl;
	    des->errors += 1;
	    return 0;
      }

	// Handle the special case that the base is constant as
	// well. In this case it can be converted to a conventional
	// part select.
      if (const NetEConst*base_c = dynamic_cast<NetEConst*> (base)) {
	    NetExpr*ex;
	    if (base_c->value().is_defined()) {
		  long msv = base_c->value().as_long();
		  long rel_base = 0;

		    // Check whether an unsigned base fits in a 32 bit int.
		    // This ensures correct results for the vlog95 target, and
		    // for the vvp target on LLP64 platforms (Microsoft Windows).
		  if (!base_c->has_sign() && (int32_t)msv < 0) {
			  // Return 'bx for a wrapped around base.
			ex = new NetEConst(verinum(verinum::Vx, wid, true));
			ex->set_line(*this);
			delete base;
			if (warn_ob_select) {
			      cerr << get_fileline() << ": warning: " << net->name();
			      if (net->word_index()) cerr << "[]";
			      cerr << "[" << (unsigned long)msv << op << ":" << wid
				   << "] is always outside vector." << endl;
			}
			return ex;
		  }

		    // Get the signal range.
		  const netranges_t&packed = net->sig()->packed_dims();
		  if (prefix_indices.size()+1 < net->sig()->packed_dims().size()) {
			  // Here we are selecting one or more sub-arrays.
			  // Make this work by finding the indexed sub-arrays and
			  // creating a generated slice that spans the whole range.
			unsigned long swid = net->sig()->slice_width(prefix_indices.size()+1);
			ivl_assert(*this, swid > 0);
			long loff, moff;
			unsigned long lwid, mwid;
			long lsv = msv;
			if (up)
				lsv += (wid/swid)-1;
			else
				lsv -= (wid/swid)-1;
			bool lrc, mrc;
			mrc = net->sig()->sb_to_slice(prefix_indices, msv, moff, mwid);
			lrc = net->sig()->sb_to_slice(prefix_indices, lsv, loff, lwid);
			if (!mrc || !lrc) {
			      cerr << get_fileline() << ": error: ";
			      cerr << "Part-select [" << msv << op << ":" << (wid/swid);
			      cerr << "] exceeds the declared bounds for ";
			      cerr << net->sig()->name();
			      if (net->sig()->unpacked_dimensions() > 0) cerr << "[]";
			      cerr << "." << endl;
			      des->errors += 1;
			      return 0;
			}
			ivl_assert(*this, mwid == swid);
			ivl_assert(*this, lwid == swid);

			if (moff > loff) {
			      rel_base = loff;
			} else {
			      rel_base = moff;
			}
		  } else {
		        long offset = 0;
		          // We want the last range, which is where we work.
		        const netrange_t&rng = packed.back();
		        if ((rng.get_msb() >= rng.get_lsb()) ^ up) {
			      offset = -wid + 1;
		        }
		        rel_base = net->sig()->sb_to_idx(prefix_indices, msv) + offset;
		  }

		    // If the part select covers exactly the entire
		    // vector, then do not bother with it. Return the
		    // signal itself.
		  if (rel_base == 0 && wid == net->vector_width()) {
			delete base;
			net->cast_signed(false);
			return net;
		  }
		    // Otherwise, make a part select that covers the right
		    // range.
		  ex = new NetEConst(verinum(rel_base));
		  if (warn_ob_select) {
			if (rel_base < 0) {
			      cerr << get_fileline() << ": warning: "
			           << net->name();
			      if (net->word_index()) cerr << "[]";
			      cerr << "[" << msv << op << ":" << wid
			           << "] is selecting before vector." << endl;
			}
			if (rel_base + wid > net->vector_width()) {
			      cerr << get_fileline() << ": warning: "
			           << net->name();
			      if (net->word_index()) cerr << "[]";
			      cerr << "[" << msv << op << ":" << wid
			           << "] is selecting after vector." << endl;
			}
		  }
	    } else {
		    // Return 'bx for an undefined base.
		  ex = new NetEConst(verinum(verinum::Vx, wid, true));
		  ex->set_line(*this);
		  delete base;
		  if (warn_ob_select) {
			cerr << get_fileline() << ": warning: " << net->name();
			if (net->word_index()) cerr << "[]";
			cerr << "['bx" << op << ":" << wid
			     << "] is always outside vector." << endl;
		  }
		  return ex;
	    }
	    NetESelect*ss = new NetESelect(net, ex, wid);
	    ss->set_line(*this);

	    delete base;
	    return ss;
      }


      ivl_assert(*this, prefix_indices.size()+1 == net->sig()->packed_dims().size());

	// Convert the non-constant part select index expression into
	// an expression that returns a canonical base.
      base = normalize_variable_part_base(prefix_indices, base, net->sig(), wid, up);

      NetESelect*ss = new NetESelect(net, base, wid, up ? IVL_SEL_IDX_UP : IVL_SEL_IDX_DOWN);
      ss->set_line(*this);

      if (debug_elaborate) {
	    cerr << get_fileline() << ": debug: Elaborate part "
		 << "select base="<< *base << ", wid="<< wid << endl;
      }

      return ss;
}

NetExpr* PEIdent::elaborate_expr_net_bit_(Design*des, NetScope*scope,
				          NetESignal*net, NetScope*,
                                          bool need_const) const
{
      list<long>prefix_indices;
      bool rc = calculate_packed_indices_(des, scope, net->sig(), prefix_indices);
      if (!rc)
	    return 0;

      const name_component_t&name_tail = path_.back();
      ivl_assert(*this, !name_tail.index.empty());

      const index_component_t&index_tail = name_tail.index.back();
      ivl_assert(*this, index_tail.msb != 0);
      ivl_assert(*this, index_tail.lsb == 0);

      if (const netassoc_t*assoc =
	  dynamic_cast<const netassoc_t*>(net->sig()->darray_type())) {
	      // An associative array word: the select base is the key.
	    if (need_const) {
		  cerr << get_fileline() << ": error: An associative array "
		       << "word is not a constant expression." << endl;
		  des->errors += 1;
		  return 0;
	    }
	    NetExpr*key = elab_assoc_key(des, scope, assoc, index_tail.msb);
	    if (!key)
		  return 0;
	    NetESelect*res = new NetESelect(net, key, assoc->element_width(),
					    assoc->element_type());
	    res->set_line(*net);
	    return res;
      }

      NetExpr*mux = elab_and_eval(des, scope, index_tail.msb, -1, need_const);
      if (!mux)
	    return 0;

      if ((mux->expr_type() == IVL_VT_REAL) ||
          (mux->expr_type() == IVL_VT_STRING)) {
	    cerr << get_fileline() << ": error: Index expression for "
	         << net->sig()->name() << "[" << *mux
	         << "] cannot be a ";
	    if (mux->expr_type() == IVL_VT_REAL) cerr << "real";
	    else cerr << "string";
	    cerr << " value." << endl;
	    des->errors += 1;
	    return 0;
      }

      if (is_whole_unpacked_array_expr(mux)) {
	    cerr << get_fileline() << ": error: An array index cannot be "
		    "an unpacked array." << endl;
	    cerr << get_fileline() << ":      : use an element of the array "
		    "as the index." << endl;
	    des->errors += 1;
	    delete mux;
	    return 0;
      }

      if (const netdarray_t*darray = net->sig()->darray_type()) {
	      // Special case: This is a select of a dynamic
	      // array. Generate a NetESelect and attach it to
	      // the NetESignal. This should be interpreted as
	      // an array word select downstream.
	    if (debug_elaborate) {
		  cerr << get_fileline() << ": debug: "
		       << "Bit select of a dynamic array becomes NetESelect." << endl;
	    }
	    NetESelect*res = new NetESelect(net, mux, darray->element_width(), darray->element_type());
	    res->set_line(*net);
	    return res;
      }

	// If the bit select is constant, then treat it similar
	// to the part select, so that I save the effort of
	// making a mux part in the netlist.
      if (const NetEConst*msc = dynamic_cast<NetEConst*> (mux)) {

	    if (debug_elaborate) {
		  cerr << get_fileline() << ": PEIdent::elaborate_expr_net_bit_: "
		       << "mux is constant=" << *msc
		       << ", packed_dims()=" << net->sig()->packed_dims()
		       << ", packed_dims().size()=" << net->sig()->packed_dims().size()
		       << ", prefix_indices.size()=" << prefix_indices.size()
		       << endl;
	    }

	      // Special case: The bit select expression is constant
	      // x/z. The result of the expression is 1'bx.
	    if (! msc->value().is_defined()) {
		  if (warn_ob_select) {
			cerr << get_fileline() << ": warning: "
			        "Constant bit select [" << msc->value()
			      << "] is undefined for ";
			if (net->word_index()) cerr << "array word";
			else cerr << "vector";
			cerr << " '" << net->name();
			if (net->word_index()) cerr << "[]";
			cerr  << "'." << endl;
			cerr << get_fileline() << ":        : "
			     << "Replacing select with a constant 1'bx."
			     << endl;
		  }

		    // FIXME: Should I be using slice_width() here?
		  NetEConst*tmp = make_const_x(1);
		  tmp->set_line(*this);
		  delete mux;
		  return tmp;
	    }

	    long msv = msc->value().as_long();

	    const netranges_t& sig_packed = net->sig()->packed_dims();
	    if (prefix_indices.size()+2 <= sig_packed.size()) {
		    // Special case: this is a slice of a multi-dimensional
		    // packed array. For example:
		    //   reg [3:0][7:0] x;
		    //   ... x[2] ...
		    // This shows up as the prefix_indices being too short
		    // for the packed dimensions of the vector. What we do
		    // here is convert to a "slice" of the vector.
		  unsigned long lwid;
		  long idx;
		  rc = net->sig()->sb_to_slice(prefix_indices, msv, idx, lwid);

                  if(!rc) {
                    cerr << get_fileline() << ": error: Index " << net->sig()->name()
                         << "[" << msv << "] is out of range."
                         << endl;
                    des->errors += 1;
                    return 0;
                  }

		    // Make an expression out of the index
		  NetEConst*idx_c = new NetEConst(verinum(idx));
		  idx_c->set_line(*net);

		  NetESelect*res = new NetESelect(net, idx_c, lwid);
		  res->set_line(*net);
		  return res;
	    }

	    if (net->sig()->data_type()==IVL_VT_STRING && (msv < 0)) {
		    // Special case: This is a constant bit select of
		    // a string, and the index is < 0. For example:
		    //   string foo;
		    //   ... foo[-1] ...
		    // This is known to be 8'h00.
		  NetEConst*tmp = make_const_0(8);
		  tmp->set_line(*this);
		  delete mux;
		  return tmp;
	    }

	    if (net->sig()->data_type()==IVL_VT_STRING) {
		    // Special case: This is a select of a string
		    // variable. Generate a NetESelect and attach it
		    // to the NetESignal. This should be interpreted
		    // as a character select downstream.
		  if (debug_elaborate) {
			cerr << get_fileline() << ": debug: "
			     << "Bit select of string becomes NetESelect." << endl;
		  }
		  NetESelect*res = new NetESelect(net, mux, 8);
		  res->set_line(*net);
		  return res;
	    }

	    long idx = net->sig()->sb_to_idx(prefix_indices,msv);

	    if (idx >= (long)net->vector_width() || idx < 0
		|| !net->sig()->sb_is_valid(prefix_indices, msv)) {
		    /* The bit select is out of range of the
		       vector, or an index is out of range of its
		       packed dimension. This is legal, but returns
		       a constant 1'bx value. */
		  if (warn_ob_select) {
			cerr << get_fileline() << ": warning: "
			        "Constant bit select [" << msv
			      << "] is ";
			if (idx < 0) cerr << "before ";
			else if (idx >= (long)net->vector_width())
			      cerr << "after ";
			else cerr << "outside ";
			if (net->word_index()) cerr << "array word ";
			else cerr << "vector ";
			cerr << net->name();
			if (net->word_index()) cerr << "[]";
			cerr  << net->sig()->packed_dims() << "." << endl;
			cerr << get_fileline() << ":        : "
			     << "Replacing select with a constant 1'bx."
			     << endl;
		  }

		  NetEConst*tmp = make_const_x(1);
		  tmp->set_line(*this);

		  delete mux;
		  return tmp;
	    }

	      // If the vector is only one bit, we are done. The
	      // bit select will return the scalar itself.
	    if (net->vector_width() == 1)
		  return net;

	    if (debug_elaborate) {
		  cerr << get_fileline() << ": PEIdent::elaborate_expr_net_bit_: "
		       << "Make bit select idx=" << idx
		       << endl;
	    }

	      // Make an expression out of the index
	    NetEConst*idx_c = new NetEConst(verinum(idx));
	    idx_c->set_line(*net);

	      // Make a bit select with the canonical index
	    NetESelect*res = new NetESelect(net, idx_c, 1);
	    res->set_line(*net);

	    return res;
      }

      const netranges_t& sig_packed = net->sig()->packed_dims();
      if (prefix_indices.size()+2 <= sig_packed.size()) {
	      // Special case: this is a slice of a multi-dimensional
	      // packed array. For example:
	      //   reg [3:0][7:0] x;
	      //   x[2] = ...
	      // This shows up as the prefix_indices being too short
	      // for the packed dimensions of the vector. What we do
	      // here is convert to a "slice" of the vector.
	    unsigned long lwid;
	    mux = normalize_variable_slice_base(prefix_indices, mux,
						net->sig(), lwid);
	    mux->set_line(*net);

	      // Make a PART select with the canonical index
	    NetESelect*res = new NetESelect(net, mux, lwid);
	    res->set_line(*net);

	    return res;
      }

      if (net->sig()->data_type() == IVL_VT_STRING) {
	      // Special case: This is a select of a string.
	      // This should be interpreted as a byte select.
	    if (debug_elaborate) {
		  cerr << get_fileline() << ": debug: "
		       << "Bit select of a string becomes NetESelect." << endl;
	    }
	    NetESelect*res = new NetESelect(net, mux, 8);
	    res->set_line(*net);
	    return res;
      }

	// Non-constant bit select? punt and make a subsignal
	// device to mux the bit in the net. This is a fairly
	// complicated task because we need to generate
	// expressions to convert calculated bit select
	// values to canonical values that are used internally.
      mux = normalize_variable_bit_base(prefix_indices, mux, net->sig());

      NetESelect*ss = new NetESelect(net, mux, 1);
      ss->set_line(*this);
      return ss;
}

NetExpr* PEIdent::elaborate_expr_net_bit_last_(Design*des, NetScope*,
					       NetESignal*net,
					       NetScope* /* found_in */,
					       bool need_const) const
{
      if (!net->sig()->queue_type()) {
	    cerr << get_fileline() << ": error: "
		 << "The $ index is only allowed for queues." << endl;
	    des->errors += 1;
	    delete net;
	    return nullptr;
      }

      if (need_const) {
	    cerr << get_fileline() << ": error: "
		 << "Expression with \"[$]\" is not constant." << endl;
	    return 0;
      }

      unsigned use_width = 1;
      ivl_type_t use_type = 0;
      if (const netdarray_t*darray = net->sig()->darray_type()) {
	    use_width = darray->element_width();
	    use_type = darray->element_type();
      }

      NetELast*mux = new NetELast(net->sig());
      mux->set_line(*this);
      NetESelect*ss = new NetESelect(net, mux, use_width, use_type);
      ss->set_line(*this);
      return ss;
}

NetExpr* PEIdent::elaborate_expr_net(Design*des, NetScope*scope,
				     NetNet*net, NetScope*found_in,
                                     unsigned expr_wid,
				     unsigned flags) const
{
      if (debug_elaborate) {
	    cerr << get_fileline() << ": PEIdent::elaborate_expr_net: "
		 << "net=" << net->name()
		 << ", net->unpacked_dimensions()=" << net->unpacked_dimensions()
		 << ", net->get_scalar()=" << (net->get_scalar()?"true":"false")
		 << ", net->net_type()=" << *net->net_type()
		 << endl;
      }

      dollar_queue_scope queue_scope(net);

      if (net->unpacked_dimensions() > 0)
	    return elaborate_expr_net_word_(des, scope, net, found_in,
                                            expr_wid, flags);

      bool need_const = NEED_CONST & flags;

      NetESignal*node = new NetESignal(net);
      node->set_line(*this);

      index_component_t::ctype_t use_sel = index_component_t::SEL_NONE;
      if (! path_.name.back().index.empty())
	    use_sel = path_.name.back().index.back().sel;

      if (net->get_scalar() && use_sel != index_component_t::SEL_NONE) {
	    cerr << get_fileline() << ": error: can not select part of ";
	    if (node->expr_type() == IVL_VT_REAL) cerr << "real: ";
	    else cerr << "scalar: ";
	    cerr << net->name() << endl;
	    des->errors += 1;
	    return 0;
      }

      list<long> prefix_indices;
      bool rc = evaluate_index_prefix(des, scope, prefix_indices, path_.back().index);
      if (!rc) return 0;

	// If this is a part select of a signal, then make a new
	// temporary signal that is connected to just the
	// selected bits. The lsb_ and msb_ expressions are from
	// the foo[msb:lsb] expression in the original.
      if (use_sel == index_component_t::SEL_PART)
	    return elaborate_expr_net_part_(des, scope, node, found_in,
                                            expr_wid);

      if (use_sel == index_component_t::SEL_IDX_UP)
	    return elaborate_expr_net_idx_up_do_(des, scope, node, found_in,
                                              true, need_const);

      if (use_sel == index_component_t::SEL_IDX_DO)
	    return elaborate_expr_net_idx_up_do_(des, scope, node, found_in,
                                              false, need_const);

      if (use_sel == index_component_t::SEL_BIT)
	    return elaborate_expr_net_bit_(des, scope, node, found_in,
                                           need_const);

      if (use_sel == index_component_t::SEL_BIT_LAST)
	    return elaborate_expr_net_bit_last_(des, scope, node, found_in,
						need_const);

	// It's not anything else, so this must be a simple identifier
	// expression with no part or bit select. Return the signal
	// itself as the expression.
      ivl_assert(*this, use_sel == index_component_t::SEL_NONE);

      return node;
}

unsigned PENewArray::test_width(Design*, NetScope*, width_mode_t&)
{
      expr_type_  = IVL_VT_DARRAY;
      expr_width_ = 1;
      min_width_  = 1;
      signed_flag_= false;
      return 1;
}

NetExpr* PENewArray::elaborate_expr(Design*des, NetScope*scope,
				    ivl_type_t ntype, unsigned flags) const
{
	// IEEE 1800-2017 7.9.9: only another associative array can be
	// assigned to an associative array.
      if (dynamic_cast<const netassoc_t*>(ntype)) {
	    cerr << get_fileline() << ": error: The new array constructor may "
		    "not be assigned to an associative array." << endl;
	    des->errors += 1;
	    return nullptr;
      }

	// Elaborate the size expression.
      width_mode_t mode = LOSSLESS;
      unsigned use_wid = size_->test_width(des, scope, mode);
      NetExpr*size = size_->elaborate_expr(des, scope, use_wid, flags);
      NetExpr*init_val = 0;

      if (init_) {
	    init_val = init_->elaborate_expr(des, scope, ntype, flags);
      }

      NetENew*tmp = new NetENew(ntype, size, init_val);
      tmp->set_line(*this);

      return tmp;
}

NetExpr* PENewArray::elaborate_expr(Design*des, NetScope*, unsigned, unsigned) const
{
      cerr << get_fileline() << ": error: The new array constructor may "
              "only be used in an assignment to a dynamic array." << endl;
      des->errors += 1;
      return 0;
}

unsigned PENewClass::test_width(Design*, NetScope*, width_mode_t&)
{
      expr_type_  = IVL_VT_CLASS;
      expr_width_ = 1;
      min_width_  = 1;
      signed_flag_= false;
      return 1;
}

/*
 * This elaborates the constructor for a class. This arranges for the
 * call of class constructor, if present, and also
 * initializers in front of an explicit constructor.
 *
 * The derived argument is the type of the class derived from the
 * current one. This is used to get chained constructor arguments, if necessary.
 */
NetExpr* PENewClass::elaborate_expr_constructor_(Design*des, NetScope*scope,
						 const netclass_t*ctype,
						 NetExpr*obj, unsigned /*flags*/) const
{
      ivl_assert(*this, ctype);

      NetScope *new_scope = ctype->get_constructor();
      if (new_scope == 0) {
	      // No constructor.
	    if (parms_.size() > 0) {
		  cerr << get_fileline() << ": error: "
		       << "Class " << ctype->get_name()
		       << " has no constructor, but you passed " << parms_.size()
		       << " arguments to the new operator." << endl;
		  des->errors += 1;
	    }
	    return obj;
      }


      const NetFuncDef*def = new_scope->func_def();
      if (def == 0) {
	    cerr << get_fileline() << ": internal error: "
		 << "Scope " << scope_path(new_scope)
		 << " is missing constructor definition." << endl;
	    des->errors += 1;
      }
      ivl_assert(*this, def);

	// Are there too many arguments passed to the function. If so,
	// generate an error message. The case of too few arguments
	// will be handled below, when we run out of arguments.
      if ((parms_.size()+1) > def->port_count()) {
	    cerr << get_fileline() << ": error: Argument count mismatch."
		 << " Passing " << parms_.size() << " arguments"
		 << " to constructor expecting " << (def->port_count()-1)
		 << " arguments." << endl;
	    des->errors += 1;
      }

      vector<NetExpr*> parms (def->port_count());
      parms[0] = obj;

      auto args = map_named_args(des, def, parms_, 1);

      int missing_parms = 0;
      for (size_t idx = 1 ; idx < parms.size() ; idx += 1) {
	      // While there are default arguments, check them.
	    if (args[idx - 1]) {
		  if (def->port(idx)->port_type() == NetNet::PREF) {
			parms[idx] = elaborate_ref_argument(des, scope,
							    def->port(idx),
							    args[idx - 1]);
			continue;
		  }
		  if (def->port(idx)->port_type() == NetNet::POUTPUT ||
		      def->port(idx)->port_type() == NetNet::PINOUT) {
			parms[idx] = elaborate_output_argument(des, scope,
							       def->port(idx),
							       args[idx - 1]);
			continue;
		  }
		  parms[idx] = elaborate_rval_expr(des, scope,
						   def->port(idx)->net_type(),
						   args[idx - 1], false);
		  // NOTE: if elaborate_rval_expr fails, it will return a
		  // nullptr, but it will also increment des->errors so there
		  // is nothing we need to do here.

		  continue;
	    }

	      // Ran out of explicit arguments. Is there a default
	      // argument we can use?
	    if (const NetExpr*tmp = def->port_defe(idx)) {
		  parms[idx] = tmp->dup_expr();
		  continue;
	    }

	      // If we run out of passed expressions, and there is no
	      // default value for this port, then we will need to
	      // report an error that we are missing parameters.
	    missing_parms += 1;
	    parms[idx] = 0;
      }

      if (missing_parms > 0) {
	    cerr << get_fileline() << ": error: The " << scope_path(new_scope)
		 << " constructor call is missing arguments." << endl;
	    des->errors += 1;
      }

	// The return value for the constructor is actually the "this"
	// variable, instead of the "new" scope name.
      NetNet*res = new_scope->find_signal(perm_string::literal(THIS_TOKEN));
      ivl_assert(*this, res);

      NetESignal*eres = new NetESignal(res);
      NetEUFunc*con = new NetEUFunc(scope, new_scope, eres, parms, true);
      con->set_line(*this);

      return con;
}

NetExpr* PENewClass::elaborate_expr(Design*des, NetScope*scope,
				    ivl_type_t ntype, unsigned flags) const
{
	// Find the constructor for the class. If there is no
	// constructor then the result of this expression is the
	// allocation alone.
      const netclass_t*ctype = dynamic_cast<const netclass_t*> (ntype);

      if (!ctype) {
	    cerr << get_fileline() << ": error: class new not allowed here. "
		 << "Left-hand side is not of class type." << endl;
	    des->errors++;
	    return 0;
      }

      if (class_type_) {
	    ivl_type_t elab_class_type = class_type_->elaborate_type(des,
								     scope);
	    ctype = dynamic_cast<const netclass_t*> (elab_class_type);
	    if (!ctype) {
		  cerr << get_fileline() << ": error: Incompatible type in"
		       << " typed constructor call.\n"
		       << get_fileline() << ":      : Constructor type `"
		       << *elab_class_type << "` is not a class type."
		       << endl;
		  des->errors++;
		  return nullptr;
	    }

	    if (!ntype->type_compatible(ctype)) {
		  cerr << get_fileline() << ": error: Incompatible type in"
		       << " typed constructor call.\n"
		       << get_fileline() << ":      : Constructor type `"
		       << *ctype
		       << "` is not compatible with the target type `"
		       << *ntype << "`." << endl;
		  des->errors++;
		  return nullptr;
	    }
      }

      if (ctype->is_virtual()) {
	    cerr << get_fileline() << ": error: "
	         << "Can not create object of virtual class `"
		 << ctype->get_name() << "`." << endl;
	    des->errors++;
	    return 0;
      }

      NetExpr*obj = new NetENew(ctype);
      obj->set_line(*this);

      obj = elaborate_expr_constructor_(des, scope, ctype, obj, flags);
      return obj;
}

unsigned PENewCopy::test_width(Design*, NetScope*, width_mode_t&)
{
      expr_type_  = IVL_VT_CLASS;
      expr_width_ = 1;
      min_width_  = 1;
      signed_flag_= false;
      return 1;
}

NetExpr* PENewCopy::elaborate_expr(Design*des, NetScope*scope, ivl_type_t obj_type, unsigned) const
{
      NetExpr*copy_arg = src_->elaborate_expr(des, scope, obj_type, 0);
      if (copy_arg == 0)
	    return 0;

      NetENew*obj_new = new NetENew(obj_type);
      obj_new->set_line(*this);

      NetEShallowCopy*copy = new NetEShallowCopy(obj_new, copy_arg);
      copy->set_line(*this);

      return copy;
}

/*
 * A "null" expression represents class objects/handles. This brings
 * up a ton of special cases, but we handle it here by setting the
 * expr_type_ and expr_width_ to fixed values.
 */
unsigned PENull::test_width(Design*, NetScope*, width_mode_t&)
{
      expr_type_   = IVL_VT_CLASS;
      expr_width_  = 1;
      min_width_   = 1;
      signed_flag_ = false;
      return expr_width_;
}

NetExpr* PENull::elaborate_expr(Design*, NetScope*, ivl_type_t, unsigned) const
{
      NetENull*tmp = new NetENull;
      tmp->set_line(*this);
      return tmp;
}

NetExpr* PENull::elaborate_expr(Design*, NetScope*, unsigned, unsigned) const
{
      NetENull*tmp = new NetENull;
      tmp->set_line(*this);
      return tmp;
}

unsigned PEQueueDimension::test_width(Design*, NetScope*, width_mode_t&)
{
      expr_type_   = IVL_VT_BOOL;
      expr_width_  = 32;
      min_width_   = 32;
      signed_flag_ = true;
      return expr_width_;
}

NetExpr* PEQueueDimension::elaborate_expr(Design*des, NetScope*, ivl_type_t,
					  unsigned) const
{
      return elaborate_last_index_(des, this);
}

NetExpr* PEQueueDimension::elaborate_expr(Design*des, NetScope*, unsigned,
					  unsigned) const
{
      return elaborate_last_index_(des, this);
}

PEAssocDimension::PEAssocDimension(PExpr*key_type)
: key_type_(key_type)
{
}

PEAssocDimension::~PEAssocDimension()
{
      delete key_type_;
}

unsigned PEAssocDimension::test_width(Design*, NetScope*, width_mode_t&)
{
      expr_type_   = IVL_VT_NO_TYPE;
      expr_width_  = 1;
      min_width_   = 1;
      signed_flag_ = false;
      return expr_width_;
}

static NetExpr* assoc_dimension_not_expr(Design*des, const LineInfo*li)
{
      cerr << li->get_fileline() << ": error: "
	   << "An associative array index type is not an expression." << endl;
      des->errors += 1;
      return nullptr;
}

NetExpr* PEAssocDimension::elaborate_expr(Design*des, NetScope*, ivl_type_t,
					  unsigned) const
{
      return assoc_dimension_not_expr(des, this);
}

NetExpr* PEAssocDimension::elaborate_expr(Design*des, NetScope*, unsigned,
					  unsigned) const
{
      return assoc_dimension_not_expr(des, this);
}

unsigned PENumber::test_width(Design*, NetScope*, width_mode_t&mode)
{
      expr_type_   = IVL_VT_LOGIC;
      expr_width_  = value_->len();
      min_width_   = expr_width_;
      signed_flag_ = value_->has_sign();

      if (!value_->has_len() && !value_->is_single()) {
            if (gn_strict_expr_width_flag) {
                  expr_width_ = integer_width;
                  mode = UNSIZED;
            } else if (mode < LOSSLESS) {
		  if (expr_width_ < integer_width) {
			expr_width_ = integer_width;
			if (mode < UNSIZED)
			      mode = UNSIZED;
		  } else {
			mode = LOSSLESS;
		  }
            }
      }

      if (debug_elaborate) {
	    cerr << get_fileline() << ": PENumber::test_width: "
		 << "Value=" << *value_
		 << ", width=" << expr_width_
		 << ", output mode=" << width_mode_name(mode) << endl;
      }

      return expr_width_;
}

NetExpr* PENumber::elaborate_expr(Design*, NetScope*, ivl_type_t ntype, unsigned) const
{
      if (debug_elaborate) {
	    cerr << get_fileline() << ": PENumber::elaborate_expr: "
		 << "expression: " << *this << endl;
	    if (ntype)
		  cerr << get_fileline() << ": PENumber::elaborate_expr: "
		       << "ntype=" << *ntype << endl;
      }

      // Icarus allows dynamic arrays to be initialised with a single value.
      if (const netdarray_t*array_type = dynamic_cast<const netdarray_t*> (ntype))
            ntype = array_type->element_type();

      // Special case: If the context type is REAL, then cast the
      // vector value to a real and return a NetECReal.
      if (ntype->base_type() == IVL_VT_REAL) {
	    verireal val (value_->as_long());
	    NetECReal*tmp = new NetECReal(val);
	    tmp->set_line(*this);
	    return tmp;
      }

      verinum use_val = value();
      use_val.has_sign( ntype->get_signed() );
      use_val = cast_to_width(use_val, ntype->packed_width());

      NetEConst*tmp = new NetEConst(use_val);
      tmp->set_line(*this);

      return tmp;
}

NetEConst* PENumber::elaborate_expr(Design*, NetScope*,
				    unsigned expr_wid, unsigned) const
{
      ivl_assert(*this, value_);
      verinum val = *value_;
	// In strict mode an unsized literal is an integer-width constant
	// and, like a sized one, takes the signedness of the expression.
	// In lossless mode an unsized literal keeps its own signedness, as
	// an unsized parameter does, so its value is not changed.
      if (val.has_len() || gn_strict_expr_width_flag)
            val.has_sign(signed_flag_);
      val = cast_to_width(val, expr_wid);
      NetEConst*tmp = new NetEConst(val);
      tmp->cast_signed(signed_flag_);
      tmp->set_line(*this);

      return tmp;
}

unsigned PEString::test_width(Design*, NetScope*, width_mode_t&)
{
      expr_type_   = IVL_VT_BOOL;
      expr_width_  = text_ ? verinum(text_).len() : 0;
      min_width_   = expr_width_;
      signed_flag_ = false;

      return expr_width_;
}

NetExpr* PEString::elaborate_expr_uarray_(Design *des, NetScope *,
					  const netuarray_t *uarray_type,
					  const std::vector<netrange_t> &dims,
					  unsigned int cur_dim) const
{
      // This is a special case. The LRM allows string literals to be
      // assigned to unpacked arrays of bytes.
      const auto element_type = uarray_type->element_type();

      if (dims.size() - 1 != cur_dim || !element_type->packed() ||
          element_type->base_type() != IVL_VT_BOOL ||
	  element_type->packed_width() != 8 || !element_type->get_signed()) {
	    cerr << get_fileline() << ": error: "
		 << "String literal can not be implicitly cast to the target type."
		 << endl;
	    des->errors++;
	    return nullptr;
      }


      // The size doesn't have to match. Elements are copied left aligned, which
      // is different from assignments of string literals to packed arrays where
      // they are copied right aligned.

      vector<NetExpr*> elem_exprs(dims[cur_dim].width());
      bool asc = dims[cur_dim].get_msb() < dims[cur_dim].get_lsb();
      unsigned int elem_idx = asc ? 0 : elem_exprs.size() - 1;

      verinum text_val(text_);

      if (text_val.len() > elem_exprs.size() * 8) {
	    cerr << get_fileline() << ": warning: "
	         << "Target array smaller than assigned value. "
		 << "Value will be truncated." << endl;
      }

      for (unsigned int i = 0; i < min((size_t)text_val.len() / 8, elem_exprs.size()); i++) {
	    verinum val(text_val >> (text_val.len() - 8 - i * 8), 8);
	    val.has_sign(true);

	    elem_exprs[elem_idx] = new NetEConst(element_type, val);

	    if (asc)
		  elem_idx++;
	    else
		  elem_idx--;
      }

      // Add padding if necessary
      for (unsigned int i = text_val.len() / 8; i < elem_exprs.size(); i++) {
	    verinum val(verinum::V0, 8);
	    val.has_sign(true);

	    elem_exprs[elem_idx] = new NetEConst(element_type, val);

	    if (asc)
		  elem_idx++;
	    else
		  elem_idx--;
      }

      return new NetEArrayPattern(uarray_type, elem_exprs);
}

NetExpr* PEString::elaborate_expr(Design *des, NetScope *scope, ivl_type_t type, unsigned) const
{
      NetExpr *expr;

      auto uarray_type = dynamic_cast<const netuarray_t*>(type);
      if (uarray_type) {
	    expr = elaborate_expr_uarray_(des, scope, uarray_type,
					  uarray_type->static_dimensions(), 0);
      } else {
	    expr = new NetECString(value());
	    expr->cast_signed(signed_flag_);
      }

      if (expr)
	    expr->set_line(*this);
      return expr;
}

/*
 * When the expression is being elaborated with a width, then we are trying to
 * make a vector, so create a NetEConst with the basic types.
 */
NetEConst* PEString::elaborate_expr(Design*, NetScope*,
				    unsigned expr_wid, unsigned) const
{
      verinum val(value());
      val = pad_to_width(val, expr_wid);
      NetEConst*tmp = new NetEConst(val);
      tmp->cast_signed(signed_flag_);
      tmp->set_line(*this);

      return tmp;
}

unsigned PETernary::test_width(Design*des, NetScope*scope, width_mode_t&mode)
{
	// The condition of the ternary is self-determined, so
	// we will test its width when we elaborate it.

        // Test the width of the true and false clauses.
      unsigned tru_width = tru_->test_width(des, scope, mode);

      width_mode_t saved_mode = mode;

      unsigned fal_width = fal_->test_width(des, scope, mode);

        // If the width mode changed, retest the true clause, as it
        // may choose a different width if it is in a lossless context.
      if ((mode >= LOSSLESS) && (saved_mode < LOSSLESS)) {
	    tru_width = tru_->test_width(des, scope, mode);
      }

	// If either of the alternatives is IVL_VT_REAL, then the
	// expression as a whole is IVL_VT_REAL. Otherwise, if either
	// of the alternatives is IVL_VT_LOGIC, then the expression as
	// a whole is IVL_VT_LOGIC. The fallback assumes that the
	// types are the same and we take that.
      ivl_variable_type_t tru_type = tru_->expr_type();
      ivl_variable_type_t fal_type = fal_->expr_type();

      if (tru_type == IVL_VT_REAL || fal_type == IVL_VT_REAL) {
	    expr_type_ = IVL_VT_REAL;
      } else if (((tru_type == IVL_VT_STRING) || (fal_type == IVL_VT_STRING)) &&
                 ((tru_type == IVL_VT_STRING) || dynamic_cast<const PEString*>(tru_)) &&
                 ((fal_type == IVL_VT_STRING) || dynamic_cast<const PEString*>(fal_))) {
	    expr_type_ = IVL_VT_STRING;
      } else if (tru_type == IVL_VT_LOGIC || fal_type == IVL_VT_LOGIC) {
	    expr_type_ = IVL_VT_LOGIC;
      } else {
	    expr_type_ = tru_type;
      }
      if (expr_type_ == IVL_VT_REAL) {
	    expr_width_  = 1;
            min_width_   = 1;
            signed_flag_ = true;
      } else {
	    expr_width_  = max(tru_width, fal_width);
            min_width_   = max(tru_->min_width(), fal_->min_width());
            signed_flag_ = tru_->has_sign() && fal_->has_sign();

              // If the alternatives are different types, the expression
              // is forced to unsigned. In this case the lossless width
              // calculation is unreliable and we need to make sure the
              // final expression width is at least integer_width.
            if ((mode == LOSSLESS) && (tru_->has_sign() != fal_->has_sign()))
                  mode = UPSIZE;
      }

      if (debug_elaborate)
	    cerr << get_fileline() << ": debug: "
		 << "Ternary expression type=" << expr_type_
		 << ", width=" << expr_width_
		 << " (tru_type=" << tru_type
		 << ", fal_type=" << fal_type << ")" << endl;

      return fix_width_(mode);
}

bool NetETernary::test_operand_compat(ivl_variable_type_t l,
				      ivl_variable_type_t r)
{
      if (l == IVL_VT_LOGIC && r == IVL_VT_BOOL)
	    return true;
      if (l == IVL_VT_BOOL && r == IVL_VT_LOGIC)
	    return true;

      if (l == IVL_VT_REAL && (r == IVL_VT_LOGIC || r == IVL_VT_BOOL))
	    return true;
      if (r == IVL_VT_REAL && (l == IVL_VT_LOGIC || l == IVL_VT_BOOL))
	    return true;

      if (l == r)
	    return true;

      return false;
}

/*
 * Find the type of a ternary that selects between two class (or virtual
 * interface) handles. A null takes the type of the other alternative, and
 * two different classes give their closest common base class. The type is
 * nil if both alternatives are null. Return false if the types of the
 * alternatives have nothing in common. (IEEE 1800-2017 11.4.11)
 */
static bool ternary_handle_type(const NetExpr*tru, const NetExpr*fal,
				ivl_type_t&type)
{
      ivl_type_t tru_type = tru->net_type();
      ivl_type_t fal_type = fal->net_type();

      if (!tru_type || !fal_type) {
	    type = tru_type ? tru_type : fal_type;
	    return true;
      }

      if (tru_type->type_compatible(fal_type)) {
	    type = tru_type;
	    return true;
      }

      const netclass_t*base = dynamic_cast<const netclass_t*>(tru_type);
      while (base) {
	    base = base->get_super();
	    if (base && base->type_compatible(fal_type)) {
		  type = base;
		  return true;
	    }
      }

      return false;
}

/*
 * Elaborate and evaluate the condition expression. Note that it is
 * always self-determined, and reduced to a single bit.
 */
NetExpr*PETernary::elaborate_condition_(Design*des, NetScope*scope,
					unsigned flags) const
{
      NetExpr*con = elab_and_eval(des, scope, expr_, -1, NEED_CONST & flags);
      if (con == 0)
	    return 0;

      return condition_reduce(des, con);
}

/*
 * Elaborate the Ternary operator. I know that the expressions were
 * parsed so I can presume that they exist, and call elaboration
 * methods. If any elaboration fails, then give up and return 0.
 */
NetExpr*PETernary::elaborate_expr(Design*des, NetScope*scope,
				  unsigned expr_wid, unsigned flags) const
{
      flags &= ~SYS_TASK_ARG; // don't propagate the SYS_TASK_ARG flag

      ivl_assert(*this, expr_);
      ivl_assert(*this, tru_);
      ivl_assert(*this, fal_);

      NetExpr*con = elaborate_condition_(des, scope, flags);
      if (con == 0)
	    return 0;

	// Verilog doesn't say that we must do short circuit evaluation
	// of ternary expressions, but it doesn't disallow it.
      if (const NetEConst*tmp = dynamic_cast<NetEConst*> (con)) {
	    verinum cval = tmp->value();
	    ivl_assert(*this, cval.len()==1);

	      // Condition is constant TRUE, so we only need the true clause.
	    if (cval.get(0) == verinum::V1) {
		  if (debug_elaborate)
			cerr << get_fileline() << ": debug: Short-circuit "
			        "elaborate TRUE clause of ternary."
			     << endl;

		    // Evaluate the alternate expression to find any errors.
		  NetExpr*dmy = elab_and_eval_alternative_(des, scope, fal_,
		                                           expr_wid, flags,
		                                           true);
		  delete dmy;

		  delete con;
		  return elab_and_eval_alternative_(des, scope, tru_,
                                                    expr_wid, flags, true);
	    }

	      // Condition is constant FALSE, so we only need the
	      // false clause.
	    if (cval.get(0) == verinum::V0) {
		  if (debug_elaborate)
			cerr << get_fileline() << ": debug: Short-circuit "
			        "elaborate FALSE clause of ternary."
			<< endl;

		    // Evaluate the alternate expression to find any errors.
		  NetExpr*dmy = elab_and_eval_alternative_(des, scope, tru_,
		                                           expr_wid, flags,
		                                           true);
		  delete dmy;

		  delete con;
		  return elab_and_eval_alternative_(des, scope, fal_,
                                                    expr_wid, flags, true);
	    }

	      // X and Z conditions need to blend both results, so we
	      // can't short-circuit.
      }

      NetExpr*tru = elab_and_eval_alternative_(des, scope, tru_,
					       expr_wid, flags, false);
      if (tru == 0) {
	    delete con;
	    return 0;
      }

      NetExpr*fal = elab_and_eval_alternative_(des, scope, fal_,
					       expr_wid, flags, false);
      if (fal == 0) {
	    delete con;
	    delete tru;
	    return 0;
      }

      ivl_variable_type_t tru_type = NetETernary::operand_type(tru);
      ivl_variable_type_t fal_type = NetETernary::operand_type(fal);
      if (! NetETernary::test_operand_compat(tru_type, fal_type)) {
	    cerr << get_fileline() << ": error: Data types "
		 << tru_type << " and "
		 << fal_type << " of ternary"
		 << " do not match." << endl;
	    des->errors += 1;
	    return 0;
      }

      if (tru_type == IVL_VT_CLASS) {
	    ivl_type_t type;
	    if (!ternary_handle_type(tru, fal, type)) {
		  cerr << get_fileline() << ": error: The alternatives of the"
		       << " ternary do not have a common base class." << endl;
		  cerr << get_fileline() << ":      : true type="
		       << *tru->net_type() << endl;
		  cerr << get_fileline() << ":      : false type="
		       << *fal->net_type() << endl;
		  des->errors += 1;
		  delete con;
		  delete tru;
		  delete fal;
		  return 0;
	    }

	    NetETernary*res = new NetETernary(con, tru, fal, type);
	    res->set_line(*this);
	    return res;
      }

      NetETernary*res = new NetETernary(con, tru, fal, expr_wid, signed_flag_);
      res->set_line(*this);
      return res;
}

/*
 * If the target is a class handle or a virtual interface, then both
 * alternatives must be assignment compatible with the target. Elaborate
 * them with the type of the target, so that they are checked (and a null
 * or an interface instance is accepted) as in a direct assignment.
 */
NetExpr*PETernary::elaborate_expr(Design*des, NetScope*scope,
				  ivl_type_t type, unsigned flags) const
{
      if (!dynamic_cast<const netclass_t*>(type) &&
	  !dynamic_cast<const netvirtual_interface_t*>(type))
	    return PExpr::elaborate_expr(des, scope, type, flags);

      NetExpr*con = elaborate_condition_(des, scope, flags);
      if (con == 0)
	    return 0;

      bool need_const = NEED_CONST & flags;
      NetExpr*tru = elab_and_eval(des, scope, tru_, type, need_const);
      NetExpr*fal = elab_and_eval(des, scope, fal_, type, need_const);
      if (tru == 0 || fal == 0) {
	    delete con;
	    delete tru;
	    delete fal;
	    return 0;
      }

	// A constant condition leaves only the selected alternative.
      if (const NetEConst*tmp = dynamic_cast<NetEConst*> (con)) {
	    verinum::V cval = tmp->value().get(0);
	    if (cval == verinum::V1 || cval == verinum::V0) {
		  NetExpr*res = cval == verinum::V1 ? tru : fal;
		  delete (cval == verinum::V1 ? fal : tru);
		  delete con;
		  return res;
	    }
      }

      NetETernary*res = new NetETernary(con, tru, fal, type);
      res->set_line(*this);
      return res;
}

/*
 * When elaborating the true or false alternative expression of a
 * ternary, take into account the overall expression type. If the type
 * is not vectorable, then the alternative expression is evaluated as
 * self-determined.
 */
NetExpr* PETernary::elab_and_eval_alternative_(Design*des, NetScope*scope,
					       PExpr*expr, unsigned expr_wid,
                                               unsigned flags, bool short_cct) const
{
      int context_wid = expr_wid;
      if (expr_type_ == IVL_VT_STRING ||
          (type_is_vectorable(expr->expr_type()) && !type_is_vectorable(expr_type_))) {
	    expr_wid = expr->expr_width();
            context_wid = -1;
      } else {
            expr->cast_signed(signed_flag_);
      }

      if (expr_type_ == IVL_VT_STRING) {
	    if (const PEString *str = dynamic_cast<const PEString*>(expr)) {
		  NetExpr*tmp = new NetECString(str->value());
		  tmp->cast_signed(signed_flag_);
		  tmp->set_line(*this);
		  return tmp;
	    }
      }

      NetExpr*tmp = expr->elaborate_expr(des, scope, expr_wid, flags);
      if (tmp == 0) return 0;

      if (short_cct && (expr_type_ == IVL_VT_REAL)
          && (expr->expr_type() != IVL_VT_REAL))
	    tmp = cast_to_real(tmp);

      eval_expr(tmp, context_wid);

      return tmp;
}

/*
 * A typename expression is only legal in very narrow cases. This is
 * just a placeholder.
 */
ivl_type_t PETypename::elaborate_type(
		Design *des, NetScope *scope, type_elaboration_context_t) const
{
      return data_type_->elaborate_type(des, scope);
}

bool PETypename::test_type(Design *, NetScope *)
{
      return true;
}

unsigned PETypename::test_width(Design*des, NetScope*, width_mode_t&)
{
      cerr << get_fileline() << ": error: "
	   << "Type names are not valid expressions here." << endl;
      des->errors += 1;

      expr_type_   = IVL_VT_NO_TYPE;
      expr_width_  = 1;
      min_width_   = 1;
      signed_flag_ = false;
      return expr_width_;
}

NetExpr*PETypename::elaborate_expr(Design*des, NetScope*,
				   ivl_type_t, unsigned) const
{
      cerr << get_fileline() << ": error: Type name not a valid expression here." << endl;
      des->errors += 1;
      return 0;
}

unsigned PEUnary::test_width(Design*des, NetScope*scope, width_mode_t&mode)
{
	// Evaluate the expression width to get the correct type information
      expr_width_  = expr_->test_width(des, scope, mode);

      if (expr_->expr_type() == IVL_VT_CLASS) {
	    cerr << get_fileline() << ": error: "
	    << "Class/null is not allowed with the '"
	    << human_readable_op(op_) << "' operator." << endl;
	    des->errors += 1;
      }

      switch (op_) {
	  case '&': // Reduction AND
	  case '|': // Reduction OR
	  case '^': // Reduction XOR
	  case 'A': // Reduction NAND (~&)
	  case 'N': // Reduction NOR (~|)
	  case 'X': // Reduction NXOR (~^)
	  case '!':
	    {
		  width_mode_t sub_mode = SIZED;
		  unsigned sub_width = expr_->test_width(des, scope, sub_mode);

		  expr_type_   = expr_->expr_type();
	          expr_width_  = 1;
	          min_width_   = 1;
                  signed_flag_ = false;

                  if ((op_ == '!') && (expr_type_ != IVL_VT_BOOL))
                        expr_type_ = IVL_VT_LOGIC;

		  if (debug_elaborate)
			cerr << get_fileline() << ": debug: "
			     << "Test width of sub-expression of " << op_
			     << " returns " << sub_width << "." << endl;

	    }
            return expr_width_;
      }

      expr_type_   = expr_->expr_type();
      min_width_   = expr_->min_width();
      signed_flag_ = expr_->has_sign();

      return fix_width_(mode);
}


NetExpr* PEUnary::elaborate_expr(Design*des, NetScope*scope,
				 unsigned expr_wid, unsigned flags) const
{
      flags &= ~SYS_TASK_ARG; // don't propagate the SYS_TASK_ARG flag
      ivl_variable_type_t t;

      unsigned sub_width = expr_wid;
      switch (op_) {
            // Reduction operators and ! always have a self determined width.
	  case '!':
	  case '&': // Reduction AND
	  case '|': // Reduction OR
	  case '^': // Reduction XOR
	  case 'A': // Reduction NAND (~&)
	  case 'N': // Reduction NOR (~|)
	  case 'X': // Reduction NXOR (~^)
	    sub_width = expr_->expr_width();
	    break;

            // Other operators have context determined operands, so propagate
            // the expression type (signed/unsigned) down to the operands.
	  default:
            expr_->cast_signed(signed_flag_);
	    break;
      }
      NetExpr*ip = expr_->elaborate_expr(des, scope, sub_width, flags);
      if (ip == 0) return 0;

      if (is_whole_unpacked_array_expr(ip)) {
	    cerr << get_fileline() << ": error: an unpacked array cannot be "
		    "used as an operand of this operator." << endl;
	    cerr << get_fileline() << ":      : use an element, .size(), or a "
		    "reduction method to get a scalar value." << endl;
	    des->errors += 1;
	    delete ip;
	    return 0;
      }

      ivl_assert(*expr_, expr_type_ != IVL_VT_NO_TYPE);

      NetExpr*tmp;
      switch (op_) {
	  case 'i':
	  case 'I':
	  case 'D':
	  case 'd':
		t = ip->expr_type();
		if (expr_wid != expr_->expr_width()) {
			/*
			 * TODO: Need to modify draw_unary_expr() to support
			 * increment/decrement operations on slice of vector.
			 */
			cerr << get_fileline() << ": sorry: "
				<< human_readable_op(op_, true)
				<< " operation is not yet supported on "
				<< "vector slice." << endl;
			des->errors += 1;
			return 0;
		} else if (t == IVL_VT_LOGIC || t == IVL_VT_BOOL ||
				t == IVL_VT_REAL) {

			if (dynamic_cast<NetEConst *> (ip) ||
				dynamic_cast<NetECReal*> (ip)) {
				/*
				 * invalid operand: operand is a constant
				 * or real number
				 */
				cerr << get_fileline() << ": error: "
					<< "inappropriate use of "
					<< human_readable_op(op_, true)
					<< " operator." << endl;
				des->errors += 1;
				return 0;
			}

			/*
			 * **** Valid use of operator ***
			 * For REAL variables draw_unary_real() is invoked during
			 * evaluation and for LOGIC/BOOLEAN draw_unary_expr()
			 * is called for evaluation.
			 */
			tmp = new NetEUnary(op_, ip, expr_wid, signed_flag_);
			tmp->set_line(*this);
		} else {
			cerr << get_fileline() << ": error: "
				<< "inappropriate use of "
				<< human_readable_op(op_, true)
				<< " operator." << endl;
			des->errors += 1;
			return 0;
		}
		break;

	  default:
	    tmp = new NetEUnary(op_, ip, expr_wid, signed_flag_);
	    tmp->set_line(*this);
	    break;

	  case '-':
	    if (const NetEConst*ipc = dynamic_cast<NetEConst*>(ip)) {

		  verinum val = - ipc->value();
		  tmp = new NetEConst(val);
		  tmp->cast_signed(signed_flag_);
		  tmp->set_line(*this);
		  delete ip;

	    } else if (const NetECReal*ipr = dynamic_cast<NetECReal*>(ip)) {

		    /* When taking the - of a real, fold this into the
		       constant value. */
		  verireal val = - ipr->value();
		  tmp = new NetECReal(val);
		  tmp->set_line(*this);
		  delete ip;

	    } else {
		  tmp = new NetEUnary(op_, ip, expr_wid, signed_flag_);
		  tmp->set_line(*this);
	    }
	    break;

	  case '+':
	    tmp = ip;
	    break;

	  case '!': // Logical NOT
	      /* If the operand to unary ! is a constant, then I can
		 evaluate this expression here and return a logical
		 constant in its place. */
	    if (const NetEConst*ipc = dynamic_cast<NetEConst*>(ip)) {
		  verinum val = ipc->value();
		  unsigned v1 = 0;
		  unsigned vx = 0;
		  for (unsigned idx = 0 ;  idx < val.len() ;  idx += 1)
			switch (val[idx]) {
			    case verinum::V0:
			      break;
			    case verinum::V1:
			      v1 += 1;
			      break;
			    default:
			      vx += 1;
			      break;
			}

		  verinum::V res;
		  if (v1 > 0)
			res = verinum::V0;
		  else if (vx > 0)
			res = verinum::Vx;
		  else
			res = verinum::V1;

		  verinum vres (res, 1, true);
		  tmp = new NetEConst(vres);
		  tmp->set_line(*this);
		  delete ip;
	    } else if (const NetECReal*ipr = dynamic_cast<NetECReal*>(ip)) {
		  verinum::V res;
		  if (ipr->value().as_double() == 0.0) res = verinum::V1;
		  else res = verinum::V0;
		  verinum vres (res, 1, true);
		  tmp = new NetEConst(vres);
		  tmp->set_line(*this);
		  delete ip;
	    } else {
		  if (ip->expr_type() == IVL_VT_REAL) {
			tmp = new NetEBComp('e', ip,
			                    new NetECReal(verireal(0.0)));
		  } else {
			tmp = new NetEUReduce(op_, ip);
		  }
		  tmp->set_line(*this);
	    }
            tmp = pad_to_width(tmp, expr_wid, signed_flag_, *this);
	    break;

	  case '&': // Reduction AND
	  case '|': // Reduction OR
	  case '^': // Reduction XOR
	  case 'A': // Reduction NAND (~&)
	  case 'N': // Reduction NOR (~|)
	  case 'X': // Reduction NXOR (~^)
	    if (ip->expr_type() == IVL_VT_REAL) {
		  cerr << get_fileline() << ": error: "
		       << human_readable_op(op_, true)
		       << " operator may not have a REAL operand." << endl;
		  des->errors += 1;
		  return 0;
	    }
	    tmp = new NetEUReduce(op_, ip);
	    tmp->set_line(*this);
            tmp = pad_to_width(tmp, expr_wid, signed_flag_, *this);
	    break;

	  case '~':
	    tmp = elaborate_expr_bits_(ip, expr_wid);
	    break;
      }

      return tmp;
}

NetExpr* PEUnary::elaborate_expr_bits_(NetExpr*operand, unsigned expr_wid) const
{
	// Handle the special case that the operand is a
	// constant. Simply calculate the constant results of the
	// expression and return that.
      if (NetEConst*ctmp = dynamic_cast<NetEConst*> (operand)) {
	    verinum value = ctmp->value();

	      // The only operand that I know can get here is the
	      // unary not (~).
	    ivl_assert(*this, op_ == '~');
	    value = ~value;

	    ctmp = new NetEConst(value);
	    ctmp->set_line(*this);
	    delete operand;
	    return ctmp;
      }

      NetEUBits*tmp = new NetEUBits(op_, operand, expr_wid, signed_flag_);
      tmp->set_line(*this);
      return tmp;
}

NetExpr* PEVoid::elaborate_expr(Design*, NetScope*, unsigned, unsigned) const
{
      return 0;
}

NetNet* Design::find_discipline_reference(ivl_discipline_t dis, NetScope*scope)
{
      NetNet*gnd = discipline_references_[dis->name()];

      if (gnd) return gnd;

      string name = string(dis->name()) + "$gnd";
      const netvector_t*gnd_vec = new netvector_t(IVL_VT_REAL,0,0);
      gnd = new NetNet(scope, lex_strings.make(name), NetNet::WIRE, gnd_vec);
      gnd->set_discipline(dis);
      discipline_references_[dis->name()] = gnd;

      if (debug_elaborate)
	    cerr << gnd->get_fileline() << ": debug: "
		 << "Create an implicit reference terminal"
		 << " for discipline=" << dis->name()
		 << " in scope=" << scope_path(scope) << endl;

      return gnd;
}
